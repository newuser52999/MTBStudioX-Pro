// Damaged and interrupted project snapshots are copied aside before a save
// replaces them (project_save_checks.hpp). A save that keeps failing after the
// copy, or a primary damaged the same way again, must reuse the slot that
// already holds those bytes instead of filling all 20 and refusing every save.
// The same case through save_project_file is in hybrid_project_files_test
// (Windows build), since the session headers need <windows.h>.
#include "../Source/Core/project_snapshot_copy.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace mtb::sim_make::project_file_detail;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
}
void write(const fs::path& p, const std::string& bytes) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << bytes;
}
std::string read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}
fs::path slot(const fs::path& base, const std::string& suffix) {
    auto p = base; p += suffix; return p;
}
unsigned count_damaged(const fs::path& base) {
    unsigned n = 0;
    for (unsigned i = 1; i <= preserved_slots + 2; ++i)
        if (fs::exists(slot(base, ".damaged." + std::to_string(i)))) ++n;
    return n;
}
}

int main() {
    const auto root = fs::temp_directory_path() / "mtb_snapshot_preserve_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root);

    // identical_files: sizes, block boundaries, last-byte differences, missing files.
    {
        const auto a = root / "a.bin", b = root / "b.bin";
        write(a, ""); write(b, "");
        check(identical_files(a, b), "two empty files match");
        write(b, "x");
        check(!identical_files(a, b), "empty vs one byte differ");
        for (std::size_t size : {std::size_t(8191), std::size_t(8192), std::size_t(8193), std::size_t(16384)}) {
            std::string bytes(size, 'q');
            write(a, bytes); write(b, bytes);
            check(identical_files(a, b), "same bytes at block sizes match");
            bytes.back() = 'r';
            write(b, bytes);
            check(!identical_files(a, b), "last byte differs at block sizes");
            bytes.front() = 'r'; bytes.back() = 'q';
            write(b, bytes);
            check(!identical_files(a, b), "first byte differs at block sizes");
        }
        write(b, std::string(9000, 'q'));
        check(!identical_files(a, b), "longer file differs");
        check(!identical_files(a, root / "missing.bin"), "missing right file never matches");
        check(!identical_files(root / "missing.bin", a), "missing left file never matches");
    }

    // The same damaged primary preserved many times uses one slot.
    {
        const auto damaged = root / "Locked.mtbx";
        write(damaged, "not a project");
        for (int i = 0; i < 25; ++i)
            check(preserve_snapshot(damaged), "repeat preserve of unchanged damaged file");
        check(count_damaged(damaged) == 1, "repeat preserve keeps a single .damaged copy");
        check(read(slot(damaged, ".damaged.1")) == "not a project", "first slot holds the bytes");
        check(read(damaged) == "not a project", "original never touched");

        // Different damage takes the next slot; the earlier damage comes back and reuses slot 1.
        write(damaged, "other damage");
        check(preserve_snapshot(damaged), "new damage preserved");
        check(read(slot(damaged, ".damaged.2")) == "other damage", "new damage in slot 2");
        write(damaged, "not a project");
        check(preserve_snapshot(damaged), "earlier damage again");
        check(count_damaged(damaged) == 2, "earlier damage reuses its slot");
        check(read(slot(damaged, ".damaged.1")) == "not a project" &&
              read(slot(damaged, ".damaged.2")) == "other damage", "earlier copies never replaced");
    }

    // With every slot holding something else, refuse and leave everything as it was.
    {
        const auto full = root / "Full.mtbx";
        for (unsigned i = 1; i <= preserved_slots; ++i)
            write(slot(full, ".damaged." + std::to_string(i)), "old " + std::to_string(i));
        write(full, "fresh damage");
        check(!preserve_snapshot(full), "all slots taken by other bytes: refused");
        check(read(full) == "fresh damage", "original kept when refused");
        bool kept = true;
        for (unsigned i = 1; i <= preserved_slots; ++i)
            kept = kept && read(slot(full, ".damaged." + std::to_string(i))) == "old " + std::to_string(i);
        check(kept, "existing damaged copies never replaced");
        check(!fs::exists(slot(full, ".damaged.21")), "no slot beyond the limit");
        // A copy of the same bytes in the last slot still counts.
        write(slot(full, ".damaged." + std::to_string(preserved_slots)), "fresh damage");
        check(preserve_snapshot(full), "match in the last slot counts as preserved");
    }

    // A gap left by a moved copy is filled; slots after it are never replaced.
    {
        const auto gap = root / "Gap.mtbx";
        write(slot(gap, ".damaged.2"), "second");
        write(gap, "first");
        check(preserve_snapshot(gap), "gap filled");
        check(read(slot(gap, ".damaged.1")) == "first" && read(slot(gap, ".damaged.2")) == "second",
              "gap slot used, later slot kept");
        write(gap, "second");
        check(preserve_snapshot(gap) && count_damaged(gap) == 2, "match after the gap reused");
    }

    // Interrupted (unpublished) writes keep their existing de-duplication.
    {
        const auto temp = root / "Work.mtbx.tmp";
        write(temp, "half written");
        for (int i = 0; i < 25; ++i)
            check(preserve_snapshot(temp, true), "repeat preserve of interrupted write");
        check(read(interrupted_path(temp, 1)) == "half written", "interrupted slot 1 holds the bytes");
        check(!fs::exists(interrupted_path(temp, 2)), "no duplicate interrupted copy");
    }

    fs::remove_all(root, ec);
    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::puts("project_snapshot_preserve_test passed");
    return 0;
}
