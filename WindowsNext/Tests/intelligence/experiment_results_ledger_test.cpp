#include "../../Source/Core/intelligence/experiment_results_ledger.hpp"

#if defined(_WIN32)
#include <iostream>
#include <string>
#include <vector>

using namespace mtb::ai::v2::learning;

int main() {
    ExperimentFinding finding;
    finding.record_id = "record-001";
    finding.experiment_id = "exp-001";
    finding.studio = Studio::Game;
    finding.task_class = "pathfinding";
    finding.algorithm_id = "astar";
    finding.algorithm_version = "candidate-2";
    finding.baseline_revision = "baseline-sha";
    finding.candidate_revision = "candidate-sha";
    finding.source_uri = "https://example.invalid/algorithm";
    finding.source_license_spdx = "MIT";
    finding.repository_commit = "abc123";
    finding.outcome = ExperimentOutcome::Passed;
    finding.tests_passed = 12;
    finding.tests_failed = 0;
    finding.benchmark_samples = 20;
    finding.baseline_median_ns = 1500.0;
    finding.candidate_median_ns = 1200.0;
    finding.correctness_parity_verified = true;
    finding.stdout_sha256 =
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    finding.failure_reason = "line one\nline two with \"quotes\"";
    finding.evidence_based_lesson = "Candidate was faster in this measured workload.";

    std::string reason;
    if (!validate_finding(finding, reason)) return 1;
    const std::string json = serialize_finding_jsonl(finding);
    if (json.find("\\n") == std::string::npos ||
        json.find("\\\"quotes\\\"") == std::string::npos) return 2;
    if (json.find("\"studio\":\"game\"") == std::string::npos ||
        json.find("\"outcome\":\"passed\"") == std::string::npos) return 3;

    ExperimentFinding invalid = finding;
    invalid.correctness_parity_verified = false;
    if (validate_finding(invalid, reason)) return 4;
    invalid = finding;
    invalid.stdout_sha256 = "not-a-digest";
    if (validate_finding(invalid, reason)) return 5;
    invalid = finding;
    invalid.candidate_median_ns = -1.0;
    if (validate_finding(invalid, reason)) return 6;

    wchar_t temp_dir[MAX_PATH]{};
    wchar_t temp_file[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, temp_dir) == 0) return 7;
    if (GetTempFileNameW(temp_dir, L"mtb", 0, temp_file) == 0) return 8;
    DeleteFileW(temp_file);
    AppendOnlyExperimentLedger ledger(temp_file);
    const auto appended = ledger.append(finding);
    if (!appended.success) { DeleteFileW(temp_file); return 9; }

    ExperimentFinding second = finding;
    second.record_id = "record-002";
    if (!ledger.append(second).success) { DeleteFileW(temp_file); return 14; }

    // Simulate a process interrupted before writing the final newline.
    const std::string torn = "{\"record_id\":";
    HANDLE tail_file = CreateFileW(temp_file, FILE_APPEND_DATA, 0,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (tail_file == INVALID_HANDLE_VALUE) { DeleteFileW(temp_file); return 15; }
    DWORD tail_written = 0;
    const bool tail_ok = WriteFile(tail_file, torn.data(),
        static_cast<DWORD>(torn.size()), &tail_written, nullptr) != FALSE;
    CloseHandle(tail_file);
    if (!tail_ok || tail_written != torn.size()) { DeleteFileW(temp_file); return 16; }
    ExperimentFinding third = finding;
    third.record_id = "record-003";
    const auto refused = ledger.append(third);
    if (refused.success || refused.win32_error != ERROR_INVALID_DATA) {
        DeleteFileW(temp_file); return 17;
    }

    HANDLE file = CreateFileW(temp_file, GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { DeleteFileW(temp_file); return 10; }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 ||
        size.QuadPart > 1024 * 1024) {
        CloseHandle(file); DeleteFileW(temp_file); return 11;
    }
    std::vector<char> bytes(static_cast<std::size_t>(size.QuadPart));
    DWORD read = 0;
    const bool read_ok = ReadFile(file, bytes.data(),
        static_cast<DWORD>(bytes.size()), &read, nullptr) != FALSE;
    CloseHandle(file);
    DeleteFileW(temp_file);
    if (!read_ok || read != bytes.size()) return 12;
    const std::string persisted(bytes.begin(), bytes.end());
    const std::string expected = serialize_finding_jsonl(finding) + "\r\n" +
        serialize_finding_jsonl(second) + "\r\n" + torn;
    if (persisted != expected) return 13;

    std::cout << "Experiment results ledger tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
