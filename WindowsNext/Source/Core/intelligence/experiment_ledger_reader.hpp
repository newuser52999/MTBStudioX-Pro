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
#include <charconv>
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
        const bool size_ok = GetFileSizeEx(file, &size) != 0;
        if (!size_ok || size.QuadPart < 0 ||
            static_cast<std::uint64_t>(size.QuadPart) > maximum_file_bytes_ ||
            static_cast<std::uint64_t>(size.QuadPart) >
                (std::numeric_limits<std::size_t>::max)()) {
            result.win32_error = !size_ok ? GetLastError() : ERROR_FILE_TOO_LARGE;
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
