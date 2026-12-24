#pragma once
// Creates an AppContainer child suspended, assigns it to a Job Object, then resumes.
// No inherited handles, no capabilities, and no shell are used.
// This is a launcher primitive, not a complete sandbox: the caller must still
// enforce artifact verification, fresh workspace ACLs, wall timeout and output policy.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include "windows_appcontainer_workspace.hpp"
#include "windows_job_object_containment.hpp"
#include "windows_experiment_output_drain.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::v2::experiment::windows {

class AttributeList final {
public:
    AttributeList() noexcept = default;
    ~AttributeList() { reset(); }
    AttributeList(const AttributeList&) = delete;
    AttributeList& operator=(const AttributeList&) = delete;
    AttributeList(AttributeList&& other) noexcept
        : list_(other.list_), heap_(other.heap_) {
        other.list_ = nullptr;
        other.heap_ = nullptr;
    }
    AttributeList& operator=(AttributeList&& other) noexcept {
        if (this != &other) {
            reset();
            list_ = other.list_;
            heap_ = other.heap_;
            other.list_ = nullptr;
            other.heap_ = nullptr;
        }
        return *this;
    }
    LPPROC_THREAD_ATTRIBUTE_LIST get() const noexcept { return list_; }

    DWORD initialize(DWORD count) noexcept {
        SIZE_T bytes = 0;
        SetLastError(ERROR_SUCCESS);
        if (InitializeProcThreadAttributeList(nullptr, count, 0, &bytes) ||
            GetLastError() != ERROR_INSUFFICIENT_BUFFER || bytes == 0)
            return GetLastError() == ERROR_SUCCESS ? ERROR_INVALID_DATA : GetLastError();
        heap_ = GetProcessHeap();
        list_ = static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(
            HeapAlloc(heap_, 0, bytes));
        if (list_ == nullptr) return ERROR_OUTOFMEMORY;
        if (!InitializeProcThreadAttributeList(list_, count, 0, &bytes)) {
            const DWORD error = GetLastError();
            reset();
            return error;
        }
        return ERROR_SUCCESS;
    }

    void reset() noexcept {
        if (list_ != nullptr) {
            DeleteProcThreadAttributeList(list_);
            HeapFree(heap_, 0, list_);
        }
        list_ = nullptr;
        heap_ = nullptr;
    }
private:
    LPPROC_THREAD_ATTRIBUTE_LIST list_ = nullptr;
    HANDLE heap_ = nullptr;
};

inline bool is_local_absolute_path(const std::wstring& path) noexcept {
    return path.size() >= 3 &&
        ((path[0] >= L'A' && path[0] <= L'Z') ||
         (path[0] >= L'a' && path[0] <= L'z')) &&
        path[1] == L':' && (path[2] == L'\\' || path[2] == L'/') &&
        path.find(L'\0') == std::wstring::npos;
}

inline bool append_windows_argv_quoted(std::wstring& out,
                                       const std::wstring& arg) {
    if (arg.find(L'\0') != std::wstring::npos) return false;
    out.push_back(L'"');
    std::size_t slashes = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++slashes;
            continue;
        }
        if (ch == L'"') {
            out.append(slashes * 2 + 1, L'\\');
            out.push_back(L'"');
            slashes = 0;
            continue;
        }
        out.append(slashes, L'\\');
        slashes = 0;
        out.push_back(ch);
    }
    out.append(slashes * 2, L'\\');
    out.push_back(L'"');
    return true;
}

inline bool build_windows_command_line(const std::wstring& executable,
                                       const std::vector<std::wstring>& arguments,
                                       std::wstring& command_line) {
    command_line.clear();
    if (!append_windows_argv_quoted(command_line, executable)) return false;
    if (arguments.size() > 128) return false;
    for (const auto& argument : arguments) {
        if (argument.size() > 4096) return false;
        command_line.push_back(L' ');
        if (!append_windows_argv_quoted(command_line, argument)) return false;
    }
    // CreateProcessW may modify lpCommandLine; its length must be below 32,767
    // UTF-16 code units including the terminating NUL.
    return command_line.size() < 32766;
}

struct ProcessWaitResult {
    DWORD wait_status = WAIT_FAILED;
    DWORD win32_error = ERROR_SUCCESS;
    DWORD exit_code = STILL_ACTIVE;
};

struct RunningExperiment final {
    // Output is declared first so Job Object destruction kills any remaining
    // descendants before the drain destructor waits for pipe EOF.
    std::unique_ptr<ExperimentOutputDrain> output;
    UniqueHandle process;
    JobObjectContainment job;

    RunningExperiment() = default;
    RunningExperiment(UniqueHandle p, JobObjectContainment j,
                      std::unique_ptr<ExperimentOutputDrain> capture) noexcept
        : output(std::move(capture)), process(std::move(p)), job(std::move(j)) {}
    RunningExperiment(const RunningExperiment&) = delete;
    RunningExperiment& operator=(const RunningExperiment&) = delete;
    RunningExperiment(RunningExperiment&&) noexcept = default;
    RunningExperiment& operator=(RunningExperiment&& other) noexcept {
        if (this != &other) {
            // Close the old job first so KILL_ON_JOB_CLOSE releases pipe writers
            // before the old output session joins its reader threads.
            if (job) job.terminate(ERROR_CANCELLED);
            job = JobObjectContainment{};
            process.reset();
            output.reset();
            output = std::move(other.output);
            process = std::move(other.process);
            job = std::move(other.job);
        }
        return *this;
    }

    ProcessWaitResult wait(DWORD timeout_ms, DWORD& exit_code) const noexcept {
        if (!process) return {WAIT_FAILED, ERROR_INVALID_HANDLE, STILL_ACTIVE};
        const DWORD result = WaitForSingleObject(process.get(), timeout_ms);
        if (result == WAIT_OBJECT_0) {
            if (!GetExitCodeProcess(process.get(), &exit_code))
                return {result, GetLastError(), STILL_ACTIVE};
            return {result, ERROR_SUCCESS, exit_code};
        }
        if (result == WAIT_TIMEOUT) return {result, ERROR_SUCCESS, STILL_ACTIVE};
        return {result, GetLastError(), STILL_ACTIVE};
    }

    JobObjectResult cancel(UINT exit_code = ERROR_CANCELLED) const {
        return job.terminate(exit_code);
    }
};

struct LaunchResult {
    bool success = false;
    DWORD win32_error = ERROR_SUCCESS;
    std::wstring operation;
    RunningExperiment running;
};

class AppContainerProcessLauncher final {
public:
    static LaunchResult launch_suspended_then_resume(
        const AppContainerIdentity& identity,
        JobObjectContainment&& job,
        const std::wstring& executable,
        const std::vector<std::wstring>& arguments,
        const std::wstring& working_directory) {

        if (!identity || !job)
            return failure(ERROR_INVALID_HANDLE, L"validate AppContainer identity and Job Object");
        if (!is_local_absolute_path(executable) ||
            !is_local_absolute_path(working_directory))
            return failure(ERROR_INVALID_NAME, L"require local absolute executable and working-directory paths");

        std::wstring command_line;
        if (!build_windows_command_line(executable, arguments, command_line))
            return failure(ERROR_INVALID_PARAMETER, L"build bounded Windows argv command line");

        ChildStandardPipes pipes;
        DWORD error = create_child_standard_pipes(pipes);
        if (error != ERROR_SUCCESS)
            return failure(error, L"create experiment stdout/stderr pipes");

        AttributeList attributes;
        error = attributes.initialize(2);
        if (error != ERROR_SUCCESS)
            return failure(error, L"initialize process attribute list");

        SECURITY_CAPABILITIES capabilities{};
        capabilities.AppContainerSid = identity.sid();
        capabilities.CapabilityCount = 0;
        capabilities.Capabilities = nullptr;
        capabilities.Reserved = 0;

        if (!UpdateProcThreadAttribute(attributes.get(), 0,
                PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES,
                &capabilities, sizeof(capabilities), nullptr, nullptr))
            return failure(GetLastError(), L"set AppContainer security capabilities");

        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.lpAttributeList = attributes.get();
        HANDLE inherited_handles[3]{};
        error = configure_child_handle_allowlist(startup, pipes, inherited_handles);
        if (error != ERROR_SUCCESS)
            return failure(error, L"restrict inherited experiment handles");
        error = configure_child_standard_output(startup,
            pipes.stdout_pipe.child_write.get(), pipes.stderr_pipe.child_write.get(),
            pipes.stdin_null.get());
        if (error != ERROR_SUCCESS)
            return failure(error, L"configure experiment standard streams");

        PROCESS_INFORMATION process_info{};
        const DWORD flags = CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT |
                            CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW;
        if (!CreateProcessW(executable.c_str(), command_line.data(),
                nullptr, nullptr, TRUE, flags, nullptr,
                working_directory.c_str(),
                &startup.StartupInfo, &process_info))
            return failure(GetLastError(), L"CreateProcessW AppContainer suspended");

        UniqueHandle process(process_info.hProcess);
        UniqueHandle thread(process_info.hThread);

        const auto assigned = job.assign_suspended_process(process.get());
        if (!assigned.success) {
            const DWORD assign_error = assigned.win32_error;
            TerminateProcess(process.get(), assign_error);
            WaitForSingleObject(process.get(), 5000);
            return failure(assign_error, L"assign suspended process to Job Object");
        }

        std::unique_ptr<ExperimentOutputDrain> output;
        try {
            output = std::make_unique<ExperimentOutputDrain>(
                4u * 1024u * 1024u, 4u * 1024u * 1024u);
        } catch (...) {
            job.terminate(ERROR_NOT_ENOUGH_MEMORY);
            WaitForSingleObject(process.get(), 5000);
            return failure(ERROR_NOT_ENOUGH_MEMORY, L"allocate experiment output drain");
        }
        error = output->start(std::move(pipes));
        if (error != ERROR_SUCCESS) {
            job.terminate(error);
            WaitForSingleObject(process.get(), 5000);
            return failure(error, L"start concurrent stdout/stderr evidence drain");
        }

        if (ResumeThread(thread.get()) == static_cast<DWORD>(-1)) {
            const DWORD resume_error = GetLastError();
            job.terminate(resume_error);
            WaitForSingleObject(process.get(), 5000);
            return failure(resume_error, L"resume contained AppContainer process");
        }

        // The primary thread handle is closed here; process and Job Object handles
        // move to the caller, which must retain them until wait/cancel completes.
        thread.reset();
        LaunchResult result;
        result.success = true;
        result.win32_error = ERROR_SUCCESS;
        result.operation = L"AppContainer process resumed after Job Object assignment";
        result.running = RunningExperiment(std::move(process), std::move(job),
                                            std::move(output));
        return result;
    }

private:
    static LaunchResult failure(DWORD error, const wchar_t* operation) {
        LaunchResult result;
        result.success = false;
        result.win32_error = error;
        result.operation = operation;
        return result;
    }
};

} // namespace mtb::ai::v2::experiment::windows
#endif // _WIN32
