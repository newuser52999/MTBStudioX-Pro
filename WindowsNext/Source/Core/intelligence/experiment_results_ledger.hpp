#pragma once
// Append-only, provenance-bearing experiment results ledger (WindowsNext C++17).
// Stores evaluated findings, not raw conversations and not model-training data.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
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

class AppendOnlyExperimentLedger final {
public:
    explicit AppendOnlyExperimentLedger(std::wstring path) : path_(std::move(path)) {}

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
