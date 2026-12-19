// Behavioural safety tests for CloneWorkingFileStore (19 Dec 2026 repair):
// link/junction redirection, stale partial files, exclusive no-replace
// publication under concurrent writers, and cleanup on every failure path.
//
// The NTFS junction case runs only when MTB_TEST_NTFS_JUNCTION=1 is set on
// Windows (it shells out to `mklink /J`). POSIX symlink cases always run.
#include "../Source/Core/clone_working_file_store.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace mtb::clone;
namespace fs = std::filesystem;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << '\n'; }
}
std::string read_all(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
std::vector<std::byte> bytes_of(const std::string& s) {
    std::vector<std::byte> out(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) out[i] = static_cast<std::byte>(s[i]);
    return out;
}
bool no_partials(const fs::path& dir) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(dir, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (it->path().filename().string().find(".mtb-partial-") != std::string::npos)
            return false;
    }
    return true;
}
} // namespace

int main() {
    const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = fs::temp_directory_path() / ("mtb_clone_safety_" + suffix);
    std::error_code ec;
    if (!fs::create_directory(root, ec) || ec) return 1;
    const auto outside = fs::temp_directory_path() / ("mtb_clone_outside_" + suffix);
    fs::create_directory(outside, ec);
    const CloneFolderLayout layout(root);
    const CloneWorkingFileStore store(layout);
    if (CloneFolderManager(layout).ensure_created() != FolderCreateError::None) return 2;
    const auto work = layout.working_data();
    const auto payload = bytes_of("payload");

    // 1. A stale partial file with the old predictable name no longer blocks a write.
    {
        fs::create_directories(work / "stale", ec);
        std::ofstream(work / "stale" / "a.bin.mtb-partial") << "junk";
        std::ofstream(work / "stale" / "a.bin.mtb-stream-partial") << "junk";
        check(store.write("stale/a.bin", payload, payload.size()) == StageFileError::None,
              "stale legacy partial file must not block a new write");
        check(read_all(work / "stale" / "a.bin") == "payload", "stale: content");
        check(read_all(work / "stale" / "a.bin.mtb-partial") == "junk",
              "stale: an unrelated file is never truncated or adopted");
    }

    // 2. Failure paths leave no partial file behind.
    {
        check(store.write_stream("fail/short.bin", 10U,
                  [&](const auto& sink) { return sink(payload); }) == StageFileError::SizeMismatch,
              "short stream reports SizeMismatch");
        check(store.write_stream("fail/over.bin", 3U,
                  [&](const auto& sink) { return sink(payload); }) == StageFileError::SizeMismatch,
              "overlong stream reports SizeMismatch");
        check(store.write_stream("fail/refused.bin", payload.size(),
                  [&](const auto& sink) { (void)sink(payload); return false; }) ==
                  StageFileError::WriteFailed,
              "producer that reports failure after a full write -> WriteFailed");
        check(store.write_stream("fail/throws.bin", payload.size(),
                  [&](const auto&) -> bool { throw std::runtime_error("boom"); }) !=
                  StageFileError::None,
              "throwing producer fails");
        check(!fs::exists(work / "fail" / "short.bin") && !fs::exists(work / "fail" / "over.bin") &&
              !fs::exists(work / "fail" / "refused.bin") && !fs::exists(work / "fail" / "throws.bin"),
              "failed writes publish nothing");
        check(no_partials(work), "failed writes leave no partial files");
    }

    // 3. Concurrent writers to one destination: exactly one wins, content intact.
    {
        constexpr int writers = 8;
        std::atomic<int> winners{0}, exists{0}, other{0};
        std::atomic<bool> go{false};
        std::vector<std::thread> threads;
        for (int i = 0; i < writers; ++i) {
            threads.emplace_back([&, i] {
                const auto mine = bytes_of("writer-" + std::to_string(i) + std::string(4096, 'x'));
                while (!go.load()) std::this_thread::yield();
                switch (store.write("race/one.bin", mine, mine.size())) {
                case StageFileError::None: ++winners; break;
                case StageFileError::DestinationExists: ++exists; break;
                default: ++other; break;
                }
            });
        }
        go = true;
        for (auto& t : threads) t.join();
        check(winners == 1, "exactly one concurrent writer publishes");
        check(exists == writers - 1, "every other writer gets DestinationExists");
        check(other == 0, "no concurrent writer fails unexpectedly");
        const auto content = read_all(work / "race" / "one.bin");
        check(content.rfind("writer-", 0) == 0 && content.size() == 4096U + 8U,
              "published file is one writer's complete content");
        check(no_partials(work / "race"), "race leaves no partial files");
    }

    // 4. Concurrent writers to distinct files in a shared new directory all succeed.
    {
        constexpr int writers = 8;
        std::atomic<int> ok{0};
        std::vector<std::thread> threads;
        for (int i = 0; i < writers; ++i)
            threads.emplace_back([&, i] {
                const auto name = "shared/deep/file" + std::to_string(i) + ".bin";
                if (store.write(name, payload, payload.size()) == StageFileError::None) ++ok;
            });
        for (auto& t : threads) t.join();
        check(ok == writers, "distinct concurrent writers in one new directory all succeed");
    }

#ifndef _WIN32
    // 5. A symlinked parent directory is refused and nothing is written outside.
    {
        fs::create_directory_symlink(outside, work / "linked", ec);
        if (!ec) {
            check(store.write("linked/escape.bin", payload, payload.size()) ==
                      StageFileError::LinkOrReparsePoint,
                  "symlinked parent directory is refused");
            check(store.write("linked/sub/escape.bin", payload, payload.size()) ==
                      StageFileError::LinkOrReparsePoint,
                  "directories are never created through a symlink");
            check(!fs::exists(outside / "escape.bin") && !fs::exists(outside / "sub"),
                  "nothing is created outside the working folder");
        } else {
            std::cerr << "note: symlinks unavailable, case 5 skipped\n";
        }
    }
    // 6. A symlink at the destination is never followed or replaced.
    {
        const auto victim = outside / "victim.txt";
        std::ofstream(victim) << "original";
        fs::create_directories(work / "dest", ec);
        fs::create_symlink(victim, work / "dest" / "target.bin", ec);
        if (!ec) {
            check(store.write("dest/target.bin", payload, payload.size()) ==
                      StageFileError::DestinationExists,
                  "symlink at destination reports DestinationExists");
            check(read_all(victim) == "original", "symlink target is untouched");
            check(fs::is_symlink(fs::symlink_status(work / "dest" / "target.bin")),
                  "the link itself is not replaced");
        }
    }
    // 7. The working-data root itself being a symlink is refused.
    {
        const auto root2 = fs::temp_directory_path() / ("mtb_clone_rootlink_" + suffix);
        fs::create_directory(root2, ec);
        const CloneFolderLayout layout2(root2);
        if (CloneFolderManager(layout2).ensure_created() == FolderCreateError::None) {
            fs::remove(layout2.working_data(), ec);
            fs::create_directory_symlink(outside, layout2.working_data(), ec);
            if (!ec) {
                const CloneWorkingFileStore store2(layout2);
                check(store2.write("x.bin", payload, payload.size()) != StageFileError::None,
                      "symlinked working-data root is refused");
                check(!fs::exists(outside / "x.bin"), "nothing written through a linked root");
            }
        }
        fs::remove_all(root2, ec);
    }
#else
    // 5w. Opt-in NTFS junction redirection test.
    if (const char* flag = std::getenv("MTB_TEST_NTFS_JUNCTION"); flag && std::string(flag) == "1") {
        const auto junction = work / "junction";
        const std::string command = "cmd /c mklink /J \"" + junction.string() + "\" \"" +
                                    outside.string() + "\" >nul";
        if (std::system(command.c_str()) == 0) {
            check(store.write("junction/escape.bin", payload, payload.size()) ==
                      StageFileError::LinkOrReparsePoint,
                  "NTFS junction parent is refused");
            check(store.write("junction/sub/escape.bin", payload, payload.size()) ==
                      StageFileError::LinkOrReparsePoint,
                  "directories are never created through a junction");
            check(!fs::exists(outside / "escape.bin") && !fs::exists(outside / "sub"),
                  "nothing written through the junction");
            RemoveDirectoryW(junction.c_str());
        } else {
            ++failures;
            std::cerr << "FAIL: could not create NTFS junction\n";
        }
    } else {
        std::cout << "NTFS junction case not requested (set MTB_TEST_NTFS_JUNCTION=1)\n";
    }
#endif

    fs::remove_all(root, ec);
    fs::remove_all(outside, ec);
    if (failures) std::cerr << failures << " check(s) failed\n";
    else std::cout << "clone_working_file_store_safety_test: all checks passed\n";
    return failures == 0 ? 0 : 10;
}
