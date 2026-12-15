#pragma once
#ifdef _WIN32

#include "image_wic.hpp"
#include "video_scene_list.hpp"

#include <filesystem>
#include <string>
#include <system_error>

namespace mtb::media {

// Persists bounded PNG thumbnails beneath the project root and records only
// project-relative paths in the scene list. WIC factory/COM lifetime belongs
// to the caller; invoke from a worker thread, not the UI thread.
class WindowsVideoSceneThumbnailStore final {
    std::filesystem::path root_;
    IWICImagingFactory* factory_ = nullptr;
    unsigned max_dimension_ = 512U;

    static bool within_root(const std::filesystem::path& file,
                            const std::filesystem::path& root)
    {
        const auto relative = file.lexically_relative(root);
        if (relative.empty() || relative.is_absolute()) return false;
        const auto first = relative.begin();
        return first != relative.end() &&
               *first != std::filesystem::path("..");
    }

    bool make_thumbnail(const RgbaImage& source, RgbaImage& output) const
    {
        if (!source.width || !source.height ||
            source.width > 16384U || source.height > 16384U ||
            source.pixels.size() !=
                static_cast<std::size_t>(source.width) * source.height * 4U ||
            !max_dimension_) return false;

        const auto largest = source.width > source.height
            ? source.width : source.height;
        const auto scale = largest > max_dimension_
            ? static_cast<double>(max_dimension_) / largest : 1.0;
        const auto width = static_cast<unsigned>(
            source.width * scale < 1.0 ? 1.0 : source.width * scale);
        const auto height = static_cast<unsigned>(
            source.height * scale < 1.0 ? 1.0 : source.height * scale);
        RgbaImage result;
        result.width = width;
        result.height = height;
        result.pixels.resize(static_cast<std::size_t>(width) * height * 4U);

        // Nearest-neighbour sampling keeps this helper dependency-free and
        // caps retained thumbnail memory to max_dimension_^2 * 4 bytes.
        for (unsigned y = 0; y < height; ++y) {
            const auto source_y = static_cast<unsigned>(
                static_cast<std::uint64_t>(y) * source.height / height);
            for (unsigned x = 0; x < width; ++x) {
                const auto source_x = static_cast<unsigned>(
                    static_cast<std::uint64_t>(x) * source.width / width);
                const auto from =
                    (static_cast<std::size_t>(source_y) * source.width +
                     source_x) * 4U;
                const auto to =
                    (static_cast<std::size_t>(y) * width + x) * 4U;
                for (unsigned channel = 0; channel < 4U; ++channel)
                    result.pixels[to + channel] = source.pixels[from + channel];
            }
        }
        output = std::move(result);
        return true;
    }

public:
    struct ValidationReport {
        std::size_t valid = 0;
        std::size_t missing = 0;
        std::size_t invalid = 0;
        std::size_t cleared_references = 0;
    };

    WindowsVideoSceneThumbnailStore(
        const std::filesystem::path& project_root,
        IWICImagingFactory* factory,
        unsigned max_dimension = 512U)
        : factory_(factory), max_dimension_(max_dimension)
    {
        if (!factory_ || !max_dimension_ || max_dimension_ > 2048U ||
            project_root.empty() || !project_root.is_absolute()) return;
        try {
            root_ = std::filesystem::weakly_canonical(project_root);
            if (!std::filesystem::is_directory(root_)) root_.clear();
        } catch (...) {
            root_.clear();
        }
    }

    bool ready() const noexcept
    { return factory_ != nullptr && !root_.empty() && max_dimension_ != 0U; }

    bool save(const EditableVideoScene& scene, const RgbaImage& frame,
              VideoSceneList& scene_list) const
    {
        if (!ready() || !scene.id || !scene.source_video_asset_id ||
            !scene_list.find(scene.id)) return false;

        RgbaImage thumbnail;
        if (!make_thumbnail(frame, thumbnail)) return false;

        namespace fs = std::filesystem;
        const auto directory = root_ / "Thumbnails" / "VideoScenes";
        const auto relative = fs::path("Thumbnails") / "VideoScenes" /
            ("scene_" + std::to_string(scene.id) + ".png");
        const auto destination = directory / relative.filename();
        const auto temporary = directory /
            (relative.stem().string() + ".tmp.png");

        try {
            fs::create_directories(directory);
            const auto canonical_directory = fs::canonical(directory);
            if (!within_root(canonical_directory, root_)) return false;
            if (fs::exists(destination) || fs::exists(temporary)) return false;
            if (!mtb::save_png(factory_, temporary.wstring().c_str(),
                               thumbnail)) {
                std::error_code ignored;
                fs::remove(temporary, ignored);
                return false;
            }

            std::error_code rename_error;
            fs::rename(temporary, destination, rename_error);
            if (rename_error) {
                std::error_code ignored;
                fs::remove(temporary, ignored);
                return false;
            }

            const auto canonical_file = fs::canonical(destination);
            if (!within_root(canonical_file, root_) ||
                !scene_list.set_thumbnail(scene.id, relative.generic_string())) {
                std::error_code ignored;
                fs::remove(destination, ignored);
                return false;
            }
            return true;
        } catch (...) {
            std::error_code ignored;
            fs::remove(temporary, ignored);
            return false;
        }
    }

    // Validate persisted thumbnail references when a project is reopened.
    // Missing, non-PNG, oversized, or out-of-project files have their stale
    // reference cleared; scene source/timeline metadata is left untouched.
    ValidationReport validate_thumbnails(VideoSceneList& scene_list) const
    {
        ValidationReport report;
        if (!ready()) return report;
        namespace fs = std::filesystem;
        for (const auto& scene : scene_list.scenes()) {
            if (scene.thumbnail_relative_path.empty()) continue;
            bool valid_file = false;
            try {
                const fs::path relative =
                    fs::u8path(scene.thumbnail_relative_path);
                if (relative.is_absolute()) {
                    ++report.invalid;
                } else {
                    const auto candidate = root_ / relative;
                    if (!fs::exists(candidate)) {
                        ++report.missing;
                    } else {
                        const auto canonical_file = fs::canonical(candidate);
                        if (!within_root(canonical_file, root_) ||
                            !fs::is_regular_file(canonical_file)) {
                            ++report.invalid;
                        } else {
                            Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
                            Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
                            GUID container{};
                            UINT width = 0, height = 0;
                            if (SUCCEEDED(factory_->CreateDecoderFromFilename(
                                    canonical_file.wstring().c_str(), nullptr,
                                    GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                    &decoder)) &&
                                SUCCEEDED(decoder->GetContainerFormat(&container)) &&
                                IsEqualGUID(container, GUID_ContainerFormatPng) &&
                                SUCCEEDED(decoder->GetFrame(0, &frame)) &&
                                SUCCEEDED(frame->GetSize(&width, &height)) &&
                                width > 0U && height > 0U &&
                                width <= max_dimension_ &&
                                height <= max_dimension_) {
                                valid_file = true;
                            } else {
                                ++report.invalid;
                            }
                        }
                    }
                }
            } catch (...) {
                ++report.invalid;
            }
            if (valid_file) {
                ++report.valid;
            } else if (scene_list.clear_thumbnail(scene.id)) {
                ++report.cleared_references;
            }
        }
        return report;
    }

    bool remove(const EditableVideoScene& scene,
                VideoSceneList& scene_list) const
    {
        if (!ready() || !scene.id) return false;
        namespace fs = std::filesystem;
        const auto relative = fs::path("Thumbnails") / "VideoScenes" /
            ("scene_" + std::to_string(scene.id) + ".png");
        try {
            const auto file = fs::canonical(root_ / relative);
            if (!within_root(file, root_) || !fs::is_regular_file(file))
                return false;
            if (!fs::remove(file)) return false;
            return scene_list.clear_thumbnail(scene.id);
        } catch (...) {
            return false;
        }
    }
};

} // namespace mtb::media

#endif
