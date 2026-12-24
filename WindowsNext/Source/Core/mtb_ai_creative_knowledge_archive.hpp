#pragma once
// MTBStudioX Pro — bounded, checksummed creative experiment knowledge archive.
// C++17, header-only. The host must persist serialized bytes atomically.
#include "mtb_ai_creative_generation_contract.hpp"
#include "mtb_ai_creative_experiment_ledger.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::creative {

struct CreativeKnowledgeRecord {
    std::string experiment_id;
    Studio studio = Studio::Shared;
    OutputKind output = OutputKind::Mesh;
    std::string task_fingerprint;
    std::string algorithm_id;
    std::string algorithm_version;
    std::string benchmark_version;
    std::string source_revision;
    std::string output_hash;
    std::string evidence_reference;
    std::string lesson;
    ExperimentOutcome outcome = ExperimentOutcome::Failed;
    QualityVector quality;
    std::uint64_t elapsed_milliseconds = 0;
    std::uint64_t peak_memory_bytes = 0;
};

struct KnowledgeQuery {
    Studio studio = Studio::Shared;
    OutputKind output = OutputKind::Mesh;
    std::string task_fingerprint;
    std::size_t limit = 32;
};

class CreativeKnowledgeArchive {
    static constexpr std::size_t kMaxRecords = 65536;
    static constexpr std::size_t kMaxArchiveBytes = 32u * 1024u * 1024u;
    std::string repository_id_;
    std::vector<CreativeKnowledgeRecord> records_;

    static bool bounded(const std::string& s, std::size_t max, bool required = true) {
        return (!required || !s.empty()) && s.size() <= max;
    }
    static bool valid_quality(const QualityVector& q) {
        const double values[] = {q.visual_quality, q.structural_quality,
            q.functional_quality, q.performance_score, q.resource_efficiency};
        for (const auto v : values)
            if (!std::isfinite(v) || v < 0.0 || v > 1.0) return false;
        return true;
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
    static bool valid(const CreativeKnowledgeRecord& r) {
        return bounded(r.experiment_id, 128) &&
            static_cast<unsigned>(r.studio) <= static_cast<unsigned>(Studio::Shared) &&
            static_cast<unsigned>(r.output) <= static_cast<unsigned>(OutputKind::GameplaySystem) &&
            bounded(r.task_fingerprint, 256) && bounded(r.algorithm_id, 256) &&
            bounded(r.algorithm_version, 128) && bounded(r.benchmark_version, 128) &&
            bounded(r.source_revision, 128) && bounded(r.output_hash, 256, false) &&
            bounded(r.evidence_reference, 1024, false) && bounded(r.lesson, 2048, false) &&
            static_cast<unsigned>(r.outcome) <= static_cast<unsigned>(ExperimentOutcome::Cancelled) &&
            valid_quality(r.quality);
    }
    static std::uint32_t quantize(double v) {
        return static_cast<std::uint32_t>(std::llround(v * 1000000.0));
    }
    // Accept canonical unsigned decimal digits only. The standard string
    // conversion routines also accept signs/leading whitespace, which can
    // turn a serialized "-1" into UINT64_MAX on common implementations.
    static bool parse_u64(const std::string& s, std::uint64_t& value) {
        if (s.empty()) return false;
        std::uint64_t parsed = 0;
        for (const unsigned char c : s) {
            if (c < '0' || c > '9') return false;
            const auto digit = static_cast<std::uint64_t>(c - '0');
            if (parsed > (UINT64_MAX - digit) / 10u) return false;
            parsed = parsed * 10u + digit;
        }
        value = parsed;
        return true;
    }
    static double dequantize(const std::string& s, bool& ok) {
        std::uint64_t value = 0;
        if (!parse_u64(s, value) || value > 1000000u) {
            ok = false;
            return 0.0;
        }
        return static_cast<double>(value) / 1000000.0;
    }
    static std::vector<std::string> split_tabs(const std::string& line) {
        std::vector<std::string> fields;
        std::size_t start = 0;
        for (;;) {
            const auto end = line.find('\t', start);
            fields.push_back(line.substr(start, end == std::string::npos
                ? std::string::npos : end - start));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        return fields;
    }

public:
    explicit CreativeKnowledgeArchive(std::string repository_id)
        : repository_id_(std::move(repository_id)) {}
    const std::vector<CreativeKnowledgeRecord>& records() const noexcept { return records_; }
    const std::string& repository_id() const noexcept { return repository_id_; }

    // Experiment IDs are immutable audit identities. Re-importing an ID is
    // rejected rather than overwriting its original outcome, evidence or lesson.
    // A revised experiment must receive a new ID and retain its predecessor link
    // in the host-provided evidence/lesson metadata.
    bool upsert(const CreativeKnowledgeRecord& record) {
        if (!bounded(repository_id_, 256) || !valid(record)) return false;
        for (const auto& existing : records_)
            if (existing.experiment_id == record.experiment_id) return false;
        if (records_.size() >= kMaxRecords) return false;
        records_.push_back(record);
        return true;
    }

    // Import an experiment ledger result while attaching the studio/output
    // context supplied by the generation host.
    bool import_experiment(const ExperimentRecord& experiment, Studio studio, OutputKind output) {
        CreativeKnowledgeRecord record;
        record.experiment_id = experiment.experiment_id;
        record.studio = studio;
        record.output = output;
        record.task_fingerprint = experiment.task_fingerprint;
        record.algorithm_id = experiment.algorithm_id;
        record.algorithm_version = experiment.algorithm_version;
        record.benchmark_version = experiment.benchmark_version;
        record.source_revision = experiment.source_revision;
        record.output_hash = experiment.output_hash;
        record.evidence_reference = experiment.evidence_reference;
        record.lesson = experiment.lesson;
        record.outcome = experiment.outcome;
        record.quality = experiment.quality;
        record.elapsed_milliseconds = experiment.elapsed_milliseconds;
        record.peak_memory_bytes = experiment.peak_memory_bytes;
        return upsert(record);
    }

    std::vector<CreativeKnowledgeRecord> query(const KnowledgeQuery& query) const {
        std::vector<CreativeKnowledgeRecord> result;
        if (query.limit == 0 || query.limit > 1024 ||
            !bounded(query.task_fingerprint, 256)) return result;
        for (const auto& r : records_) {
            if (r.studio == query.studio && r.output == query.output &&
                r.task_fingerprint == query.task_fingerprint) {
                result.push_back(r);
            }
        }
        std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
            const auto rank = [](ExperimentOutcome o) {
                return o == ExperimentOutcome::Succeeded ? 3 :
                    o == ExperimentOutcome::Partial ? 2 :
                    o == ExperimentOutcome::Failed ? 1 : 0;
            };
            if (rank(a.outcome) != rank(b.outcome)) return rank(a.outcome) > rank(b.outcome);
            const auto score = [](const QualityVector& q) {
                return q.visual_quality * 0.25 + q.structural_quality * 0.25 +
                    q.functional_quality * 0.25 + q.performance_score * 0.15 +
                    q.resource_efficiency * 0.10;
            };
            return score(a.quality) > score(b.quality);
        });
        if (result.size() > query.limit) result.resize(query.limit);
        return result;
    }

    std::string serialize() const {
        std::string payload = "MTBCREATIVEARCHIVE 1\n" + hex_encode(repository_id_) + "\n";
        auto sorted = records_;
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
            return a.experiment_id < b.experiment_id;
        });
        for (const auto& r : sorted) {
            payload += hex_encode(r.experiment_id) + "\t" +
                std::to_string(static_cast<unsigned>(r.studio)) + "\t" +
                std::to_string(static_cast<unsigned>(r.output)) + "\t" +
                hex_encode(r.task_fingerprint) + "\t" + hex_encode(r.algorithm_id) + "\t" +
                hex_encode(r.algorithm_version) + "\t" + hex_encode(r.benchmark_version) + "\t" +
                hex_encode(r.source_revision) + "\t" + hex_encode(r.output_hash) + "\t" +
                hex_encode(r.evidence_reference) + "\t" + hex_encode(r.lesson) + "\t" +
                std::to_string(static_cast<unsigned>(r.outcome)) + "\t" +
                std::to_string(quantize(r.quality.visual_quality)) + "\t" +
                std::to_string(quantize(r.quality.structural_quality)) + "\t" +
                std::to_string(quantize(r.quality.functional_quality)) + "\t" +
                std::to_string(quantize(r.quality.performance_score)) + "\t" +
                std::to_string(quantize(r.quality.resource_efficiency)) + "\t" +
                std::to_string(r.elapsed_milliseconds) + "\t" +
                std::to_string(r.peak_memory_bytes) + "\n";
        }
        return payload + "FNV1A64 " + checksum_text(payload) + "\n";
    }

    bool load(const std::string& bytes, std::string* error = nullptr) {
        auto fail = [&](const char* message) { if (error) *error = message; return false; };
        if (bytes.empty() || bytes.size() > kMaxArchiveBytes || bytes.back() != '\n')
            return fail("Archive is empty, oversized or truncated.");
        const auto trailer = bytes.rfind("FNV1A64 ");
        if (trailer == std::string::npos || trailer == 0) return fail("Missing checksum trailer.");
        const auto end = bytes.find('\n', trailer);
        if (end != bytes.size() - 1 ||
            bytes.substr(trailer + 8, end - trailer - 8) != checksum_text(bytes.substr(0, trailer)))
            return fail("Checksum mismatch or trailing data.");
        std::istringstream input(bytes.substr(0, trailer));
        std::string header, encoded_repo;
        if (!std::getline(input, header) || header != "MTBCREATIVEARCHIVE 1" ||
            !std::getline(input, encoded_repo)) return fail("Unsupported archive format.");
        std::string repo;
        if (!hex_decode(encoded_repo, repo) || repo != repository_id_)
            return fail("Repository identity mismatch.");
        std::vector<CreativeKnowledgeRecord> candidate;
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty()) continue;
            const auto fields = split_tabs(line);
            if (fields.size() != 19) return fail("Malformed archive record.");
            CreativeKnowledgeRecord r;
            bool ok = true;
            auto parse_enum = [&](std::size_t i, unsigned& value) {
                std::uint64_t parsed = 0;
                if (!parse_u64(fields[i], parsed) || parsed > 255) { ok = false; return; }
                value = static_cast<unsigned>(parsed);
            };
            unsigned studio = 0, output = 0, outcome = 0;
            parse_enum(1, studio); parse_enum(2, output); parse_enum(11, outcome);
            if (studio > static_cast<unsigned>(Studio::Shared) ||
                output > static_cast<unsigned>(OutputKind::GameplaySystem) ||
                outcome > static_cast<unsigned>(ExperimentOutcome::Cancelled)) ok = false;
            r.studio = static_cast<Studio>(studio);
            r.output = static_cast<OutputKind>(output);
            r.outcome = static_cast<ExperimentOutcome>(outcome);
            std::string* strings[] = {&r.experiment_id, &r.task_fingerprint, &r.algorithm_id,
                &r.algorithm_version, &r.benchmark_version, &r.source_revision,
                &r.output_hash, &r.evidence_reference, &r.lesson};
            const std::size_t field_indices[] = {0,3,4,5,6,7,8,9,10};
            for (std::size_t i = 0; i < 9; ++i)
                if (!hex_decode(fields[field_indices[i]], *strings[i])) ok = false;
            r.quality.visual_quality = dequantize(fields[12], ok);
            r.quality.structural_quality = dequantize(fields[13], ok);
            r.quality.functional_quality = dequantize(fields[14], ok);
            r.quality.performance_score = dequantize(fields[15], ok);
            r.quality.resource_efficiency = dequantize(fields[16], ok);
            if (!parse_u64(fields[17], r.elapsed_milliseconds) ||
                !parse_u64(fields[18], r.peak_memory_bytes)) ok = false;
            if (!ok || !valid(r) || candidate.size() >= kMaxRecords)
                return fail("Invalid archive record or capacity exceeded.");
            for (const auto& old : candidate)
                if (old.experiment_id == r.experiment_id) return fail("Duplicate experiment ID.");
            candidate.push_back(std::move(r));
        }
        records_.swap(candidate);
        if (error) error->clear();
        return true;
    }
};

} // namespace mtb::ai::creative
