#pragma once
// Section 7: asset duplicates. READ ONLY: never moves, renames or deletes.
//
// Files are grouped by size, then by FNV-1a hash (the engine's own), then
// compared byte for byte in fixed-size chunks. Only byte-identical groups are
// "verified"; a group whose hashes match but bytes differ is counted as a
// rejected collision. Potential savings are counted per group (copies minus
// one, times the size), never per pair. Each copy lists whether source, build
// or project files refer to it by name, because a referenced copy cannot
// simply be removed.
#include "mtb_audit_common.hpp"

#include <array>
#include <map>

namespace mtb::audit::assets {

struct Options {
    std::vector<std::string> extensions{".png", ".jpg", ".jpeg", ".bmp", ".tga", ".dds", ".ktx2", ".hdr", ".exr", ".ico",
                                        ".wav", ".ogg", ".mp3", ".flac", ".mp4", ".mov", ".webm", ".obj", ".fbx", ".gltf",
                                        ".glb", ".ttf", ".otf", ".onnx", ".bin", ".mtbx", ".mtbbp", ".json", ".cso"};
    std::vector<std::string> skip_dirs{".git", "build", "out", "node_modules"};
    std::uint64_t min_bytes = 1;
    std::uint64_t max_file_bytes = 4ULL * 1024 * 1024 * 1024;
    std::size_t chunk_bytes = 1 << 20;
    // Replaceable for tests that force collisions.
    std::uint64_t (*file_hash)(const std::filesystem::path&, std::uint64_t expected_size, bool& ok) = nullptr;
    // Text searched for references to asset file names (sources, CMake, project files).
    std::vector<std::string_view> reference_texts;
};

struct Copy { std::string path; bool referenced = false; };
struct Group { std::uint64_t size = 0; std::vector<Copy> copies; };
struct Result {
    std::vector<Group> verified;
    std::uint64_t files = 0;
    std::uint64_t bytes_scanned = 0;
    std::uint64_t potential_savings = 0;
    bool savings_overflowed = false;
    std::uint64_t collisions_rejected = 0;
    std::uint64_t changed_while_reading = 0;
    std::vector<std::string> unreadable;
};

namespace detail {
inline std::uint64_t default_hash(const std::filesystem::path& p, std::uint64_t expected, bool& ok) {
    ok = false;
    std::ifstream in(p, std::ios::binary);
    if (!in) return 0;
    mtb::hash::Fnv1a64 h;
    std::vector<char> buffer(1 << 16);
    std::uint64_t total = 0;
    while (in) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto n = in.gcount();
        if (n <= 0) break;
        h.add(std::span<const char>(buffer.data(), static_cast<std::size_t>(n)));
        total += static_cast<std::uint64_t>(n);
    }
    ok = in.eof() && total == expected;   // a length change means the file changed while reading
    return h.value();
}
inline bool same_bytes(const std::filesystem::path& a, const std::filesystem::path& b, std::uint64_t size, std::size_t chunk, bool& ok) {
    ok = false;
    std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
    if (!x || !y) return false;
    std::vector<char> bx(chunk), by(chunk);
    std::uint64_t done = 0;
    while (done < size) {
        const auto want = static_cast<std::streamsize>(std::min<std::uint64_t>(chunk, size - done));
        x.read(bx.data(), want);
        y.read(by.data(), want);
        if (x.gcount() != want || y.gcount() != want) return false;
        if (!std::equal(bx.begin(), bx.begin() + want, by.begin())) { ok = true; return false; }
        done += static_cast<std::uint64_t>(want);
    }
    ok = x.peek() == std::char_traits<char>::eof() && y.peek() == std::char_traits<char>::eof();
    return ok;
}
} // namespace detail

inline Result find(const std::filesystem::path& root, const Options& opt, const CancelToken* cancel = nullptr) {
    Result r;
    std::map<std::uint64_t, std::vector<std::filesystem::path>> by_size;
    std::error_code ec;
    std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end;
    if (ec) { r.unreadable.push_back(generic_utf8(root)); return r; }
    Counter scanned;
    for (; it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        if (cancel && cancel->cancelled()) return r;
        const auto name = generic_utf8(it->path().filename());
        if (it->is_directory(ec)) {
            if (std::find(opt.skip_dirs.begin(), opt.skip_dirs.end(), name) != opt.skip_dirs.end() || name.starts_with("build-"))
                it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        auto ext = generic_utf8(it->path().extension());
        for (auto& c : ext) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        if (std::find(opt.extensions.begin(), opt.extensions.end(), ext) == opt.extensions.end()) continue;
        const auto size = it->file_size(ec);
        if (ec) { r.unreadable.push_back(generic_utf8(it->path())); ec.clear(); continue; }
        ++r.files;
        scanned.add(size);
        if (size < opt.min_bytes || size > opt.max_file_bytes) continue;
        by_size[size].push_back(it->path());
    }
    r.bytes_scanned = scanned.value;
    auto hash = opt.file_hash ? opt.file_hash : &detail::default_hash;
    Counter savings;
    for (auto& [size, paths] : by_size) {
        if (paths.size() < 2) continue;
        std::sort(paths.begin(), paths.end());
        std::map<std::uint64_t, std::vector<std::filesystem::path>> by_hash;
        for (const auto& p : paths) {
            if (cancel && cancel->cancelled()) return r;
            bool ok = false;
            const auto h = hash(p, size, ok);
            if (!ok) { ++r.changed_while_reading; continue; }
            by_hash[h].push_back(p);
        }
        for (auto& [h, candidates] : by_hash) {
            (void)h;
            // Split each hash group into byte-identical groups.
            std::vector<std::vector<std::filesystem::path>> exact;
            for (const auto& p : candidates) {
                bool placed = false;
                for (auto& g : exact) {
                    bool ok = false;
                    if (detail::same_bytes(g.front(), p, size, opt.chunk_bytes, ok)) { g.push_back(p); placed = true; break; }
                    if (!ok) { ++r.changed_while_reading; placed = true; break; }
                }
                if (!placed) exact.push_back({p});
            }
            if (exact.size() > 1) r.collisions_rejected += exact.size() - 1;
            for (auto& g : exact) {
                if (g.size() < 2) continue;
                Group out;
                out.size = size;
                for (const auto& p : g) {
                    Copy c{generic_utf8(std::filesystem::relative(p, root, ec)), false};
                    const auto file = generic_utf8(p.filename());
                    for (auto text : opt.reference_texts) if (text.find(file) != std::string_view::npos) { c.referenced = true; break; }
                    out.copies.push_back(std::move(c));
                }
                std::uint64_t group_saving = 0;
                if (!checked_mul(size, g.size() - 1, group_saving)) r.savings_overflowed = true;
                else savings.add(group_saving);
                r.verified.push_back(std::move(out));
            }
        }
    }
    r.potential_savings = savings.value;
    r.savings_overflowed = r.savings_overflowed || savings.overflowed;
    std::stable_sort(r.verified.begin(), r.verified.end(), [](const Group& a, const Group& b) {
        return a.size * (a.copies.size() - 1) > b.size * (b.copies.size() - 1);
    });
    return r;
}

inline SectionResult run(const std::filesystem::path& root, const Options& opt = {}, const CancelToken* cancel = nullptr) {
    SectionResult out;
    out.section = "assets";
    const auto r = find(root, opt, cancel);
    for (const auto& g : r.verified) {
        std::string copies;
        std::size_t referenced = 0;
        for (const auto& c : g.copies) {
            if (c.referenced) ++referenced;
            if (copies.size() < 400) copies += (copies.empty() ? "" : ", ") + c.path + (c.referenced ? " (referenced)" : "");
        }
        out.findings.add({"assets", "asset.duplicate", Severity::Advisory, Confidence::Verified, g.copies.front().path, 0,
                          std::to_string(g.copies.size()) + " byte-identical copies of " + std::to_string(g.size) + " bytes; " +
                              std::to_string(referenced) + " referenced by name. Review before removing any; nothing was changed.",
                          copies});
    }
    for (const auto& u : r.unreadable)
        out.findings.add({"assets", "asset.unreadable", Severity::Warning, Confidence::Verified, u, 0, "Could not read", {}});
    out.metric("files", r.files);
    out.metric("bytes_scanned", r.bytes_scanned);
    out.metric("duplicate_groups", r.verified.size());
    out.metric("potential_savings_bytes", r.potential_savings);
    out.metric("hash_collisions_rejected", r.collisions_rejected);
    out.metric("changed_while_reading", r.changed_while_reading);
    out.status = cancel && cancel->cancelled() ? RunStatus::Cancelled
               : (r.savings_overflowed || r.changed_while_reading) ? RunStatus::Partial : RunStatus::Complete;
    if (r.changed_while_reading) out.status_reason = "some files changed or could not be read during the scan";
    return out;
}

} // namespace mtb::audit::assets
