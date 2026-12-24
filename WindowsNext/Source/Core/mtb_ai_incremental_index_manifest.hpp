#pragma once
// MTBStudioX Pro — revision-aware incremental source-index manifest.
// C++17, header-only. The host computes SHA-256 from actual file bytes and
// supplies records; durable writes must use the host's atomic-replace adapter.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace mtb::ai::architecture {

enum class IndexDisposition : std::uint8_t { Unchanged, Added, Changed, Removed, ConfigurationChanged };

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
    std::size_t records = 0;
    std::size_t unchanged = 0;
    std::size_t added = 0;
    std::size_t changed = 0;
    std::size_t removed = 0;
    std::size_t configuration_changed = 0;
    bool valid = false;
    std::string error;
};

class IncrementalIndexManifest {
    static constexpr std::size_t kMaxRecords = 32768;
    static constexpr std::size_t kMaxPath = 512;
    static constexpr std::size_t kMaxConfiguration = 128;
    std::string revision_;
    std::vector<IndexedFileRecord> records_;

    static bool safe_path(const std::string& path) {
        if (path.empty() || path.size() > kMaxPath || path.front() == '/' ||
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
    static bool valid_record(const IndexedFileRecord& r, const std::string& revision) {
        return safe_path(r.relative_path) && valid_hash(r.sha256) &&
            !r.configuration.empty() && r.configuration.size() <= kMaxConfiguration &&
            r.source_revision == revision;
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
        for (const unsigned char c : bytes) {
            hash ^= c;
            hash *= 1099511628211ull;
        }
        return hash;
    }
    static std::string checksum_text(const std::string& bytes) {
        std::ostringstream out;
        out << std::hex << std::setw(16) << std::setfill('0') << checksum(bytes);
        return out.str();
    }
    std::size_t find(const std::string& path, const std::string& config) const {
        for (std::size_t i = 0; i < records_.size(); ++i)
            if (records_[i].relative_path == path &&
                records_[i].configuration == config) return i;
        return records_.size();
    }

public:
    explicit IncrementalIndexManifest(std::string revision) : revision_(std::move(revision)) {}
    const std::string& source_revision() const noexcept { return revision_; }
    const std::vector<IndexedFileRecord>& records() const noexcept { return records_; }

    bool upsert(const IndexedFileRecord& record) {
        if (revision_.empty() || revision_.size() > 128 ||
            !valid_record(record, revision_)) return false;
        const auto index = find(record.relative_path, record.configuration);
        if (index == records_.size()) {
            if (records_.size() >= kMaxRecords) return false;
            records_.push_back(record);
        } else {
            records_[index] = record;
        }
        return true;
    }

    // Compare a complete host-provided file/configuration snapshot to this
    // manifest. Missing old entries are reported as removed, never silently
    // retained as current. Caller decides when to commit the new manifest.
    std::vector<IndexDelta> compare(const std::vector<IndexedFileRecord>& current,
                                    ManifestReport& report) const {
        report = {};
        std::vector<IndexDelta> deltas;
        if (current.size() > kMaxRecords) {
            report.error = "Current snapshot exceeds manifest capacity.";
            return deltas;
        }
        std::vector<bool> seen(records_.size(), false);
        for (const auto& item : current) {
            if (!valid_record(item, revision_)) {
                report.error = "Invalid current file record or source revision mismatch.";
                return {};
            }
            for (const auto& prior : current) {
                if (&prior != &item && prior.relative_path == item.relative_path &&
                    prior.configuration == item.configuration) {
                    report.error = "Duplicate path/configuration in current snapshot.";
                    return {};
                }
            }
            const auto index = find(item.relative_path, item.configuration);
            IndexDelta delta;
            delta.relative_path = item.relative_path;
            delta.current_hash = item.sha256;
            if (index == records_.size()) {
                delta.disposition = IndexDisposition::Added;
                ++report.added;
            } else {
                seen[index] = true;
                delta.previous_hash = records_[index].sha256;
                if (records_[index].sha256 == item.sha256) {
                    delta.disposition = IndexDisposition::Unchanged;
                    ++report.unchanged;
                } else {
                    delta.disposition = IndexDisposition::Changed;
                    ++report.changed;
                }
            }
            deltas.push_back(std::move(delta));
        }
        for (std::size_t i = 0; i < records_.size(); ++i) {
            if (!seen[i]) {
                deltas.push_back({IndexDisposition::Removed,
                    records_[i].relative_path, records_[i].sha256, {}});
                ++report.removed;
            }
        }
        report.records = current.size();
        report.valid = true;
        return deltas;
    }

    // Deterministic text format: header, revision, records, FNV-1a trailer.
    // All free-form strings are hex encoded, so delimiters/newlines are safe.
    std::string serialize() const {
        std::string payload = "MTBAIMANIFEST 1\n" + hex_encode(revision_) + "\n";
        auto sorted = records_;
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
            if (a.relative_path != b.relative_path) return a.relative_path < b.relative_path;
            return a.configuration < b.configuration;
        });
        for (const auto& r : sorted) {
            payload += hex_encode(r.relative_path) + "\t" + r.sha256 + "\t" +
                hex_encode(r.configuration) + "\n";
        }
        return payload + "FNV1A64 " + checksum_text(payload) + "\n";
    }

    bool load(const std::string& bytes, std::string* error = nullptr) {
        auto fail = [&](const char* message) {
            if (error) *error = message;
            return false;
        };
        if (bytes.size() > 16u * 1024u * 1024u) return fail("Manifest exceeds size limit.");
        const auto trailer = bytes.rfind("FNV1A64 ");
        if (trailer == std::string::npos || trailer == 0 || bytes.back() != '\n')
            return fail("Missing manifest checksum trailer.");
        const auto payload = bytes.substr(0, trailer);
        const auto end = bytes.find('\n', trailer);
        if (end == std::string::npos || bytes.substr(trailer + 8, end - trailer - 8) != checksum_text(payload))
            return fail("Manifest checksum mismatch.");
        std::istringstream input(payload);
        std::string header, encoded_revision;
        if (!std::getline(input, header) || header != "MTBAIMANIFEST 1" ||
            !std::getline(input, encoded_revision)) return fail("Unsupported manifest header.");
        std::string decoded_revision;
        if (!hex_decode(encoded_revision, decoded_revision) || decoded_revision != revision_)
            return fail("Manifest source revision mismatch.");
        std::vector<IndexedFileRecord> candidate;
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty()) continue;
            const auto a = line.find('\t'), b = line.find('\t', a == std::string::npos ? a : a + 1);
            if (a == std::string::npos || b == std::string::npos ||
                line.find('\t', b + 1) != std::string::npos)
                return fail("Malformed manifest record.");
            IndexedFileRecord record;
            if (!hex_decode(line.substr(0, a), record.relative_path) ||
                !hex_decode(line.substr(b + 1), record.configuration))
                return fail("Malformed hex field.");
            record.sha256 = line.substr(a + 1, b - a - 1);
            record.source_revision = revision_;
            if (!valid_record(record, revision_) || candidate.size() >= kMaxRecords)
                return fail("Invalid record or manifest capacity exceeded.");
            for (const auto& old : candidate)
                if (old.relative_path == record.relative_path &&
                    old.configuration == record.configuration)
                    return fail("Duplicate manifest record.");
            candidate.push_back(std::move(record));
        }
        records_.swap(candidate);
        if (error) error->clear();
        return true;
    }
};

} // namespace mtb::ai::architecture
