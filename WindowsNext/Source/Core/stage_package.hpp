#pragma once

#include "stage_config.hpp"
#include "sim_make_asset_catalog.hpp"

#include <filesystem>
#include <system_error>
#include <utility>

namespace mtb::stage {

// Copies referenced assets into a new package directory; never overwrites
// originals or an existing destination. The output config is only published
// after every asset has been copied successfully.
inline bool package_assets(
    const StageConfig& source,
    const std::filesystem::path& directory,
    StageConfig& result);

inline bool package_assets(
    const StageConfig& source,
    const std::filesystem::path& project_root,
    const std::filesystem::path& directory,
    const sim_make::AssetCatalog& catalog,
    sim_make::EngineId engine,
    StageConfig& result)
{
    if (directory.empty() ||
        !valid_config_assets(source, project_root, catalog, engine)) {
        return false;
    }
    return package_assets(source, directory, result);
}

inline bool package_assets(
    const StageConfig& source,
    const std::filesystem::path& directory,
    StageConfig& result)
{
    namespace fs = std::filesystem;

    if (!valid_config(source) || directory.empty()) {
        return false;
    }

    try {
        // create_directory fails when the destination already exists. This is
        // intentional: packaging must never merge into or overwrite a package.
        if (!fs::create_directory(directory)) {
            return false;
        }

        const auto rollback = [&directory]() noexcept {
            std::error_code error;
            fs::remove_all(directory, error);
        };

        try {
            const auto assets_directory = directory / "Assets";
            if (!fs::create_directory(assets_directory) ||
                !fs::is_directory(assets_directory)) {
                rollback();
                return false;
            }

            auto next = source;
            for (std::size_t index = 0; index < next.layers.size(); ++index) {
                auto& layer = next.layers[index];
                if (layer.path.empty()) {
                    continue;
                }

                const fs::path original(layer.path);
                if (!original.is_absolute() ||
                    !fs::is_regular_file(original)) {
                    rollback();
                    return false;
                }

                const auto filename = original.filename();
                if (filename.empty() || filename == "." || filename == "..") {
                    rollback();
                    return false;
                }

                const auto relative =
                    fs::path(L"Assets") /
                    (std::to_wstring(index) + L"_" + filename.wstring());   // wide: any language
                const auto destination = directory / relative;

                // copy_file with no overwrite option is deliberate. If a
                // destination unexpectedly exists, fail and roll back.
                if (!fs::copy_file(original, destination) ||
                    !fs::is_regular_file(destination)) {
                    rollback();
                    return false;
                }

                layer.path = relative.wstring();
            }

            result = std::move(next);
            return true;
        } catch (...) {
            rollback();
            return false;
        }
    } catch (...) {
        return false;
    }
}

} // namespace mtb::stage
