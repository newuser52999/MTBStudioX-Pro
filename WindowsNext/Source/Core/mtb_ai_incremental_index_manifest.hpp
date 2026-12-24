#pragma once
// MTBStudioX Pro — persistent, repository-scoped incremental source manifest.
// C++17, header-only. Host computes SHA-256 and performs atomic file replacement.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::architecture {

enum class IndexDisposition : std::uint8_t { Unchanged, Added, Changed, Removed };
struct IndexedFileRecord {
    std::string relative_path;
    std::string sha256;
    std::string configuration;
    std::string source_revision;
};
struct IndexDelta {
    IndexDisposition disposition = IndexDisposition::Added;
    std::string relative_path;
    std::string previous_hash;
    std::string current_hash;
};
struct ManifestReport {
    std::size_t records = 0, unchanged = 0, added = 0, changed = 0, removed = 0;
    bool valid = false;
    std::string error;
};

class IncrementalIndexManifest {
    static constexpr std::size_t kMaxRecords = 32768;
    std::string repository_id_;
    std::string current_revision_;
    std::vector<IndexedFileRecord> records_;

    static bool safe_path(const std::string& path) {
        if (path.empty() || path.size() > 512 || path.front() == '/' ||
            path.find('\\') != std::string::npos || path.find(':') != std::string::npos)
            return false;
        std::size_t start = 0;
        while (start < path.size()) {
            const auto end = path.find('/', start);
            const auto part = path.substr(start, end == std::string::npos
                ? std::string::npos : end - start);
            if (part.empty() || part == "." || part == "..") return false;
            start = end == std::string::npos ? path.size() : end + 1;
        }
        return true;
    }
    static bool valid_hash(const std::string& hash) {
        if (hash.size() != 64) return false;
        for (const unsigned char c : hash)
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                  (c >= 'A' && c <= 'F'))) return false;
        return true;
    }
    static bool valid_record(const IndexedFileRecord& r) {
        return safe_path(r.relative_path) && valid_hash(r.sha256) &&
            !r.configuration.empty() && r.configuration.size() <= 128 &&
            !r.source_revision.empty() && r.source_revision.size() <= 128;
    }
    static std::string hex_encode(const std::string& value) {
        static constexpr char digits[] = "0123456789abcdef";
        std::string out;
        out.reserve(value.size() * 2);
        for (const unsigned char c : value) {
            out.push_back(digits[c >> 4]);
            out.push_back(digits[c & 15]);
        }
        return out;
    }
    static bool hex_decode(const std::string& input, std::string& output) {
        if (input.size() % 2) return false;
        output.clear();
        output.reserve(input.size() / 2);
        auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        for (std::size_t i = 0; i < input.size(); i += 2) {
            const int hi = nibble(input[i]), lo = nibble(input[i + 1]);
            if (hi < 0 || lo < 0) return false;
            output.push_back(static_cast<char>((hi << 4) | lo));
        }
        return true;
    }
    static std::uint64_t checksum(const std::string& bytes) {
        std::uint64_t hash = 14695981039346656037ull;
        for (const unsigned char c : bytes) { hash ^= c; hash *= 1099511628211ull; }
        return hash;
    }
    static std::string checksum_text(const std::string& bytes) {
        std::ostringstream out;
        out << std::hex << std::setw(16) << std::setfill('0') << checksum(bytes);
        return out.str();
    }
    std::size_t find(const std::string& path, const std::string& config) const {
        for (std::size_t i = 0; i < records_.size(); ++i)
            if (records_[i].relative_path == path && records_[i].configuration == config) return i;
        return records_.size();
    }

public:
    // repository_id remains stable across commits; current_revision advances.
    IncrementalIndexManifest(std::string repository_id, std::string current_revision)
        : repository_id_(std::move(repository_id)), current_revision_(std::move(current_revision)) {}
    const std::string& repository_id() const noexcept { return repository_id_; }
    const std::string& current_revision() const noexcept { return current_revision_; }
    const std::vector<IndexedFileRecord>& records() const noexcept { return records_; }

    bool upsert(const IndexedFileRecord& record) {
        if (repository_id_.empty() || repository_id_.size() > 256 ||
            current_revision_.empty() || current_revision_.size() > 128 ||
            !valid_record(record) || record.source_revision != current_revision_) return false;
        const auto index = find(record.relative_path, record.configuration);
        if (index == records_.size()) {
            if (records_.size() >= kMaxRecords) return false;
            records_.push_back(record);
        } else records_[index] = record;
        return true;
    }

    std::vector<IndexDelta> compare(const std::vector<IndexedFileRecord>& current,
                                    ManifestReport& report) const {
        report = {};
        if (current.size() > kMaxRecords) { report.error = "Snapshot exceeds capacity."; return {}; }
        std::vector<bool> seen(records_.size(), false);
        std::vector<IndexDelta> deltas;
        for (std::size_t i = 0; i < current.size(); ++i) {
            const auto& item = current[i];
            if (!valid_record(item) || item.source_revision != current_revision_) {
                report.error = "Invalid record or current source revision mismatch."; return {};
            }
            for (std::size_t j = 0; j < i; ++j)
                if (current[j].relative_path == item.relative_path &&
                    current[j].configuration == item.configuration) {
                    report.error = "Duplicate path/configuration in current snapshot."; return {};
                }
            const auto index = find(item.relative_path, item.configuration);
            IndexDelta delta;
            delta.relative_path = item.relative_path;
            delta.current_hash = item.sha256;
            if (index == records_.size()) {
                delta.disposition = IndexDisposition::Added; ++report.added;
            } else {
                seen[index] = true;
                delta.previous_hash = records_[index].sha256;
                if (records_[index].sha256 == item.sha256) {
                    delta.disposition = IndexDisposition::Unchanged; ++report.unchanged;
                } else {
                    delta.disposition = IndexDisposition::Changed; ++report.changed;
                }
            }
            deltas.push_back(std::move(delta));
        }
        for (std::size_t i = 0; i < records_.size(); ++i)
            if (!seen[i]) {
                deltas.push_back({IndexDisposition::Removed, records_[i].relative_path,
                                  records_[i].sha256, {}});
                ++report.removed;
            }
        report.records = current.size();
        report.valid = true;
        return deltas;
    }

    // v2 persists repository identity and per-file revision provenance. This
    // allows a manifest from an older commit to be loaded for incremental diff.
    std::string serialize() const {
        std::string payload = "MTBAIMANIFEST 2\n" + hex_encode(repository_id_) + "\n";
        auto sorted = records_;
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
            if (a.relative_path != b.relative_path) return a.relative_path < b.relative_path;
            return a.configuration < b.configuration;
        });
        for (const auto& r : sorted)
            payload += hex_encode(r.relative_path) + "\t" + r.sha256 + "\t" +
                hex_encode(r.configuration) + "\t" + hex_encode(r.source_revision) + "\n";
        return payload + "FNV1A64 " + checksum_text(payload) + "\n";
    }

    bool load(const std::string& bytes, std::string* error = nullptr) {
        auto fail = [&](const char* message) { if (error) *error = message; return false; };
        if (bytes.size() > 16u * 1024u * 1024u || bytes.empty() || bytes.back() != '\n')
            return fail("Manifest exceeds size limit or is truncated.");
        const auto trailer = bytes.rfind("FNV1A64 ");
        if (trailer == std::string::npos || trailer == 0) return fail("Missing checksum trailer.");
        const auto end = bytes.find('\n', trailer);
        if (end != bytes.size() - 1 ||
            bytes.substr(trailer + 8, end - trailer - 8) != checksum_text(bytes.substr(0, trailer)))
            return fail("Checksum mismatch or trailing data.");
        std::istringstream input(bytes.substr(0, trailer));
        std::string header, encoded_repo;
        if (!std::getline(input, header) || header != "MTBAIMANIFEST 2" ||
            !std::getline(input, encoded_repo)) return fail("Unsupported manifest format.");
        std::string decoded_repo;
        if (!hex_decode(encoded_repo, decoded_repo) || decoded_repo != repository_id_)
            return fail("Repository identity mismatch.");
        std::vector<IndexedFileRecord> candidate;
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty()) continue;
            const auto a = line.find('\t');
            const auto b = a == std::string::npos ? a : line.find('\t', a + 1);
            const auto c = b == std::string::npos ? b : line.find('\t', b + 1);
            if (a == std::string::npos || b == std::string::npos || c == std::string::npos ||
                line.find('\t', c + 1) != std::string::npos) return fail("Malformed record.");
            IndexedFileRecord r;
            if (!hex_decode(line.substr(0, a), r.relative_path) ||
                !hex_decode(line.substr(b + 1, c - b - 1), r.configuration) ||
                !hex_decode(line.substr(c + 1), r.source_revision)) return fail("Malformed hex field.");
            r.sha256 = line.substr(a + 1, b - a - 1);
            if (!valid_record(r) || candidate.size() >= kMaxRecords)
                return fail("Invalid record or capacity exceeded.");
            for (const auto& old : candidate)
                if (old.relative_path == r.relative_path && old.configuration == r.configuration)
                    return fail("Duplicate record.");
            candidate.push_back(std::move(r));
        }
        records_.swap(candidate);
        if (error) error->clear();
        return true;
    }
};

} // namespace mtb::ai::architecture
