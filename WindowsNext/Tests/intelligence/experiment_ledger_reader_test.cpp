#include "../../Source/Core/intelligence/experiment_ledger_reader.hpp"

#if defined(_WIN32)
#include <iostream>
#include <string>
#include <vector>

using namespace mtb::ai::v2::learning;

static ExperimentFinding sample(const std::string& id) {
    ExperimentFinding f;
    f.record_id = id;
    f.experiment_id = "exp-" + id;
    f.studio = Studio::Animation;
    f.task_class = "character_motion";
    f.algorithm_id = "motion_blend";
    f.algorithm_version = "v3";
    f.baseline_revision = "base";
    f.candidate_revision = "candidate";
    f.source_uri = "https://example.invalid/ref";
    f.source_license_spdx = "MIT";
    f.repository_commit = "deadbeef";
    f.outcome = ExperimentOutcome::Passed;
    f.tests_passed = 4;
    f.benchmark_samples = 6;
    f.baseline_median_ns = 100.0;
    f.candidate_median_ns = 90.0;
    f.correctness_parity_verified = true;
    f.failure_reason = "escaped \"quote\" and newline\nretained";
    return f;
}

static bool write_text(const std::wstring& path, const std::string& bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()),
                              &written, nullptr) && written == bytes.size();
    CloseHandle(file);
    return ok;
}

int main() {
    wchar_t temp_dir[MAX_PATH]{};
    wchar_t temp_file[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, temp_dir) == 0 ||
        GetTempFileNameW(temp_dir, L"mtb", 0, temp_file) == 0) return 1;
    DeleteFileW(temp_file);
    const std::wstring path(temp_file);
    AppendOnlyExperimentLedger writer(path);

    const auto first = sample("record-1");
    const auto second = sample("record-2");
    if (!writer.append(first).success || !writer.append(second).success) {
        DeleteFileW(temp_file); return 2;
    }

    ExperimentLedgerReader reader(path);
    auto loaded = reader.load();
    if (!loaded.success || loaded.records.size() != 2 ||
        loaded.records[0].record_id != "record-1" ||
        loaded.records[1].record_id != "record-2") {
        DeleteFileW(temp_file); return 3;
    }
    if (loaded.records[0].failure_reason != first.failure_reason ||
        loaded.records[0].studio != Studio::Animation ||
        loaded.records[0].outcome != ExperimentOutcome::Passed) {
        DeleteFileW(temp_file); return 4;
    }

    // Each malformed complete record must fail without exposing earlier records.
    const std::string good = serialize_finding_jsonl(first);
    const auto changed = [&](const std::string& from, const std::string& to) {
        auto line = good;
        const auto pos = line.find(from);
        if (pos == std::string::npos) return std::string{};
        line.replace(pos, from.size(), to);
        return line;
    };
    const std::vector<std::string> invalid = {
        changed(R"("schema_version":1)", R"("schema_version":"1")"),
        changed(R"("schema_version":1)", R"("schema_version":01)"),
        changed(R"("schema_version":1)", R"("schema_version":+1)"),
        changed(R"("record_id":"record-1")", R"("record_id":null)"),
        changed(R"("record_id":"record-1")", R"("record_id":42)"),
        changed(R"("correctness_parity_verified":true)", R"("correctness_parity_verified":"true")"),
        changed(R"("tests_passed":4)", R"("tests_passed":4294967296)"),
        changed(R"("tests_passed":4)", R"("tests_passed":18446744073709551616)"),
        changed(R"("baseline_median_ns":100)", R"("baseline_median_ns":"100")"),
        changed(R"("baseline_median_ns":100)", R"("baseline_median_ns":0x1p6)"),
        changed(R"("baseline_median_ns":100)", R"("baseline_median_ns":1.)"),
        changed(R"("baseline_median_ns":100)", R"("baseline_median_ns":.1)"),
        changed(R"("baseline_median_ns":100)", R"("baseline_median_ns":1e)"),
        changed(R"("baseline_median_ns":100)", R"("baseline_median_ns":1e999)"),
        changed(R"("baseline_median_ns":100)", R"("baseline_median_ns":1e-999)"),
        changed(R"("limitations":"")", R"("limitations":"\uDC00")"),
        changed(R"("limitations":"")", R"("limitations":"\uD800")"),
        changed(R"("limitations":"")", R"("limitations":"\uD800\u0041")"),
        changed(R"("limitations":"")", R"("limitations":false)")
    };
    for (const auto& line : invalid) {
        if (line.empty() || !write_text(path, good + "\r\n" + line + "\r\n")) {
            DeleteFileW(temp_file); return 12;
        }
        loaded = reader.load();
        if (loaded.success || loaded.win32_error != ERROR_INVALID_DATA || !loaded.records.empty()) {
            DeleteFileW(temp_file); return 13;
        }
    }
    const std::vector<std::string> malformed_utf8 = {
        "\x80", "\xc0\x80", "\xc1\xbf", "\xc2", "\xc2" "A",
        "\xe0\x9f\xbf", "\xed\xa0\x80", "\xe1\x80", "\xe1\x80" "A",
        "\xf0\x8f\xbf\xbf", "\xf4\x90\x80\x80", "\xf5\x80\x80\x80",
        "\xf1\x80\x80", "\xff"
    };
    for (const auto& bytes : malformed_utf8) {
        const auto malformed = changed(R"("limitations":"")",
            "\"limitations\":\"" + bytes + "\"");
        if (malformed.empty() || !write_text(path, good + "\r\n" + malformed + "\r\n")) {
            DeleteFileW(temp_file); return 17;
        }
        loaded = reader.load();
        if (loaded.success || loaded.win32_error != ERROR_INVALID_DATA || !loaded.records.empty()) {
            DeleteFileW(temp_file); return 18;
        }
    }
    // Unknown fields must not bypass encoding validation.
    const auto malformed_key = good.substr(0, good.size() - 1) + ",\"\x80\":0}";
    if (!write_text(path, malformed_key + "\r\n")) { DeleteFileW(temp_file); return 19; }
    loaded = reader.load();
    if (loaded.success || !loaded.records.empty()) { DeleteFileW(temp_file); return 20; }

    const std::string boundary_utf8 =
        "\x7f\xc2\x80\xdf\xbf\xe0\xa0\x80\xed\x9f\xbf"
        "\xee\x80\x80\xef\xbf\xbf\xf0\x90\x80\x80\xf4\x8f\xbf\xbf";
    auto unicode = sample("unicode");
    unicode.limitations = boundary_utf8;
    if (!write_text(path, "") || !writer.append(unicode).success) {
        DeleteFileW(temp_file); return 21;
    }
    loaded = reader.load();
    if (!loaded.success || loaded.records.size() != 1 ||
        loaded.records[0].limitations != boundary_utf8) {
        DeleteFileW(temp_file); return 22;
    }

    auto valid = changed(R"("baseline_median_ns":100)", R"("baseline_median_ns":1.25e+2)");
    const auto marker = valid.find(R"("limitations":"")");
    if (marker == std::string::npos) { DeleteFileW(temp_file); return 14; }
    valid.replace(marker, std::string(R"("limitations":"")").size(), R"("limitations":"\uD83D\uDE00")");
    if (!write_text(path, valid + "\r\n")) { DeleteFileW(temp_file); return 15; }
    loaded = reader.load();
    if (!loaded.success || loaded.records.size() != 1 ||
        loaded.records[0].baseline_median_ns != 125.0 ||
        loaded.records[0].limitations != "\xf0\x9f\x98\x80") {
        DeleteFileW(temp_file); return 16;
    }

    const std::string complete = serialize_finding_jsonl(first) + "\r\n";
    if (!write_text(path, complete + "{\"partial\":")) {
        DeleteFileW(temp_file); return 5;
    }
    loaded = reader.load();
    if (!loaded.success || loaded.records.size() != 1 ||
        loaded.ignored_incomplete_tail_bytes == 0) {
        DeleteFileW(temp_file); return 6;
    }

    if (!write_text(path, complete + "{bad json}\r\n")) {
        DeleteFileW(temp_file); return 7;
    }
    loaded = reader.load();
    if (loaded.success || loaded.win32_error != ERROR_INVALID_DATA) {
        DeleteFileW(temp_file); return 8;
    }

    if (!write_text(path, complete + complete)) {
        DeleteFileW(temp_file); return 9;
    }
    loaded = reader.load();
    if (loaded.success || loaded.win32_error != ERROR_DUP_NAME) {
        DeleteFileW(temp_file); return 10;
    }

    ExperimentLedgerReader too_small(path, 8);
    loaded = too_small.load();
    if (loaded.success || loaded.win32_error != ERROR_FILE_TOO_LARGE) {
        DeleteFileW(temp_file); return 11;
    }

    // Cross the streaming buffer boundary and preserve CRLF at the record cap.
    auto large = sample("large");
    large.limitations.assign(140000, 'x');
    const auto large_line = serialize_finding_jsonl(large);
    const std::string tail(200000, 'z');
    const auto large_complete = large_line + "\r\n";
    ExperimentLedgerReader bounded(path, 1024u * 1024u, large_line.size());
    if (!write_text(path, large_complete + tail)) { DeleteFileW(temp_file); return 23; }
    loaded = bounded.load();
    if (!loaded.success || loaded.records.size() != 1 ||
        loaded.records[0].limitations != large.limitations ||
        loaded.ignored_incomplete_tail_bytes != tail.size() ||
        loaded.bytes_read != large_complete.size() + tail.size()) {
        DeleteFileW(temp_file); return 24;
    }
    if (!write_text(path, large_complete + tail + "\n")) { DeleteFileW(temp_file); return 25; }
    loaded = bounded.load();
    if (loaded.success || loaded.win32_error != ERROR_INVALID_DATA || !loaded.records.empty()) {
        DeleteFileW(temp_file); return 26;
    }
    if (!write_text(path, large_complete + large_complete)) { DeleteFileW(temp_file); return 27; }
    loaded = bounded.load();
    if (loaded.success || loaded.win32_error != ERROR_DUP_NAME || !loaded.records.empty()) {
        DeleteFileW(temp_file); return 28;
    }
    if (!write_text(path, "")) { DeleteFileW(temp_file); return 29; }
    loaded = bounded.load();
    if (!loaded.success || !loaded.records.empty() || loaded.bytes_read != 0 ||
        loaded.ignored_incomplete_tail_bytes != 0) { DeleteFileW(temp_file); return 30; }

    // Many short records can amplify memory beyond the raw file size. Callers
    // can impose a count budget without altering existing default behavior.
    std::string many;
    for (unsigned i = 0; i < 64; ++i)
        many += serialize_finding_jsonl(sample("budget-" + std::to_string(i))) + "\r\n";
    if (!write_text(path, many + "torn")) { DeleteFileW(temp_file); return 31; }
    ExperimentLedgerReader exact(path, 1024u * 1024u, 1024u * 1024u, 64);
    loaded = exact.load();
    if (!loaded.success || loaded.records.size() != 64 ||
        loaded.ignored_incomplete_tail_bytes != 4) { DeleteFileW(temp_file); return 32; }
    ExperimentLedgerReader limited(path, 1024u * 1024u, 1024u * 1024u, 63);
    loaded = limited.load();
    if (loaded.success || loaded.win32_error != ERROR_FILE_TOO_LARGE ||
        !loaded.records.empty() || loaded.records.capacity() != 0) {
        DeleteFileW(temp_file); return 33;
    }
    ExperimentLedgerReader zero(path, 1024u * 1024u, 1024u * 1024u, 0);
    loaded = zero.load();
    if (loaded.success || loaded.win32_error != ERROR_FILE_TOO_LARGE ||
        !loaded.records.empty()) { DeleteFileW(temp_file); return 34; }
    if (!write_text(path, "torn")) { DeleteFileW(temp_file); return 35; }
    loaded = zero.load();
    if (!loaded.success || !loaded.records.empty() ||
        loaded.ignored_incomplete_tail_bytes != 4) { DeleteFileW(temp_file); return 36; }
    if (!write_text(path, many + "{bad}\n")) { DeleteFileW(temp_file); return 37; }
    loaded = reader.load();
    if (loaded.success || loaded.win32_error != ERROR_INVALID_DATA ||
        !loaded.records.empty() || loaded.records.capacity() != 0) {
        DeleteFileW(temp_file); return 38;
    }
    // Failure is non-destructive and releases the reader's file handle.
    if (!write_text(path, many)) { DeleteFileW(temp_file); return 39; }
    loaded = reader.load();
    if (!loaded.success || loaded.records.size() != 64) {
        DeleteFileW(temp_file); return 40;
    }

    DeleteFileW(temp_file);
    std::cout << "Experiment ledger restart reader tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
