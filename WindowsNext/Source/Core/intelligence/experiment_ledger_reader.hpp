#pragma once
// Bounded restart loader for the versioned flat JSONL experiment ledger.
// A final non-newline-terminated tail is ignored as an interrupted append;
// malformed complete lines and duplicate record IDs are reported, not hidden.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "experiment_results_ledger.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace mtb::ai::v2::learning {

struct LedgerLoadResult final {
    bool success = false;
    DWORD win32_error = ERROR_SUCCESS;
    std::string detail;
    std::vector<ExperimentFinding> records;
    std::uint64_t bytes_read = 0;
    std::size_t ignored_incomplete_tail_bytes = 0;
};

namespace ledger_json_detail {

inline bool append_utf8(std::string& out, std::uint32_t cp) {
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

    bool parse(std::unordered_map<std::string, std::string>& fields) {
        skip_ws();
        if (!take('{')) return false;
        skip_ws();
        if (take('}')) { skip_ws(); return pos_ == input_.size(); }
        for (;;) {
            std::string key, value;
            if (!parse_string(key)) return false;
            skip_ws();
            if (!take(':')) return false;
            skip_ws();
            if (pos_ < input_.size() && input_[pos_] == '"') {
                if (!parse_string(value)) return false;
            } else {
                const std::size_t start = pos_;
                while (pos_ < input_.size() && input_[pos_] != ',' &&
                       input_[pos_] != '}' && input_[pos_] != ' ' &&
                       input_[pos_] != '\t' && input_[pos_] != '\r' &&
                       input_[pos_] != '\n') ++pos_;
                if (start == pos_) return false;
                value.assign(input_, start, pos_ - start);
                if (value != "true" && value != "false" &&
                    value != "null" && !is_number(value)) return false;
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
    static bool is_number(const std::string& s) {
        if (s.empty()) return false;
        char* end = nullptr;
        std::strtod(s.c_str(), &end);
        return end == s.c_str() + s.size();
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

inline bool get(const std::unordered_map<std::string, std::string>& m,
                const char* key, std::string& value) {
    const auto it = m.find(key);
    if (it == m.end()) return false;
    value = it->second;
    return true;
}
inline bool get_u32(const std::unordered_map<std::string, std::string>& m,
                    const char* key, std::uint32_t& value) {
    std::string s;
    if (!get(m, key, s) || s.empty() || s[0] == '-') return false;
    char* end = nullptr;
    const unsigned long v = std::strtoul(s.c_str(), &end, 10);
    if (end != s.c_str() + s.size() || v > (std::numeric_limits<std::uint32_t>::max)()) return false;
    value = static_cast<std::uint32_t>(v);
    return true;
}
inline bool get_double(const std::unordered_map<std::string, std::string>& m,
                       const char* key, double& value) {
    std::string s;
    if (!get(m, key, s)) return false;
    char* end = nullptr;
    value = std::strtod(s.c_str(), &end);
    return end == s.c_str() + s.size() && std::isfinite(value);
}
inline bool get_bool(const std::unordered_map<std::string, std::string>& m,
                     const char* key, bool& value) {
    std::string s;
    if (!get(m, key, s) || (s != "true" && s != "false")) return false;
    value = s == "true";
    return true;
}
inline bool parse_finding(const std::string& line, ExperimentFinding& f,
                          std::string& reason) {
    std::unordered_map<std::string, std::string> m;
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

class ExperimentLedgerReader final {
public:
    explicit ExperimentLedgerReader(std::wstring path,
        std::uint64_t maximum_file_bytes = 256ull * 1024ull * 1024ull,
        std::size_t maximum_record_bytes = 1024u * 1024u)
        : path_(std::move(path)), maximum_file_bytes_(maximum_file_bytes),
          maximum_record_bytes_(maximum_record_bytes) {}

    LedgerLoadResult load() const {
        LedgerLoadResult result;
        HANDLE file = CreateFileW(path_.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            result.win32_error = GetLastError();
            result.detail = "open experiment ledger";
            return result;
        }
        OVERLAPPED ledger_lock{};
        if (!LockFileEx(file, 0, 0, MAXDWORD, MAXDWORD, &ledger_lock)) {
            result.win32_error = GetLastError();
            result.detail = "lock experiment ledger for consistent read";
            CloseHandle(file);
            return result;
        }
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 ||
            static_cast<std::uint64_t>(size.QuadPart) > maximum_file_bytes_) {
            result.win32_error = GetLastError();
            if (result.win32_error == ERROR_SUCCESS) result.win32_error = ERROR_FILE_TOO_LARGE;
            result.detail = "ledger exceeds configured size limit or size query failed";
            UnlockFileEx(file, 0, MAXDWORD, MAXDWORD, &ledger_lock);
            CloseHandle(file);
            return result;
        }
        std::string bytes(static_cast<std::size_t>(size.QuadPart), '\0');
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const DWORD request = static_cast<DWORD>((std::min)(
                bytes.size() - offset, static_cast<std::size_t>(1024u * 1024u)));
            DWORD read = 0;
            if (!ReadFile(file, &bytes[offset], request, &read, nullptr) || read == 0) {
                result.win32_error = GetLastError();
                if (result.win32_error == ERROR_SUCCESS) result.win32_error = ERROR_HANDLE_EOF;
                result.detail = "read experiment ledger";
                UnlockFileEx(file, 0, MAXDWORD, MAXDWORD, &ledger_lock);
                CloseHandle(file);
                return result;
            }
            offset += read;
        }
        UnlockFileEx(file, 0, MAXDWORD, MAXDWORD, &ledger_lock);
        CloseHandle(file);
        result.bytes_read = offset;

        const std::size_t last_newline = bytes.find_last_of('\n');
        const std::size_t complete_bytes = last_newline == std::string::npos
            ? 0 : last_newline + 1;
        result.ignored_incomplete_tail_bytes = bytes.size() - complete_bytes;
        std::unordered_set<std::string> record_ids;
        std::size_t start = 0;
        while (start < complete_bytes) {
            const std::size_t end = bytes.find('\n', start);
            if (end == std::string::npos || end >= complete_bytes) break;
            std::size_t line_end = end;
            if (line_end > start && bytes[line_end - 1] == '\r') --line_end;
            const std::size_t length = line_end - start;
            if (length == 0 || length > maximum_record_bytes_) {
                result.win32_error = ERROR_INVALID_DATA;
                result.detail = "empty or oversized complete JSONL record";
                result.records.clear();
                return result;
            }
            ExperimentFinding finding;
            std::string reason;
            if (!ledger_json_detail::parse_finding(
                    bytes.substr(start, length), finding, reason)) {
                result.win32_error = ERROR_INVALID_DATA;
                result.detail = "invalid complete ledger record: " + reason;
                result.records.clear();
                return result;
            }
            if (!record_ids.insert(finding.record_id).second) {
                result.win32_error = ERROR_DUP_NAME;
                result.detail = "duplicate record_id in experiment ledger";
                result.records.clear();
                return result;
            }
            result.records.push_back(std::move(finding));
            start = end + 1;
        }
        result.success = true;
        result.win32_error = ERROR_SUCCESS;
        result.detail = "ledger loaded; incomplete final append tail ignored";
        return result;
    }

private:
    std::wstring path_;
    std::uint64_t maximum_file_bytes_;
    std::size_t maximum_record_bytes_;
};

} // namespace mtb::ai::v2::learning
#endif // _WIN32
