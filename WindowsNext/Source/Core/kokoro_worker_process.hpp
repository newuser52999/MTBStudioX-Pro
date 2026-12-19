#pragma once
#include "kokoro_provider_contract.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::audio::kokoro {
enum class WorkerProcessError : std::uint8_t {
    None, UnsupportedPlatform, InvalidConfiguration, StagingFailed,
    LaunchFailed, TimedOut, WorkerFailed, MissingOutput, OutputTooLarge, ReadFailed
};
struct WorkerProcessResult {
    WorkerProcessError error = WorkerProcessError::None;
    std::vector<std::uint8_t> wav_bytes;
    [[nodiscard]] explicit operator bool() const noexcept {
        return error == WorkerProcessError::None && !wav_bytes.empty();
    }
};

// Runs only a caller-configured local Python executable and worker script.
// No shell, package installation, model download or network fallback is used.
class KokoroWorkerProcess final {
public:
    KokoroWorkerProcess(std::filesystem::path python_executable,
                        std::filesystem::path worker_script,
                        std::uint32_t timeout_ms = 120000U,
                        std::uint64_t max_output_bytes = 256ULL * 1024ULL * 1024ULL)
        : python_(std::move(python_executable)),
          script_(std::move(worker_script)),
          timeout_ms_(timeout_ms),
          max_output_bytes_(max_output_bytes) {}

    // False until both local programs have been chosen.
    [[nodiscard]] bool configured() const noexcept {
        return !python_.empty() && !script_.empty() && timeout_ms_ != 0U;
    }

    [[nodiscard]] WorkerProcessResult synthesize(
        const KokoroSynthesisRequest& request) const noexcept {
        WorkerProcessResult result;
#ifndef _WIN32
        result.error = WorkerProcessError::UnsupportedPlatform;
        return result;
#else
        if (KokoroProviderContract::validate(request) != KokoroRequestError::None ||
            python_.empty() || script_.empty() || timeout_ms_ == 0U ||
            max_output_bytes_ == 0U || max_output_bytes_ > 256ULL * 1024ULL * 1024ULL) {
            result.error = WorkerProcessError::InvalidConfiguration;
            return result;
        }
        try {
            std::error_code ec;
            if (!std::filesystem::is_regular_file(python_, ec) || ec ||
                !std::filesystem::is_regular_file(script_, ec) || ec) {
                result.error = WorkerProcessError::InvalidConfiguration;
                return result;
            }
            auto staging = std::filesystem::temp_directory_path(ec);
            if (ec) { result.error = WorkerProcessError::StagingFailed; return result; }
            staging /= L"MTBStudioX_Kokoro_Worker";
            std::filesystem::create_directories(staging, ec);
            if (ec) { result.error = WorkerProcessError::StagingFailed; return result; }
            const auto nonce = std::to_wstring(GetTickCount64()) + L"_" +
                               std::to_wstring(GetCurrentProcessId());
            auto job = staging / nonce;
            if (!std::filesystem::create_directory(job, ec) || ec) {
                result.error = WorkerProcessError::StagingFailed;
                return result;
            }
            const std::wstring output_name = L"speech.wav";
            const auto output_path = job / output_name;
            const auto log_path = job / L"worker.log";
            HANDLE log = CreateFileW(log_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
            if (log == INVALID_HANDLE_VALUE) {
                std::filesystem::remove_all(job, ec);
                result.error = WorkerProcessError::StagingFailed;
                return result;
            }
            SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
            HANDLE child_stdin_read = nullptr, parent_stdin_write = nullptr;
            if (!CreatePipe(&child_stdin_read, &parent_stdin_write, &sa, 0) ||
                !SetHandleInformation(parent_stdin_write, HANDLE_FLAG_INHERIT, 0)) {
                CloseHandle(log);
                if (child_stdin_read) CloseHandle(child_stdin_read);
                if (parent_stdin_write) CloseHandle(parent_stdin_write);
                std::filesystem::remove_all(job, ec);
                result.error = WorkerProcessError::LaunchFailed;
                return result;
            }
            const auto quote = [](const std::wstring& value) {
                std::wstring out = L"\"";
                for (const wchar_t ch : value) {
                    if (ch == L'\"') out += L'\\';
                    out += ch;
                }
                out += L'\"';
                return out;
            };
            std::wstring command = quote(python_.wstring()) + L" " + quote(script_.wstring());
            STARTUPINFOW startup{};
            startup.cb = sizeof(startup);
            startup.dwFlags = STARTF_USESTDHANDLES;
            startup.hStdInput = child_stdin_read;
            startup.hStdOutput = log;
            startup.hStdError = log;
            PROCESS_INFORMATION process{};
            const BOOL created = CreateProcessW(python_.c_str(), command.data(),
                nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, job.c_str(),
                &startup, &process);
            CloseHandle(child_stdin_read);
            CloseHandle(log);
            if (!created) {
                CloseHandle(parent_stdin_write);
                std::filesystem::remove_all(job, ec);
                result.error = WorkerProcessError::LaunchFailed;
                return result;
            }
            const auto json_escape = [](const std::string& value) {
                std::string out;
                for (const unsigned char ch : value) {
                    if (ch == '\"' || ch == '\\') { out += '\\'; out += static_cast<char>(ch); }
                    else if (ch < 0x20U) { out += ' '; }
                    else out += static_cast<char>(ch);
                }
                return out;
            };
            const auto utf8 = [](const std::filesystem::path& path) {
                const auto value = path.u8string();
                return std::string(value.begin(), value.end());
            };
            const std::string payload =
                "{\"text\":\"" + json_escape(request.text) +
                "\",\"language\":\"" + json_escape(request.language) +
                "\",\"voice\":\"" + json_escape(request.voice) +
                "\",\"speed\":" + std::to_string(request.speed) +
                ",\"staging_dir\":\"" + json_escape(utf8(job)) +
                "\",\"output_name\":\"speech.wav\"}";
            DWORD written = 0U;
            const BOOL sent = WriteFile(parent_stdin_write, payload.data(),
                static_cast<DWORD>(payload.size()), &written, nullptr);
            CloseHandle(parent_stdin_write);
            if (!sent || written != payload.size()) {
                TerminateProcess(process.hProcess, 1U);
                WaitForSingleObject(process.hProcess, 5000U);
                CloseHandle(process.hThread); CloseHandle(process.hProcess);
                std::filesystem::remove_all(job, ec);
                result.error = WorkerProcessError::LaunchFailed;
                return result;
            }
            const DWORD wait = WaitForSingleObject(process.hProcess, timeout_ms_);
            if (wait == WAIT_TIMEOUT) {
                TerminateProcess(process.hProcess, 2U);
                WaitForSingleObject(process.hProcess, 5000U);
                result.error = WorkerProcessError::TimedOut;
            } else if (wait != WAIT_OBJECT_0) {
                result.error = WorkerProcessError::WorkerFailed;
            } else {
                DWORD exit_code = 1U;
                if (!GetExitCodeProcess(process.hProcess, &exit_code) || exit_code != 0U)
                    result.error = WorkerProcessError::WorkerFailed;
                else if (!std::filesystem::is_regular_file(output_path, ec) || ec)
                    result.error = WorkerProcessError::MissingOutput;
                else {
                    const auto size = std::filesystem::file_size(output_path, ec);
                    if (ec) result.error = WorkerProcessError::ReadFailed;
                    else if (size == 0U || size > max_output_bytes_)
                        result.error = WorkerProcessError::OutputTooLarge;
                    else {
                        std::ifstream input(output_path, std::ios::binary);
                        if (!input) result.error = WorkerProcessError::ReadFailed;
                        else {
                            result.wav_bytes.assign(std::istreambuf_iterator<char>(input),
                                                    std::istreambuf_iterator<char>());
                            if (result.wav_bytes.size() != size)
                                result.error = WorkerProcessError::ReadFailed;
                        }
                    }
                }
            }
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            std::filesystem::remove_all(job, ec);
            return result;
        } catch (...) {
            result.error = WorkerProcessError::WorkerFailed;
            return result;
        }
#endif
    }
private:
    std::filesystem::path python_;
    std::filesystem::path script_;
    std::uint32_t timeout_ms_;
    std::uint64_t max_output_bytes_;
};
} // namespace mtb::audio::kokoro
