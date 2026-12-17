#pragma once
#include <array>
#include <string>
#include <iomanip>
#include <istream>
#include <ostream>
#include <cmath>
#include <limits>
#include <filesystem>
#include <utility>
#include "sim_make_asset_catalog.hpp"

namespace mtb::stage {

struct LayerConfig {
    std::wstring path;
    double depth = 0, x = 0, y = 0;
    bool visible = true;
};

struct StageConfig {
    std::array<LayerConfig, 64> layers{};
    double camera_x = 0, camera_y = 0, zoom = 1;
};

inline bool valid_config(const StageConfig& config)
{
    if (!std::isfinite(config.camera_x) ||
        !std::isfinite(config.camera_y) ||
        !std::isfinite(config.zoom) ||
        config.zoom < .1 || config.zoom > 8) {
        return false;
    }

    for (const auto& layer : config.layers) {
        if (layer.path.size() > 32767 ||
            layer.path.find_first_of(L"\r\n") != std::wstring::npos ||
            !std::isfinite(layer.depth) || layer.depth < 0 ||
            layer.depth > 1 || !std::isfinite(layer.x) ||
            !std::isfinite(layer.y)) {
            return false;
        }
    }
    return true;
}

namespace detail {

// Compare canonical paths rather than only lexical paths. This prevents a
// project-relative path from escaping through a symlink located inside the
// project directory.
inline bool path_is_within(const std::filesystem::path& candidate,
                           const std::filesystem::path& root)
{
    const auto relative = candidate.lexically_relative(root);
    if (relative.empty() || relative.is_absolute()) {
        return false;
    }

    const auto first = relative.begin();
    return first != relative.end() && *first != std::filesystem::path("..");
}

} // namespace detail

inline bool valid_config_assets(
    const StageConfig& config,
    const std::filesystem::path& project_root,
    const sim_make::AssetCatalog& catalog,
    sim_make::EngineId engine)
{
    namespace fs = std::filesystem;
    if (!valid_config(config) || project_root.empty()) {
        return false;
    }

    try {
        const auto root = fs::weakly_canonical(project_root);
        for (const auto& layer : config.layers) {
            if (layer.path.empty()) {
                continue;
            }

            const auto full = fs::weakly_canonical(fs::path(layer.path));
            if (!detail::path_is_within(full, root) ||
                !fs::is_regular_file(full)) {
                return false;
            }

            const auto relative_text = full.lexically_relative(root).generic_string();
            bool found = false;
            for (const auto& asset : catalog.records()) {
                if (asset.engine == engine &&
                    asset.relative_source == relative_text &&
                    asset.state == sim_make::AssetState::Imported &&
                    (asset.kind == sim_make::AssetKind::Stage ||
                     asset.kind == sim_make::AssetKind::Background)) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                return false;
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

// Project files keep layer paths relative to the project folder when the image
// lives inside it, so the folder can move between machines. Images outside the
// project folder keep their absolute path instead of being dropped.
inline bool make_project_relative(
    const StageConfig& editor,
    const std::filesystem::path& project_root,
    StageConfig& result)
{
    namespace fs = std::filesystem;
    if (!valid_config(editor) || project_root.empty() ||
        !project_root.is_absolute()) {
        return false;
    }

    try {
        const auto root = fs::weakly_canonical(project_root);
        auto next = editor;
        for (auto& layer : next.layers) {
            if (layer.path.empty()) {
                continue;
            }

            const fs::path path(layer.path);
            if (!path.is_absolute()) {
                continue;
            }

            const auto full = fs::weakly_canonical(path);
            if (!detail::path_is_within(full, root)) {
                // Preserve external paths as absolute paths. In particular,
                // do not turn an in-project symlink to an external target into
                // a portable project-relative reference.
                continue;
            }

            layer.path = full.lexically_relative(root).generic_wstring();
        }

        if (!valid_config(next)) {
            return false;
        }
        result = std::move(next);
        return true;
    } catch (...) {
        return false;
    }
}

// Turns project-relative layer paths back into absolute paths under the project
// folder. Paths escaping through either '..' or a symlink are rejected.
inline bool resolve_project_paths(
    const StageConfig& stored,
    const std::filesystem::path& project_root,
    StageConfig& result)
{
    namespace fs = std::filesystem;
    if (!valid_config(stored) || project_root.empty() ||
        !project_root.is_absolute()) {
        return false;
    }

    try {
        const auto root = fs::weakly_canonical(project_root);
        auto next = stored;
        for (auto& layer : next.layers) {
            if (layer.path.empty()) {
                continue;
            }

            const fs::path path(layer.path);
            if (path.is_absolute() || path.has_root_name() ||
                path.has_root_directory()) {
                continue;
            }

            const auto full = fs::weakly_canonical(root / path);
            if (!detail::path_is_within(full, root)) {
                return false;
            }
            // Checked through links and short names above, but handed back as
            // the caller spells the project folder.
            layer.path = (project_root / path).lexically_normal().wstring();
        }

        if (!valid_config(next)) {
            return false;
        }
        result = std::move(next);
        return true;
    } catch (...) {
        return false;
    }
}

inline bool save_config(std::wostream& out, const StageConfig& config)
{
    if (!valid_config(config)) {
        return false;
    }

    out << std::setprecision(std::numeric_limits<double>::max_digits10)
        << L"MTB_STAGE_1\n"
        << config.camera_x << L' ' << config.camera_y << L' '
        << config.zoom << L'\n';

    for (const auto& layer : config.layers) {
        out << std::quoted(layer.path) << L' ' << layer.depth << L' '
            << layer.x << L' ' << layer.y << L' '
            << static_cast<int>(layer.visible) << L'\n';
    }
    return static_cast<bool>(out);
}

inline bool load_config(std::wistream& in, StageConfig& config)
{
    std::wstring magic;
    StageConfig next;
    if (!(in >> magic >> next.camera_x >> next.camera_y >> next.zoom) ||
        magic != L"MTB_STAGE_1") {
        return false;
    }

    for (auto& layer : next.layers) {
        int visible = 0;
        if (!(in >> std::quoted(layer.path) >> layer.depth >>
              layer.x >> layer.y >> visible) ||
            (visible != 0 && visible != 1)) {
            return false;
        }
        layer.visible = visible != 0;
    }

    in >> std::ws;
    if (!in.eof() || !valid_config(next)) {
        return false;
    }

    config = std::move(next);
    return true;
}

} // namespace mtb::stage
