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
#include <new>
#include <stdexcept>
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
        std::size_t maximum_record_bytes = 1024u * 1024u,
        std::size_t maximum_records = (std::numeric_limits<std::size_t>::max)(),
        std::size_t maximum_payload_bytes = (std::numeric_limits<std::size_t>::max)())
        : path_(std::move(path)), maximum_file_bytes_(maximum_file_bytes),
          maximum_record_bytes_(maximum_record_bytes), maximum_records_(maximum_records),
          maximum_payload_bytes_(maximum_payload_bytes) {}

    LedgerLoadResult load() const {
        LedgerLoadResult result;
        HANDLE file = CreateFileW(path_.c_str(), GENERIC_READ, FILE_SHARE_READ,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            result.win32_error = GetLastError();
            result.detail = "open experiment ledger";
            return result;
        }
        struct ReadGuard {
            HANDLE file;
            OVERLAPPED lock{};
            bool locked = false;
            ~ReadGuard() {
                if (locked) UnlockFileEx(file, 0, MAXDWORD, MAXDWORD, &lock);
                CloseHandle(file);
            }
        } guard{file};
        if (!LockFileEx(file, 0, 0, MAXDWORD, MAXDWORD, &guard.lock)) {
            result.win32_error = GetLastError();
            result.detail = "lock experiment ledger for consistent read";
            return result;
        }
        guard.locked = true;
        LARGE_INTEGER size{};
        const bool size_ok = GetFileSizeEx(file, &size) != 0;
        if (!size_ok || size.QuadPart < 0 ||
            static_cast<std::uint64_t>(size.QuadPart) > maximum_file_bytes_ ||
            static_cast<std::uint64_t>(size.QuadPart) >
                (std::numeric_limits<std::size_t>::max)()) {
            result.win32_error = !size_ok ? GetLastError() : ERROR_FILE_TOO_LARGE;
            result.detail = "ledger exceeds configured size limit or size query failed";
            return result;
        }
        const auto total = static_cast<std::uint64_t>(size.QuadPart);
        const auto fail = [&](DWORD error, const char* detail) {
            // Do not retain the potentially large vector allocation on failure.
            std::vector<ExperimentFinding>().swap(result.records);
            result.win32_error = error;
            result.detail = detail;
        };
        try {
            std::unordered_set<std::string> record_ids;
            auto remaining_payload = maximum_payload_bytes_;
            std::string line;
            std::size_t pending = 0;
            bool oversized = false;
            char buffer[64u * 1024u];
            while (result.bytes_read < total) {
                const auto request = static_cast<DWORD>((std::min)(
                    total - result.bytes_read, static_cast<std::uint64_t>(sizeof(buffer))));
                DWORD got = 0;
                if (!ReadFile(file, buffer, request, &got, nullptr)) {
                    const DWORD error = GetLastError();
                    fail(error == ERROR_SUCCESS ? ERROR_HANDLE_EOF : error, "read experiment ledger");
                    return result;
                }
                if (got == 0 || got > request) {
                    fail(ERROR_HANDLE_EOF, "short experiment ledger read");
                    return result;
                }
                result.bytes_read += got;
                for (DWORD i = 0; i < got; ++i) {
                    if (buffer[i] != '\n') {
                        ++pending;
                        if (!oversized && (line.size() < maximum_record_bytes_ ||
                            (line.size() == maximum_record_bytes_ && buffer[i] == '\r')))
                            line.push_back(buffer[i]);
                        else oversized = true;
                        continue;
                    }
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    if (oversized || line.empty() || line.size() > maximum_record_bytes_) {
                        fail(ERROR_INVALID_DATA, "empty or oversized complete JSONL record");
                        return result;
                    }
                    // Optional caller admission limit; never expose a partial ledger.
                    // Default preserves compatibility with existing callers.
                    if (result.records.size() >= maximum_records_) {
                        fail(ERROR_FILE_TOO_LARGE, "ledger exceeds configured record count limit");
                        return result;
                    }
                    ExperimentFinding finding;
                    std::string reason;
                    if (!ledger_json_detail::parse_finding(line, finding, reason)) {
                        fail(ERROR_INVALID_DATA, "invalid complete ledger record");
                        result.detail += ": " + reason;
                        return result;
                    }
                    if (!charge_finding_payload(finding, remaining_payload)) {
                        fail(ERROR_FILE_TOO_LARGE, "ledger exceeds configured decoded payload limit");
                        return result;
                    }
                    if (!record_ids.insert(finding.record_id).second) {
                        fail(ERROR_DUP_NAME, "duplicate record_id in experiment ledger");
                        return result;
                    }
                    result.records.push_back(std::move(finding));
                    line.clear();
                    pending = 0;
                    oversized = false;
                }
            }
            // Count but do not retain an oversized uncommitted tail.
            result.ignored_incomplete_tail_bytes = pending;
        } catch (const std::bad_alloc&) {
            fail(ERROR_NOT_ENOUGH_MEMORY, "allocate experiment ledger records");
            return result;
        } catch (const std::length_error&) {
            fail(ERROR_NOT_ENOUGH_MEMORY, "experiment ledger allocation exceeds container limit");
            return result;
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
    std::size_t maximum_records_;
    std::size_t maximum_payload_bytes_;
};

} // namespace mtb::ai::v2::learning
#endif // _WIN32
