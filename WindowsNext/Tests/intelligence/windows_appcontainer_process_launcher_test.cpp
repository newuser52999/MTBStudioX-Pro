#include "../../Source/Core/intelligence/windows_appcontainer_process_launcher.hpp"

#if defined(_WIN32)
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

using namespace mtb::ai::v2::experiment::windows;

static_assert(std::is_move_constructible_v<RunningExperiment>);
static_assert(std::is_move_assignable_v<RunningExperiment>);
static_assert(!std::is_copy_constructible_v<RunningExperiment>);

int main() {
    if (!is_local_absolute_path(L"C:\\MTB\\runner.exe")) return 1;
    if (is_local_absolute_path(L"runner.exe")) return 2;
    if (is_local_absolute_path(L"\\\\server\\share\\runner.exe")) return 3;
    if (is_local_absolute_path(L"C:relative\\runner.exe")) return 4;

    std::wstring command;
    const std::vector<std::wstring> args = {
        L"--mode", L"value with spaces", L"quote\"inside", L"trailing\\"
    };
    if (!build_windows_command_line(L"C:\\MTB Tools\\runner.exe", args, command))
        return 5;
    const std::wstring expected =
        L"\"C:\\MTB Tools\\runner.exe\" \"--mode\" \"value with spaces\" "
        L"\"quote\\\"inside\" \"trailing\\\\\"";
    if (command != expected) return 6;

    std::wstring invalid;
    if (build_windows_command_line(L"C:\\runner.exe", {std::wstring(1, L'\\0')}, invalid))
        return 7;
    std::vector<std::wstring> too_many(129, L"x");
    if (build_windows_command_line(L"C:\\runner.exe", too_many, invalid))
        return 8;
    if (build_windows_command_line(L"C:\\runner.exe", {std::wstring(4097, L'x')}, invalid))
        return 9;

    AttributeList attributes;
    const DWORD attribute_error = attributes.initialize(1);
    if (attribute_error != ERROR_SUCCESS || attributes.get() == nullptr) return 10;

    AppContainerIdentity missing_identity;
    JobObjectContainment job;
    const auto created = JobObjectContainment::create(job, 256, 1, 10000);
    if (!created.success) return 11;
    const auto rejected = AppContainerProcessLauncher::launch_suspended_then_resume(
        missing_identity, std::move(job), L"C:\\Windows\\System32\\whoami.exe",
        {}, L"C:\\Windows\\Temp");
    if (rejected.success || rejected.win32_error != ERROR_INVALID_HANDLE) return 12;

    std::cout << "Windows AppContainer launcher policy tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
