#include "../../Source/Core/intelligence/experiment_results_ledger.hpp"

#if defined(_WIN32)
#include <iostream>
#include <locale>
#include <string>
#include <vector>

using namespace mtb::ai::v2::learning;

namespace {
class CommaNumericPunctuation final : public std::numpunct<char> {
protected:
    char do_decimal_point() const override { return ','; }
    char do_thousands_sep() const override { return '_'; }
    std::string do_grouping() const override { return "\3"; }
};
} // namespace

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
    finding.tests_passed = 1234;
    finding.tests_failed = 0;
    finding.benchmark_samples = 20;
    finding.baseline_median_ns = 1500.25;
    finding.candidate_median_ns = 1200.0;
    finding.correctness_parity_verified = true;
    finding.stdout_sha256 =
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    finding.failure_reason = "line one\nline two with \"quotes\"";
    finding.evidence_based_lesson = "Candidate was faster in this measured workload.";
    finding.limitations = "control byte: \x1f";

    std::string reason;
    if (!validate_finding(finding, reason)) return 1;
    const std::string json = serialize_finding_jsonl(finding);
    if (json.find("\\n") == std::string::npos ||
        json.find("\\\"quotes\\\"") == std::string::npos) return 2;
    if (json.find("\"studio\":\"game\"") == std::string::npos ||
        json.find("\"outcome\":\"passed\"") == std::string::npos) return 3;

    const std::locale comma_locale(std::locale::classic(), new CommaNumericPunctuation);
    const auto previous_locale = std::locale::global(comma_locale);
    const std::string localized_json = serialize_finding_jsonl(finding);
    std::locale::global(previous_locale);
    if (localized_json != json || json.find("1500.25") == std::string::npos ||
        json.find("\"tests_passed\":1234") == std::string::npos ||
        json.find("\\u001f") == std::string::npos) return 18;

    ExperimentFinding invalid = finding;
    invalid.correctness_parity_verified = false;
    if (validate_finding(invalid, reason)) return 4;
    invalid = finding;
    invalid.stdout_sha256 = "not-a-digest";
    if (validate_finding(invalid, reason)) return 5;
    invalid = finding;
    invalid.candidate_median_ns = -1.0;
    if (validate_finding(invalid, reason)) return 6;
    invalid = finding;
    invalid.studio = static_cast<Studio>(255);
    if (validate_finding(invalid, reason) || reason != "unknown studio") return 19;
    invalid = finding;
    invalid.outcome = static_cast<ExperimentOutcome>(255);
    if (validate_finding(invalid, reason) || reason != "unknown outcome") return 20;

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
    const auto append_locale = std::locale::global(comma_locale);
    const auto second_append = ledger.append(second);
    std::locale::global(append_locale);
    if (!second_append.success) { DeleteFileW(temp_file); return 14; }

    const auto duplicate = ledger.append(finding);
    if (duplicate.success || duplicate.win32_error != ERROR_DUP_NAME) {
        DeleteFileW(temp_file); return 25;
    }
    invalid = finding;
    invalid.record_id = "invalid-studio";
    invalid.studio = static_cast<Studio>(255);
    const auto bad_studio = ledger.append(invalid);
    if (bad_studio.success || bad_studio.win32_error != ERROR_INVALID_DATA) {
        DeleteFileW(temp_file); return 21;
    }
    invalid = finding;
    invalid.record_id = "invalid-outcome";
    invalid.outcome = static_cast<ExperimentOutcome>(255);
    const auto bad_outcome = ledger.append(invalid);
    if (bad_outcome.success || bad_outcome.win32_error != ERROR_INVALID_DATA) {
        DeleteFileW(temp_file); return 22;
    }

    // Reject malformed input before opening or modifying the ledger.
    const std::vector<std::string> malformed_utf8 = {
        "\x80", "\xc0\x80", "\xc1\xbf", "\xc2", "\xc2" "A",
        "\xe0\x9f\xbf", "\xed\xa0\x80", "\xe1\x80", "\xe1\x80" "A",
        "\xf0\x8f\xbf\xbf", "\xf4\x90\x80\x80", "\xf5\x80\x80\x80",
        "\xf1\x80\x80", "\xff"
    };
    for (const auto& bytes : malformed_utf8) {
        invalid = finding;
        invalid.record_id = "invalid-utf8";
        invalid.evidence_based_lesson = bytes;
        const auto bad = ledger.append(invalid);
        if (bad.success || bad.win32_error != ERROR_INVALID_DATA) {
            DeleteFileW(temp_file); return 23;
        }
    }
    const std::string boundary_utf8 =
        "\x7f\xc2\x80\xdf\xbf\xe0\xa0\x80\xed\x9f\xbf"
        "\xee\x80\x80\xef\xbf\xbf\xf0\x90\x80\x80\xf4\x8f\xbf\xbf";
    ExperimentFinding unicode = finding;
    unicode.record_id = "record-unicode";
    unicode.evidence_based_lesson = boundary_utf8;
    if (!ledger.append(unicode).success) { DeleteFileW(temp_file); return 24; }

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
        serialize_finding_jsonl(second) + "\r\n" +
        serialize_finding_jsonl(unicode) + "\r\n" + torn;
    if (persisted != expected) return 13;

    // External JSONL writers may spell an identical ID using Unicode escapes.
    std::string escaped = json;
    const auto id_pos = escaped.find("record-001");
    if (id_pos == std::string::npos) return 26;
    escaped.replace(id_pos, 1, "\\u0072");
    const std::vector<std::pair<std::string, DWORD>> histories = {
        {escaped + "\n", ERROR_DUP_NAME},
        {json + "\n" + escaped + "\n", ERROR_DUP_NAME},
        {"{}\n", ERROR_INVALID_DATA},
        {std::string(1024u * 1024u + 2u, ' ') + "\n", ERROR_INVALID_DATA}
    };
    for (std::size_t i = 0; i < histories.size(); ++i) {
        const auto& history = histories[i].first;
        HANDLE fixture = CreateFileW(temp_file, GENERIC_WRITE, 0,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (fixture == INVALID_HANDLE_VALUE) return 27;
        DWORD count = 0;
        const bool seeded = WriteFile(fixture, history.data(),
            static_cast<DWORD>(history.size()), &count, nullptr) != FALSE;
        CloseHandle(fixture);
        if (!seeded || count != history.size()) { DeleteFileW(temp_file); return 28; }
        const auto rejected = ledger.append(i == 0 ? finding : third);
        if (rejected.success || rejected.win32_error != histories[i].second) {
            DeleteFileW(temp_file); return 29;
        }
        fixture = CreateFileW(temp_file, GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (fixture == INVALID_HANDLE_VALUE) { DeleteFileW(temp_file); return 30; }
        LARGE_INTEGER actual_size{};
        std::string actual(history.size(), '\0');
        const bool unchanged = GetFileSizeEx(fixture, &actual_size) &&
            actual_size.QuadPart == static_cast<std::int64_t>(history.size()) &&
            ReadFile(fixture, actual.data(), static_cast<DWORD>(actual.size()), &count, nullptr) &&
            count == actual.size() && actual == history;
        CloseHandle(fixture);
        DeleteFileW(temp_file);
        if (!unchanged) return 31;
    }

    // Explicit recovery requires exact operator-confirmed bytes, validates the
    // committed prefix, and preserves the entire original in a new backup.
    const std::wstring backup_path = std::wstring(temp_file) + L".recovery";
    const auto seed = [&](const std::wstring& path, const std::string& data) {
        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD count = 0;
        const bool ok = WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &count, nullptr) &&
            count == data.size();
        CloseHandle(h);
        return ok;
    };
    const auto matches = [&](const std::wstring& path, const std::string& data) {
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER length{};
        std::string actual(data.size(), '\0');
        DWORD count = 0;
        const bool ok = GetFileSizeEx(h, &length) &&
            length.QuadPart == static_cast<std::int64_t>(data.size()) &&
            (actual.empty() || (ReadFile(h, actual.data(), static_cast<DWORD>(actual.size()), &count, nullptr) &&
            count == actual.size())) && actual == data;
        CloseHandle(h);
        return ok;
    };
    const std::wstring ledger_path(temp_file);
    DeleteFileW(backup_path.c_str());
    const auto prefix = json + "\n";
    const std::string original = prefix + torn;
    if (!seed(ledger_path, original)) return 32;
    if (ledger.recover_torn_tail(torn + "x", backup_path).success ||
        ledger.recover_torn_tail("\n", backup_path).success ||
        ledger.recover_torn_tail(torn, ledger_path).success ||
        !matches(ledger_path, original)) return 33;
    if (!seed(backup_path, "prior evidence") ||
        ledger.recover_torn_tail(torn, backup_path).success ||
        !matches(backup_path, "prior evidence") || !matches(ledger_path, original)) return 34;
    DeleteFileW(backup_path.c_str());
    if (!ledger.recover_torn_tail(torn, backup_path).success ||
        !matches(backup_path, original) || !matches(ledger_path, prefix)) return 35;
    if (!ledger.append(third).success || !matches(ledger_path,
        prefix + serialize_finding_jsonl(third) + "\r\n")) return 36;
    DeleteFileW(backup_path.c_str());
    const std::string bad_prefix = "{}\n" + torn;
    if (!seed(ledger_path, bad_prefix) || ledger.recover_torn_tail(torn, backup_path).success ||
        !matches(ledger_path, bad_prefix)) return 37;
    // A valid JSON object without LF is still uncommitted in this ledger.
    if (!seed(ledger_path, json) || !ledger.recover_torn_tail(json, backup_path).success ||
        !matches(backup_path, json) || !matches(ledger_path, "")) return 38;
    DeleteFileW(backup_path.c_str());
    DeleteFileW(temp_file);

    std::cout << "Experiment results ledger tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
