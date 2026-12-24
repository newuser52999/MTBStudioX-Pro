#include "../../Source/Core/intelligence/windows_experiment_stdio_pipes.hpp"

#if defined(_WIN32)
#include <iostream>

using namespace mtb::ai::v2::experiment::windows;

int main() {
    ChildStandardPipes pipes;
    const DWORD created = create_child_standard_pipes(pipes);
    if (created != ERROR_SUCCESS) return 1;
    if (!pipes.stdout_pipe.parent_read || !pipes.stdout_pipe.child_write ||
        !pipes.stderr_pipe.parent_read || !pipes.stderr_pipe.child_write ||
        !pipes.stdin_null) return 2;

    DWORD flags = 0;
    if (!GetHandleInformation(pipes.stdout_pipe.parent_read.get(), &flags)) return 4;
    if ((flags & HANDLE_FLAG_INHERIT) != 0) return 5;
    if (!GetHandleInformation(pipes.stdout_pipe.child_write.get(), &flags)) return 6;
    if ((flags & HANDLE_FLAG_INHERIT) == 0) return 7;
    if (!GetHandleInformation(pipes.stderr_pipe.parent_read.get(), &flags)) return 8;
    if ((flags & HANDLE_FLAG_INHERIT) != 0) return 9;
    if (!GetHandleInformation(pipes.stderr_pipe.child_write.get(), &flags)) return 10;
    if ((flags & HANDLE_FLAG_INHERIT) == 0) return 11;
    if (!GetHandleInformation(pipes.stdin_null.get(), &flags)) return 12;
    if ((flags & HANDLE_FLAG_INHERIT) == 0) return 13;

    SIZE_T attribute_bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attribute_bytes);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || attribute_bytes == 0) return 14;
    auto* attribute_list = static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(
        HeapAlloc(GetProcessHeap(), 0, attribute_bytes));
    if (attribute_list == nullptr) return 15;
    if (!InitializeProcThreadAttributeList(attribute_list, 1, 0, &attribute_bytes)) return 16;
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.lpAttributeList = attribute_list;
    HANDLE inherited_handles[3]{};
    if (configure_child_handle_allowlist(startup, pipes, inherited_handles) != ERROR_SUCCESS) return 17;
    if (inherited_handles[0] != pipes.stdout_pipe.child_write.get() ||
        inherited_handles[1] != pipes.stderr_pipe.child_write.get() ||
        inherited_handles[2] != pipes.stdin_null.get()) return 22;
    if (configure_child_standard_output(startup,
        pipes.stdout_pipe.child_write.get(),
        pipes.stderr_pipe.child_write.get(),
        pipes.stdin_null.get()) != ERROR_SUCCESS) return 18;
    if ((startup.StartupInfo.dwFlags & STARTF_USESTDHANDLES) == 0) return 19;
    if (startup.StartupInfo.hStdOutput != pipes.stdout_pipe.child_write.get() ||
        startup.StartupInfo.hStdError != pipes.stderr_pipe.child_write.get() ||
        startup.StartupInfo.hStdInput != pipes.stdin_null.get()) return 20;

    STARTUPINFOEXW invalid{};
    if (configure_child_standard_output(invalid, nullptr,
        pipes.stderr_pipe.child_write.get(), pipes.stdin_null.get()) != ERROR_INVALID_HANDLE)
        return 21;
    DeleteProcThreadAttributeList(attribute_list);
    HeapFree(GetProcessHeap(), 0, attribute_list);

    std::cout << "Windows experiment stdio pipe tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
