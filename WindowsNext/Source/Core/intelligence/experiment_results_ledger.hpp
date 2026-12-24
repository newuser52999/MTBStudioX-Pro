#pragma once
// Append-only, provenance-bearing experiment results ledger (WindowsNext C++17).
// Stores evaluated findings, not raw conversations and not model-training data.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <charconv>
#include <new>
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <utility>

namespace mtb::ai::v2::learning {

enum class Studio : std::uint8_t {
    Game, Asset3D, Animation, Movie, Simulation, Shared
};

enum class ExperimentOutcome : std::uint8_t {
    Passed, Failed, TimedOut, Crashed, Rejected, Inconclusive
};

struct ExperimentFinding final {
    std::uint32_t schema_version = 1;
    std::string record_id;
    std::string experiment_id;
    Studio studio = Studio::Shared;
    std::string task_class;
    std::string algorithm_id;
    std::string algorithm_version;
    std::string baseline_revision;
    std::string candidate_revision;
    std::string source_uri;
    std::string source_license_spdx;
    std::string repository_commit;
    ExperimentOutcome outcome = ExperimentOutcome::Inconclusive;
    std::uint32_t tests_passed = 0;
    std::uint32_t tests_failed = 0;
    std::uint32_t benchmark_samples = 0;
    double baseline_median_ns = 0.0;
    double candidate_median_ns = 0.0;
    bool correctness_parity_verified = false;
    bool stdout_truncated = false;
    bool stderr_truncated = false;
    std::string stdout_sha256;
    std::string stderr_sha256;
    std::string failure_reason;
    std::string evidence_based_lesson;
    std::string limitations;
};

// Logical retained payload, not a heap/RSS or allocator-overhead bound.
// Subtract each field before addition to avoid wraparound on any size_t width.
inline bool charge_finding_payload(const ExperimentFinding& f,
                                    std::size_t& remaining) noexcept {
    auto available = remaining;
    if (sizeof(ExperimentFinding) > available) return false;
    available -= sizeof(ExperimentFinding);
    const std::string* const fields[] = {
        &f.record_id, &f.experiment_id, &f.task_class, &f.algorithm_id,
        &f.algorithm_version, &f.baseline_revision, &f.candidate_revision,
        &f.source_uri, &f.source_license_spdx, &f.repository_commit,
        &f.stdout_sha256, &f.stderr_sha256, &f.failure_reason,
        &f.evidence_based_lesson, &f.limitations
    };
    for (const auto* field : fields) {
        if (field->size() > available) return false;
        available -= field->size();
    }
    remaining = available;
    return true;
}

struct LedgerResult final {
    bool success = false;
    DWORD win32_error = ERROR_SUCCESS;
    std::string detail;
};

inline const char* outcome_name(ExperimentOutcome value) noexcept {
    switch (value) {
    case ExperimentOutcome::Passed: return "passed";
    case ExperimentOutcome::Failed: return "failed";
    case ExperimentOutcome::TimedOut: return "timed_out";
    case ExperimentOutcome::Crashed: return "crashed";
    case ExperimentOutcome::Rejected: return "rejected";
    default: return "inconclusive";
    }
}

inline const char* studio_name(Studio value) noexcept {
    switch (value) {
    case Studio::Game: return "game";
    case Studio::Asset3D: return "asset_3d";
    case Studio::Animation: return "animation";
    case Studio::Movie: return "movie";
    case Studio::Simulation: return "simulation";
    default: return "shared";
    }
}

inline bool is_hex_digest(const std::string& value) noexcept {
    if (value.empty()) return true;
    if (value.size() != 64) return false;
    for (char c : value) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

// Accept only shortest-form UTF-8 encodings of Unicode scalar values.
// ASCII controls are allowed here; the JSON writer escapes them separately.
inline bool valid_ledger_utf8(const std::string& value) noexcept {
    std::size_t i = 0;
    while (i < value.size()) {
        const auto lead = static_cast<unsigned char>(value[i++]);
        if (lead <= 0x7f) continue;
        std::size_t remaining = 0;
        unsigned char lower = 0x80, upper = 0xbf;
        if (lead >= 0xc2 && lead <= 0xdf) remaining = 1;
        else if (lead >= 0xe0 && lead <= 0xef) {
            remaining = 2;
            if (lead == 0xe0) lower = 0xa0;
            if (lead == 0xed) upper = 0x9f;
        } else if (lead >= 0xf0 && lead <= 0xf4) {
            remaining = 3;
            if (lead == 0xf0) lower = 0x90;
            if (lead == 0xf4) upper = 0x8f;
        } else return false;
        if (remaining > value.size() - i) return false;
        const auto first = static_cast<unsigned char>(value[i++]);
        if (first < lower || first > upper) return false;
        for (std::size_t j = 1; j < remaining; ++j) {
            const auto next = static_cast<unsigned char>(value[i++]);
            if (next < 0x80 || next > 0xbf) return false;
        }
    }
    return true;
}

inline bool validate_finding(const ExperimentFinding& f,
                             std::string& reason) {
    const auto required = [](const std::string& value) { return !value.empty(); };
    if (f.schema_version != 1) reason = "unsupported schema_version";
    else if (static_cast<std::uint8_t>(f.studio) > static_cast<std::uint8_t>(Studio::Shared))
        reason = "unknown studio";
    else if (static_cast<std::uint8_t>(f.outcome) >
             static_cast<std::uint8_t>(ExperimentOutcome::Inconclusive))
        reason = "unknown outcome";
    else if (!required(f.record_id) || !required(f.experiment_id))
        reason = "record_id and experiment_id are required";
    else if (!required(f.task_class) || !required(f.algorithm_id) ||
             !required(f.algorithm_version))
        reason = "task_class, algorithm_id and algorithm_version are required";
    else if (!required(f.source_uri) || !required(f.source_license_spdx))
        reason = "source provenance and SPDX license are required";
    else if (!is_hex_digest(f.stdout_sha256) || !is_hex_digest(f.stderr_sha256))
        reason = "output digest must be empty or 64 hexadecimal characters";
    else if (!std::isfinite(f.baseline_median_ns) ||
             !std::isfinite(f.candidate_median_ns) ||
             f.baseline_median_ns < 0.0 || f.candidate_median_ns < 0.0)
        reason = "benchmark durations must be finite and non-negative";
    else if (f.benchmark_samples > 0 &&
             (f.baseline_revision.empty() || f.candidate_revision.empty()))
        reason = "benchmarked comparisons require baseline and candidate revisions";
    else if (f.outcome == ExperimentOutcome::Passed &&
             (f.tests_failed != 0 || f.tests_passed == 0 ||
              !f.correctness_parity_verified))
        reason = "passed outcome requires passing tests and verified correctness parity";
    else if (f.outcome == ExperimentOutcome::Failed &&
             f.failure_reason.empty() && f.evidence_based_lesson.empty())
        reason = "failed outcome requires a reason or evidence-based lesson";
    else {
        const std::string* const fields[] = {
            &f.record_id, &f.experiment_id, &f.task_class, &f.algorithm_id,
            &f.algorithm_version, &f.baseline_revision, &f.candidate_revision,
            &f.source_uri, &f.source_license_spdx, &f.repository_commit,
            &f.stdout_sha256, &f.stderr_sha256, &f.failure_reason,
            &f.evidence_based_lesson, &f.limitations
        };
        for (const auto* field : fields) {
            if (!valid_ledger_utf8(*field)) {
                reason = "invalid UTF-8 in experiment finding";
                return false;
            }
        }
        return true;
    }
    return false;
}

inline std::string json_escape(const std::string& value) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    for (char byte : value) {
        const auto c = static_cast<unsigned char>(byte);
        switch (c) {
        case '"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\b': out << "\\b"; break;
        case '\f': out << "\\f"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (c < 0x20) {
                out << "\\u" << std::hex << std::setw(4)
                    << std::setfill('0') << static_cast<unsigned>(c);
            } else out << static_cast<char>(c);
        }
    }
    return out.str();
}

inline std::string serialize_finding_jsonl(const ExperimentFinding& f) {
    std::ostringstream out;
    // JSON numbers and escape sequences must not depend on the UI locale.
    out.imbue(std::locale::classic());
    out << std::setprecision(17)
        << "{\"schema_version\":" << f.schema_version
        << ",\"record_id\":\"" << json_escape(f.record_id)
        << "\",\"experiment_id\":\"" << json_escape(f.experiment_id)
        << "\",\"studio\":\"" << studio_name(f.studio)
        << "\",\"task_class\":\"" << json_escape(f.task_class)
        << "\",\"algorithm_id\":\"" << json_escape(f.algorithm_id)
        << "\",\"algorithm_version\":\"" << json_escape(f.algorithm_version)
        << "\",\"baseline_revision\":\"" << json_escape(f.baseline_revision)
        << "\",\"candidate_revision\":\"" << json_escape(f.candidate_revision)
        << "\",\"source_uri\":\"" << json_escape(f.source_uri)
        << "\",\"source_license_spdx\":\"" << json_escape(f.source_license_spdx)
        << "\",\"repository_commit\":\"" << json_escape(f.repository_commit)
        << "\",\"outcome\":\"" << outcome_name(f.outcome)
        << "\",\"tests_passed\":" << f.tests_passed
        << ",\"tests_failed\":" << f.tests_failed
        << ",\"benchmark_samples\":" << f.benchmark_samples
        << ",\"baseline_median_ns\":" << f.baseline_median_ns
        << ",\"candidate_median_ns\":" << f.candidate_median_ns
        << ",\"correctness_parity_verified\":"
        << (f.correctness_parity_verified ? "true" : "false")
        << ",\"stdout_truncated\":" << (f.stdout_truncated ? "true" : "false")
        << ",\"stderr_truncated\":" << (f.stderr_truncated ? "true" : "false")
        << ",\"stdout_sha256\":\"" << json_escape(f.stdout_sha256)
        << "\",\"stderr_sha256\":\"" << json_escape(f.stderr_sha256)
        << "\",\"failure_reason\":\"" << json_escape(f.failure_reason)
        << "\",\"evidence_based_lesson\":\"" << json_escape(f.evidence_based_lesson)
        << "\",\"limitations\":\"" << json_escape(f.limitations) << "\"}";
    return out.str();
}

namespace ledger_json_detail {

enum class FieldKind { String, Number, Boolean, Null };
struct Field final {
    std::string text;
    FieldKind kind = FieldKind::String;
};
using Fields = std::unordered_map<std::string, Field>;

inline bool append_utf8(std::string& out, std::uint32_t cp) {
    if (cp >= 0xd800 && cp <= 0xdfff) return false;
    if (cp <= 0x7f) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else if (cp <= 0xffff && !(cp >= 0xd800 && cp <= 0xdfff)) {
        out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else if (cp <= 0x10ffff) {
        out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else return false;
    return true;
}

class FlatObjectParser final {
public:
    explicit FlatObjectParser(const std::string& input) : input_(input) {}

    bool parse(Fields& fields) {
        if (!valid_ledger_utf8(input_)) return false;
        skip_ws();
        if (!take('{')) return false;
        skip_ws();
        if (take('}')) { skip_ws(); return pos_ == input_.size(); }
        for (;;) {
            std::string key;
            Field value;
            if (!parse_string(key)) return false;
            skip_ws();
            if (!take(':')) return false;
            skip_ws();
            if (pos_ < input_.size() && input_[pos_] == '"') {
                if (!parse_string(value.text)) return false;
            } else {
                const std::size_t start = pos_;
                while (pos_ < input_.size() && input_[pos_] != ',' &&
                       input_[pos_] != '}' && input_[pos_] != ' ' &&
                       input_[pos_] != '\t' && input_[pos_] != '\r' &&
                       input_[pos_] != '\n') ++pos_;
                if (start == pos_) return false;
                value.text.assign(input_, start, pos_ - start);
                if (value.text == "true" || value.text == "false")
                    value.kind = FieldKind::Boolean;
                else if (value.text == "null") value.kind = FieldKind::Null;
                else if (is_number(value.text)) value.kind = FieldKind::Number;
                else return false;
            }
            if (!fields.emplace(std::move(key), std::move(value)).second) return false;
            skip_ws();
            if (take('}')) break;
            if (!take(',')) return false;
            skip_ws();
        }
        skip_ws();
        return pos_ == input_.size();
    }

private:
    // JSON number grammar, independent of the process locale.
    static bool is_number(const std::string& s) {
        std::size_t i = 0;
        const auto digit = [&] { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
        const auto take = [&](char c) {
            if (i < s.size() && s[i] == c) { ++i; return true; }
            return false;
        };
        take('-');
        if (!digit()) return false;
        if (!take('0')) { while (digit()) ++i; }
        if (take('.')) {
            if (!digit()) return false;
            while (digit()) ++i;
        }
        if (take('e') || take('E')) {
            if (!take('+')) take('-');
            if (!digit()) return false;
            while (digit()) ++i;
        }
        return i == s.size();
    }
    void skip_ws() {
        while (pos_ < input_.size() && (input_[pos_] == ' ' ||
            input_[pos_] == '\t' || input_[pos_] == '\r' ||
            input_[pos_] == '\n')) ++pos_;
    }
    bool take(char c) {
        if (pos_ < input_.size() && input_[pos_] == c) { ++pos_; return true; }
        return false;
    }
    bool hex4(std::uint32_t& value) {
        if (pos_ + 4 > input_.size()) return false;
        value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = input_[pos_++];
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<unsigned>(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool parse_string(std::string& out) {
        if (!take('"')) return false;
        while (pos_ < input_.size()) {
            const unsigned char c = static_cast<unsigned char>(input_[pos_++]);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') { out.push_back(static_cast<char>(c)); continue; }
            if (pos_ >= input_.size()) return false;
            const char escaped = input_[pos_++];
            switch (escaped) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                std::uint32_t cp = 0;
                if (!hex4(cp)) return false;
                if (cp >= 0xd800 && cp <= 0xdbff) {
                    if (pos_ + 2 > input_.size() || input_[pos_] != '\\' ||
                        input_[pos_ + 1] != 'u') return false;
                    pos_ += 2;
                    std::uint32_t low = 0;
                    if (!hex4(low) || low < 0xdc00 || low > 0xdfff) return false;
                    cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
                }
                if (!append_utf8(out, cp)) return false;
                break;
            }
            default: return false;
            }
        }
        return false;
    }

    const std::string& input_;
    std::size_t pos_ = 0;
};

inline bool get(const Fields& m, const char* key, std::string& value,
                FieldKind kind = FieldKind::String) {
    const auto it = m.find(key);
    if (it == m.end() || it->second.kind != kind) return false;
    value = it->second.text;
    return true;
}
inline bool get_u32(const Fields& m, const char* key, std::uint32_t& value) {
    std::string s;
    if (!get(m, key, s, FieldKind::Number)) return false;
    std::uint32_t parsed = 0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), parsed);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size()) return false;
    value = parsed;
    return true;
}
inline bool get_double(const Fields& m, const char* key, double& value) {
    std::string s;
    if (!get(m, key, s, FieldKind::Number)) return false;
    double parsed = 0.0;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), parsed,
                                   std::chars_format::general);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size() ||
        !std::isfinite(parsed)) return false;
    value = parsed;
    return true;
}
inline bool get_bool(const Fields& m, const char* key, bool& value) {
    std::string s;
    if (!get(m, key, s, FieldKind::Boolean)) return false;
    value = s == "true";
    return true;
}
inline bool parse_finding(const std::string& line, ExperimentFinding& f,
                          std::string& reason) {
    Fields m;
    FlatObjectParser parser(line);
    if (!parser.parse(m)) { reason = "invalid JSON object"; return false; }
    std::string studio, outcome;
    if (!get_u32(m, "schema_version", f.schema_version) ||
        !get(m, "record_id", f.record_id) ||
        !get(m, "experiment_id", f.experiment_id) ||
        !get(m, "studio", studio) ||
        !get(m, "task_class", f.task_class) ||
        !get(m, "algorithm_id", f.algorithm_id) ||
        !get(m, "algorithm_version", f.algorithm_version) ||
        !get(m, "baseline_revision", f.baseline_revision) ||
        !get(m, "candidate_revision", f.candidate_revision) ||
        !get(m, "source_uri", f.source_uri) ||
        !get(m, "source_license_spdx", f.source_license_spdx) ||
        !get(m, "repository_commit", f.repository_commit) ||
        !get(m, "outcome", outcome) ||
        !get_u32(m, "tests_passed", f.tests_passed) ||
        !get_u32(m, "tests_failed", f.tests_failed) ||
        !get_u32(m, "benchmark_samples", f.benchmark_samples) ||
        !get_double(m, "baseline_median_ns", f.baseline_median_ns) ||
        !get_double(m, "candidate_median_ns", f.candidate_median_ns) ||
        !get_bool(m, "correctness_parity_verified", f.correctness_parity_verified) ||
        !get_bool(m, "stdout_truncated", f.stdout_truncated) ||
        !get_bool(m, "stderr_truncated", f.stderr_truncated) ||
        !get(m, "stdout_sha256", f.stdout_sha256) ||
        !get(m, "stderr_sha256", f.stderr_sha256) ||
        !get(m, "failure_reason", f.failure_reason) ||
        !get(m, "evidence_based_lesson", f.evidence_based_lesson) ||
        !get(m, "limitations", f.limitations)) {
        reason = "missing or invalid required field"; return false;
    }
    if (studio == "game") f.studio = Studio::Game;
    else if (studio == "asset_3d") f.studio = Studio::Asset3D;
    else if (studio == "animation") f.studio = Studio::Animation;
    else if (studio == "movie") f.studio = Studio::Movie;
    else if (studio == "simulation") f.studio = Studio::Simulation;
    else if (studio == "shared") f.studio = Studio::Shared;
    else { reason = "unknown studio"; return false; }

    if (outcome == "passed") f.outcome = ExperimentOutcome::Passed;
    else if (outcome == "failed") f.outcome = ExperimentOutcome::Failed;
    else if (outcome == "timed_out") f.outcome = ExperimentOutcome::TimedOut;
    else if (outcome == "crashed") f.outcome = ExperimentOutcome::Crashed;
    else if (outcome == "rejected") f.outcome = ExperimentOutcome::Rejected;
    else if (outcome == "inconclusive") f.outcome = ExperimentOutcome::Inconclusive;
    else { reason = "unknown outcome"; return false; }
    return validate_finding(f, reason);
}

} // namespace ledger_json_detail

// Scan complete history under the writer's existing exclusive file lock.
// Reuse the reader's exact JSON grammar and decoded record IDs (including escapes).
inline LedgerResult validate_append_history(HANDLE file, std::uint64_t size,
                                            const std::string& incoming_id) {
    constexpr std::size_t max_record = 1024u * 1024u;
    LARGE_INTEGER beginning{};
    if (!SetFilePointerEx(file, beginning, nullptr, FILE_BEGIN))
        return {false, GetLastError(), "seek ledger history"};
    std::unordered_set<std::string> ids;
    ids.insert(incoming_id);
    std::string line;
    char buffer[64u * 1024u];
    while (size != 0) {
        const DWORD request = static_cast<DWORD>((std::min)(size,
            static_cast<std::uint64_t>(sizeof(buffer))));
        DWORD read = 0;
        if (!ReadFile(file, buffer, request, &read, nullptr))
            return {false, GetLastError(), "read ledger history"};
        if (read == 0 || read > request)
            return {false, ERROR_HANDLE_EOF, "short ledger history"};
        size -= read;
        for (DWORD i = 0; i < read; ++i) {
            if (buffer[i] != '\n') {
                // Allow one extra byte for the optional CR before LF.
                if (line.size() >= max_record + 1)
                    return {false, ERROR_INVALID_DATA, "oversized ledger history record"};
                line.push_back(buffer[i]);
                continue;
            }
            if (!line.empty() && line.back() == '\r') line.pop_back();
            ExperimentFinding existing;
            std::string reason;
            if (line.empty() || line.size() > max_record ||
                !ledger_json_detail::parse_finding(line, existing, reason))
                return {false, ERROR_INVALID_DATA, "invalid complete ledger history record"};
            if (!ids.insert(std::move(existing.record_id)).second)
                return {false, ERROR_DUP_NAME, "duplicate record_id in experiment ledger"};
            line.clear();
        }
    }
    if (!line.empty())
        return {false, ERROR_INVALID_DATA, "interrupted ledger tail; recover explicitly before append"};
    return {true, ERROR_SUCCESS, "ledger history validated"};
}

class AppendOnlyExperimentLedger final {
public:
    explicit AppendOnlyExperimentLedger(std::wstring path) : path_(std::move(path)) {}

    // Explicit operator recovery only. The supplied fragment must match exactly;
    // LF is the commit boundary even if an unterminated fragment parses as JSON.
    // Backup is a new, caller-selected local file; never overwrite evidence.
    LedgerResult recover_torn_tail(const std::string& expected_tail,
                                   const std::wstring& backup_path) const {
        if (expected_tail.empty() || expected_tail.size() > 1024u * 1024u ||
            expected_tail.find('\n') != std::string::npos || backup_path.empty())
            return {false, ERROR_INVALID_DATA, "invalid recovery request"};
        struct ScopedFile {
            HANDLE handle = INVALID_HANDLE_VALUE;
            OVERLAPPED lock{};
            bool locked = false;
            ~ScopedFile() {
                if (handle == INVALID_HANDLE_VALUE) return;
                if (locked) UnlockFileEx(handle, 0, MAXDWORD, MAXDWORD, &lock);
                CloseHandle(handle);
            }
        } source, backup;
        source.handle = CreateFileW(path_.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (source.handle == INVALID_HANDLE_VALUE)
            return {false, GetLastError(), "open ledger for recovery"};
        if (!LockFileEx(source.handle, LOCKFILE_EXCLUSIVE_LOCK, 0, MAXDWORD, MAXDWORD, &source.lock))
            return {false, GetLastError(), "lock ledger for recovery"};
        source.locked = true;
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(source.handle, &size))
            return {false, GetLastError(), "read ledger recovery size"};
        constexpr std::uint64_t max_file = 256ull * 1024ull * 1024ull;
        if (size.QuadPart < 0 || static_cast<std::uint64_t>(size.QuadPart) > max_file)
            return {false, ERROR_FILE_TOO_LARGE, "ledger recovery size outside budget"};
        const auto bytes = static_cast<std::uint64_t>(size.QuadPart);
        if (expected_tail.size() > bytes)
            return {false, ERROR_INVALID_DATA, "recovery fragment exceeds ledger"};
        const auto prefix = bytes - expected_tail.size();
        try {
            const auto history = validate_append_history(source.handle, prefix, "");
            if (!history.success) return history;
            char buffer[64u * 1024u];
            std::size_t checked = 0;
            while (checked < expected_tail.size()) {
                const auto request = static_cast<DWORD>((std::min)(sizeof(buffer), expected_tail.size() - checked));
                DWORD got = 0;
                if (!ReadFile(source.handle, buffer, request, &got, nullptr))
                    return {false, GetLastError(), "read recovery fragment"};
                if (got == 0 || got > request || expected_tail.compare(checked, got, buffer, got) != 0)
                    return {false, ERROR_INVALID_DATA, "recovery fragment mismatch"};
                checked += got;
            }
            LARGE_INTEGER beginning{};
            if (!SetFilePointerEx(source.handle, beginning, nullptr, FILE_BEGIN))
                return {false, GetLastError(), "seek recovery backup source"};
            backup.handle = CreateFileW(backup_path.c_str(), GENERIC_WRITE, 0,
                nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (backup.handle == INVALID_HANDLE_VALUE)
                return {false, GetLastError(), "create new recovery backup"};
            // Copy the entire original ledger, not just the rejected fragment.
            // On any backup failure, leave the original untouched; a partial
            // backup may remain for inspection and must not be reused blindly.
            std::uint64_t remaining = bytes;
            while (remaining != 0) {
                const auto request = static_cast<DWORD>((std::min)(remaining, static_cast<std::uint64_t>(sizeof(buffer))));
                DWORD got = 0;
                if (!ReadFile(source.handle, buffer, request, &got, nullptr))
                    return {false, GetLastError(), "read recovery backup source"};
                if (got == 0 || got > request)
                    return {false, ERROR_HANDLE_EOF, "short recovery backup source"};
                DWORD offset = 0;
                while (offset < got) {
                    DWORD written = 0;
                    if (!WriteFile(backup.handle, buffer + offset, got - offset, &written, nullptr))
                        return {false, GetLastError(), "write recovery backup"};
                    if (written == 0 || written > got - offset)
                        return {false, ERROR_WRITE_FAULT, "short recovery backup write"};
                    offset += written;
                }
                remaining -= got;
            }
            if (!FlushFileBuffers(backup.handle))
                return {false, GetLastError(), "flush recovery backup"};
            LARGE_INTEGER boundary{};
            boundary.QuadPart = static_cast<std::int64_t>(prefix);
            if (!SetFilePointerEx(source.handle, boundary, nullptr, FILE_BEGIN))
                return {false, GetLastError(), "seek recovery commit boundary"};
            if (!SetEndOfFile(source.handle) || !FlushFileBuffers(source.handle))
                return {false, GetLastError(), "recovery truncate or flush failed; backup retained"};
            return {true, ERROR_SUCCESS, "torn tail recovered; original backup retained"};
        } catch (const std::bad_alloc&) {
            return {false, ERROR_NOT_ENOUGH_MEMORY, "recovery allocation failed"};
        }
    }

    LedgerResult append(const ExperimentFinding& finding) const {
        std::string reason;
        if (!validate_finding(finding, reason))
            return {false, ERROR_INVALID_DATA, reason};
        const std::string line = serialize_finding_jsonl(finding) + "\r\n";
        if (line.size() > 1024u * 1024u)
            return {false, ERROR_FILE_TOO_LARGE, "ledger record exceeds 1 MiB"};

        HANDLE file = CreateFileW(path_.c_str(), FILE_APPEND_DATA | GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return {false, GetLastError(), "open append-only experiment ledger"};

        OVERLAPPED lock{};
        if (!LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK, 0, MAXDWORD, MAXDWORD, &lock)) {
            const DWORD error = GetLastError();
            CloseHandle(file);
            return {false, error, "lock experiment ledger"};
        }

        LARGE_INTEGER original_size{};
        if (!GetFileSizeEx(file, &original_size)) {
            const DWORD error = GetLastError();
            UnlockFileEx(file, 0, MAXDWORD, MAXDWORD, &lock);
            CloseHandle(file);
            return {false, error, "read ledger size before append"};
        }

        // A handle with GENERIC_WRITE is not append-only even if FILE_APPEND_DATA
        // is also requested. Position explicitly under the exclusive lock.
        // Refuse an interrupted pre-existing tail; appending after it would
        // turn the reader's recoverable final fragment into a corrupt record.
        const auto abort_before_write = [&](DWORD error, const char* detail) {
            UnlockFileEx(file, 0, MAXDWORD, MAXDWORD, &lock);
            CloseHandle(file);
            return LedgerResult{false, error, detail};
        };
        if (original_size.QuadPart < 0)
            return abort_before_write(ERROR_INVALID_DATA, "negative ledger size");
        if (original_size.QuadPart > 0) {
            LARGE_INTEGER last_byte{};
            last_byte.QuadPart = original_size.QuadPart - 1;
            if (!SetFilePointerEx(file, last_byte, nullptr, FILE_BEGIN))
                return abort_before_write(GetLastError(), "seek existing ledger tail");
            char tail = '\0';
            DWORD read = 0;
            if (!ReadFile(file, &tail, 1, &read, nullptr))
                return abort_before_write(GetLastError(), "read existing ledger tail");
            if (read != 1 || tail != '\n')
                return abort_before_write(ERROR_INVALID_DATA,
                    "interrupted ledger tail; recover explicitly before append");
        }
        // Keep writes within the default reader's 256 MiB file budget.
        constexpr std::uint64_t max_file = 256ull * 1024ull * 1024ull;
        const auto existing_bytes = static_cast<std::uint64_t>(original_size.QuadPart);
        if (existing_bytes > max_file || line.size() > max_file - existing_bytes)
            return abort_before_write(ERROR_FILE_TOO_LARGE, "ledger exceeds 256 MiB");
        try {
            const auto history = validate_append_history(file, existing_bytes, finding.record_id);
            if (!history.success)
                return abort_before_write(history.win32_error, history.detail.c_str());
        } catch (const std::bad_alloc&) {
            return abort_before_write(ERROR_NOT_ENOUGH_MEMORY, "validate ledger history allocation");
        }
        if (!SetFilePointerEx(file, original_size, nullptr, FILE_BEGIN))
            return abort_before_write(GetLastError(), "seek ledger append position");

        DWORD written = 0;
        std::size_t offset = 0;
        DWORD error = ERROR_SUCCESS;
        while (offset < line.size()) {
            const DWORD chunk = static_cast<DWORD>((std::min)(
                line.size() - offset, static_cast<std::size_t>(MAXDWORD)));
            if (!WriteFile(file, line.data() + offset, chunk, &written, nullptr) ||
                written == 0) {
                error = GetLastError();
                if (error == ERROR_SUCCESS) error = ERROR_WRITE_FAULT;
                break;
            }
            offset += written;
        }
        if (error == ERROR_SUCCESS && !FlushFileBuffers(file))
            error = GetLastError();

        // If a write/flush fails, roll back the partial tail so the JSONL file
        // never silently retains a malformed final record.
        if (error != ERROR_SUCCESS) {
            LARGE_INTEGER rollback{};
            rollback.QuadPart = original_size.QuadPart;
            if (!SetFilePointerEx(file, rollback, nullptr, FILE_BEGIN) ||
                !SetEndOfFile(file) || !FlushFileBuffers(file))
                error = GetLastError() == ERROR_SUCCESS ? ERROR_WRITE_FAULT : GetLastError();
        }

        UnlockFileEx(file, 0, MAXDWORD, MAXDWORD, &lock);
        CloseHandle(file);
        if (error != ERROR_SUCCESS)
            return {false, error, "append or flush experiment ledger record"};
        return {true, ERROR_SUCCESS, "durable JSONL record appended"};
    }

private:
    std::wstring path_;
};

} // namespace mtb::ai::v2::learning
#endif // _WIN32
