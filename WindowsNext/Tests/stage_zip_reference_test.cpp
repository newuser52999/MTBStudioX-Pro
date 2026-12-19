// Stage ZIP export checked by an independent reader.
//
// Random stage folders (nested folders, empty files, files that cross the
// writer's 64 KiB buffer, UTF-8 names, empty folders) are archived with
// write_stage_zip and read back from the end-of-central-directory record:
// every central entry must match its local header, hold the file's exact bytes
// and a CRC-32 computed here with a table, and the entries must be contiguous.
// The archive must list the folder's regular files in UTF-8 byte order, so the
// same folder built in a different order gives byte-identical archives.
// Sizes that equal a ZIP64 marker and names a reader could split differently
// are refused.
#include "../Source/Core/stage_zip.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <streambuf>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

int failures = 0;
void check(bool ok, int id, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "check %d failed: %s\n", id, what);
        ++failures;
    }
}

std::uint32_t reference_crc(const std::string& data)
{
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1U) ? 0xedb88320U ^ (c >> 1U) : c >> 1U;
            }
            t[n] = c;
        }
        return t;
    }();
    std::uint32_t c = 0xffffffffU;
    for (const unsigned char byte : data) {
        c = table[(c ^ byte) & 0xffU] ^ (c >> 8U);
    }
    return c ^ 0xffffffffU;
}

struct Entry {
    std::string name;
    std::string data;
};

// Reads a stored ZIP32 archive with no comment. Returns false with a reason if
// anything is inconsistent.
bool read_zip(const std::string& z, std::vector<Entry>& out, std::string& why)
{
    out.clear();
    const auto u = [&z](std::size_t at, unsigned n, std::uint32_t& v) {
        if (at + n > z.size()) {
            return false;
        }
        v = 0;
        for (unsigned i = 0; i < n; ++i) {
            v |= static_cast<std::uint32_t>(static_cast<unsigned char>(z[at + i])) << (8U * i);
        }
        return true;
    };
    if (z.size() < 22) {
        why = "short";
        return false;
    }
    const std::size_t eocd = z.size() - 22;
    std::uint32_t sig, disk, cd_disk, here, total, cd_size, cd_offset, comment;
    if (!u(eocd, 4, sig) || sig != 0x06054b50U || !u(eocd + 4, 2, disk) ||
        !u(eocd + 6, 2, cd_disk) || !u(eocd + 8, 2, here) || !u(eocd + 10, 2, total) ||
        !u(eocd + 12, 4, cd_size) || !u(eocd + 16, 4, cd_offset) ||
        !u(eocd + 20, 2, comment) || disk || cd_disk || here != total || comment ||
        static_cast<std::uint64_t>(cd_offset) + cd_size != eocd) {
        why = "end record";
        return false;
    }
    std::size_t at = cd_offset;
    std::uint64_t next_local = 0;
    for (std::uint32_t i = 0; i < total; ++i) {
        std::uint32_t c[17];
        const unsigned widths[17] = {4, 2, 2, 2, 2, 4, 4, 4, 4, 2, 2, 2, 2, 2, 4, 4, 0};
        std::size_t p = at;
        for (int k = 0; k < 16; ++k) {
            if (!u(p, widths[k], c[k])) {
                why = "central short";
                return false;
            }
            p += widths[k];
        }
        // sig, made-by, needed, flags, method, time+date (4), crc, csize,
        // usize, name, extra, comment, disk, internal, external, offset
        if (c[0] != 0x02014b50U || c[2] != 20U || c[3] != 0x0800U || c[4] != 0U ||
            c[5] != (33U << 16U) || c[7] != c[8] || c[10] || c[11] || c[12] ||
            c[13] || c[14] || c[7] == 0xffffffffU || c[15] == 0xffffffffU) {
            why = "central fields";
            return false;
        }
        if (p + c[9] > cd_offset + static_cast<std::size_t>(cd_size)) {
            why = "central name";
            return false;
        }
        Entry e;
        e.name = z.substr(p, c[9]);
        at = p + c[9];
        // Local header must agree.
        const std::size_t l = c[15];
        if (l != next_local) {
            why = "entries not contiguous";
            return false;
        }
        std::uint32_t ls, lneed, lflag, lmethod, ltime, lcrc, lcs, lus, lname, lextra;
        if (!u(l, 4, ls) || !u(l + 4, 2, lneed) || !u(l + 6, 2, lflag) ||
            !u(l + 8, 2, lmethod) || !u(l + 10, 4, ltime) || !u(l + 14, 4, lcrc) ||
            !u(l + 18, 4, lcs) || !u(l + 22, 4, lus) || !u(l + 26, 2, lname) ||
            !u(l + 28, 2, lextra) || ls != 0x04034b50U || lneed != 20U ||
            lflag != c[3] || lmethod != 0 || ltime != c[5] || lcrc != c[6] ||
            lcs != c[7] || lus != c[8] || lname != c[9] || lextra != 0 ||
            z.compare(l + 30, lname, e.name) != 0) {
            why = "local header for " + e.name;
            return false;
        }
        const std::size_t data_at = l + 30 + lname;
        if (data_at + lcs > cd_offset) {
            why = "data past central directory";
            return false;
        }
        e.data = z.substr(data_at, lcs);
        if (reference_crc(e.data) != lcrc) {
            why = "crc for " + e.name;
            return false;
        }
        next_local = data_at + lcs;
        out.push_back(std::move(e));
    }
    if (next_local != cd_offset || at != eocd) {
        why = "gaps";
        return false;
    }
    return true;
}

bool write_file(const fs::path& path, const std::string& data)
{
    std::ofstream f(path, std::ios::binary);
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(f);
}

std::string zip_of(const fs::path& dir, bool& ok)
{
    std::ostringstream out(std::ios::binary | std::ios::out);
    ok = mtb::stage::write_stage_zip(dir, out);
    return out.str();
}

struct NullBuffer : std::streambuf {
    std::uint64_t written = 0;
    int overflow(int c) override
    {
        ++written;
        return traits_type::not_eof(c);
    }
    std::streamsize xsputn(const char*, std::streamsize n) override
    {
        written += static_cast<std::uint64_t>(n);
        return n;
    }
};

} // namespace

int main()
{
    const auto root = fs::temp_directory_path() /
        ("mtb_zip_ref_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) {
        return 1;
    }
    struct Cleanup {
        fs::path path;
        ~Cleanup()
        {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{root};

    // Name parts: ASCII, digits, punctuation the stage packer can produce and
    // UTF-8 (e, Japanese, emoji). Unique ignoring ASCII case, so the trees are
    // the same on case-insensitive file systems.
    const std::vector<std::string> parts = {
        "a", "B", "c1", "layer", "Layer_2", "sky-bg", "z", "0", "9x", "_",
        "caf\xc3\xa9", "\xe6\xa3\xae", "\xf0\x9f\x8c\xb2", "a b", "x.png",
        "y.mtbStage", "\xc3\xa9t\xc3\xa9"};
    std::mt19937_64 rng(0x5747a2e5ULL);
    std::size_t files_checked = 0, bytes_checked = 0;

    for (int trial = 0; trial < 40; ++trial) {
        // Plan a tree: map from relative UTF-8 name to contents.
        std::map<std::string, std::string> plan;
        std::set<std::string> folded;
        std::vector<std::string> empty_dirs;
        const auto fold = [](std::string s) {
            for (auto& ch : s) {
                if (ch >= 'A' && ch <= 'Z') {
                    ch = static_cast<char>(ch - 'A' + 'a');
                }
            }
            return s;
        };
        const int count = static_cast<int>(rng() % 25);
        std::set<std::string> dirs_used;
        for (int k = 0; k < count; ++k) {
            const int depth = static_cast<int>(rng() % 4);
            std::string name;
            for (int d = 0; d <= depth; ++d) {
                if (d) {
                    name += '/';
                }
                name += parts[rng() % parts.size()];
            }
            // A file may not share a name with a folder on its path or another file.
            bool clash = folded.count(fold(name)) != 0 || dirs_used.count(fold(name)) != 0;
            for (std::size_t s = name.find('/'); !clash && s != std::string::npos;
                 s = name.find('/', s + 1)) {
                clash = folded.count(fold(name.substr(0, s))) != 0;
            }
            if (clash) {
                continue;
            }
            for (std::size_t s = name.find('/'); s != std::string::npos; s = name.find('/', s + 1)) {
                dirs_used.insert(fold(name.substr(0, s)));
            }
            std::size_t size;
            switch (rng() % 5) {
            case 0: size = 0; break;
            case 1: size = 65536; break;
            case 2: size = 65536 + 1 + rng() % 70000; break;
            default: size = rng() % 300; break;
            }
            std::string data(size, '\0');
            for (auto& ch : data) {
                ch = static_cast<char>(rng());
            }
            folded.insert(fold(name));
            plan[name] = std::move(data);
        }
        if (rng() % 2) {
            empty_dirs.push_back("empty_" + std::to_string(trial));
        }

        // Build it twice, in opposite orders.
        const auto build = [&](const fs::path& dir, bool reverse) {
            if (!fs::create_directory(dir)) {
                return false;
            }
            std::vector<std::pair<std::string, std::string>> order(plan.begin(), plan.end());
            if (reverse) {
                std::reverse(order.begin(), order.end());
            }
            for (const auto& [name, data] : order) {
                const auto path = dir / mtb::utf8_path(name);
                fs::create_directories(path.parent_path());
                if (!write_file(path, data)) {
                    return false;
                }
            }
            for (const auto& e : empty_dirs) {
                fs::create_directories(dir / e);
            }
            return true;
        };
        const auto one = root / ("t" + std::to_string(trial) + "a");
        const auto two = root / ("t" + std::to_string(trial) + "b");
        if (!build(one, false) || !build(two, true)) {
            check(false, 1, "could not build a test folder");
            break;
        }

        bool ok1 = false, ok2 = false, ok3 = false;
        const auto z1 = zip_of(one, ok1);
        const auto z2 = zip_of(two, ok2);
        const auto z3 = zip_of(one, ok3);
        check(ok1 && ok2 && ok3, 2, "write_stage_zip refused an ordinary folder");
        check(z1 == z3, 3, "two exports of one folder differ");
        check(z1 == z2, 4, "the same folder built in another order gives another archive");

        std::vector<Entry> entries;
        std::string why;
        const bool read = read_zip(z1, entries, why);
        if (!read) {
            std::fprintf(stderr, "trial %d: %s\n", trial, why.c_str());
        }
        check(read, 5, "the archive does not read back");
        if (!read) {
            continue;
        }
        check(entries.size() == plan.size(), 6, "archive lists a different number of files");
        bool sorted = true, same = true;
        for (std::size_t k = 0; k < entries.size(); ++k) {
            if (k && !(entries[k - 1].name < entries[k].name)) {
                sorted = false;
            }
            const auto found = plan.find(entries[k].name);
            if (found == plan.end() || found->second != entries[k].data) {
                same = false;
            } else {
                ++files_checked;
                bytes_checked += entries[k].data.size();
            }
        }
        check(sorted, 7, "entries are not in UTF-8 byte order");
        check(same, 8, "an entry's name or bytes differ from the folder");
    }

    // An empty folder is a valid empty archive.
    {
        const auto dir = root / "nothing";
        fs::create_directories(dir / "sub" / "deeper");
        bool ok = false;
        const auto z = zip_of(dir, ok);
        std::vector<Entry> entries;
        std::string why;
        check(ok && z.size() == 22 && read_zip(z, entries, why) && entries.empty(), 9,
              "an empty folder does not give an empty archive");
    }

    // A stream that cannot be written reports failure.
    {
        const auto dir = root / "t0a";
        std::ostringstream out(std::ios::binary | std::ios::out);
        out.setstate(std::ios::badbit);
        check(!mtb::stage::write_stage_zip(dir, out), 10, "a failed stream reported success");
    }

    // A file instead of a folder is refused.
    {
        const auto file = root / "plain.bin";
        write_file(file, "x");
        std::ostringstream out(std::ios::binary | std::ios::out);
        check(!mtb::stage::write_stage_zip(file, out), 11, "a file was archived as a folder");
    }

#ifndef _WIN32
    // Backslash is a folder separator to ZIP readers on Windows: a Linux name
    // "a\..\..\x" would unpack outside the target folder there.
    {
        const auto dir = root / "backslash";
        fs::create_directory(dir);
        write_file(dir / "ok.txt", "fine");
        write_file(dir / "a\\..\\..\\evil.txt", "x");
        std::ostringstream out(std::ios::binary | std::ios::out);
        check(!mtb::stage::write_stage_zip(dir, out), 12, "a name with a backslash was archived");
    }

    // A size of exactly 0xFFFFFFFF is the ZIP64 marker and is refused before
    // any of the file is read (sparse file, so this is quick).
    {
        const auto dir = root / "huge";
        fs::create_directory(dir);
        write_file(dir / "big.bin", "");
        std::error_code error;
        fs::resize_file(dir / "big.bin", 0xffffffffULL, error);
        if (!error) {
            NullBuffer sink;
            std::ostream out(&sink);
            const auto started = std::chrono::steady_clock::now();
            const bool written = mtb::stage::write_stage_zip(dir, out);
            const auto took = std::chrono::steady_clock::now() - started;
            check(!written, 13, "a 0xFFFFFFFF-byte file was archived without ZIP64");
            check(took < std::chrono::seconds(2), 14, "the oversize file was read before refusing");
            fs::remove(dir / "big.bin", error);
        }
    }

    // A link is refused (it could point outside the package).
    {
        const auto dir = root / "linked";
        fs::create_directory(dir);
        write_file(dir / "real.txt", "r");
        std::error_code error;
        fs::create_symlink(dir / "real.txt", dir / "link.txt", error);
        if (!error) {
            std::ostringstream out(std::ios::binary | std::ios::out);
            check(!mtb::stage::write_stage_zip(dir, out), 15, "a symbolic link was archived");
        }
    }
#endif

    std::printf("stage_zip_reference: %zu files, %zu bytes checked, %d failure(s)\n",
                files_checked, bytes_checked, failures);
    return failures == 0 ? 0 : 1;
}
