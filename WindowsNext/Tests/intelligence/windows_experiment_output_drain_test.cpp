#include "../../Source/Core/intelligence/windows_experiment_output_drain.hpp"

#if defined(_WIN32)
#include <iostream>
#include <string>

using namespace mtb::ai::v2::experiment::windows;

static bool write_all(HANDLE handle, const char* data, DWORD size) {
    DWORD written = 0;
    return WriteFile(handle, data, size, &written, nullptr) && written == size;
}

int main() {
    ChildStandardPipes pipes;
    if (create_child_standard_pipes(pipes) != ERROR_SUCCESS) return 1;

    const std::string out = "stdout-line-1\nstdout-line-2\n";
    const std::string err = "stderr-warning\n";
    if (!write_all(pipes.stdout_pipe.child_write.get(), out.data(),
                   static_cast<DWORD>(out.size()))) return 2;
    if (!write_all(pipes.stderr_pipe.child_write.get(), err.data(),
                   static_cast<DWORD>(err.size()))) return 3;

    // Simulate child exit by closing the only writer endpoints before draining.
    pipes.stdout_pipe.child_write.reset();
    pipes.stderr_pipe.child_write.reset();

    ExperimentOutputDrain drain(128, 128);
    if (drain.start(std::move(pipes)) != ERROR_SUCCESS) return 4;
    drain.join();
    if (!drain.complete()) return 5;

    const auto& stdout_log = drain.stdout_evidence();
    const auto& stderr_log = drain.stderr_evidence();
    if (stdout_log.excerpt != out || stdout_log.bytes_observed != out.size() ||
        stdout_log.bytes_captured != out.size() || stdout_log.truncated) return 6;
    if (stderr_log.excerpt != err || stderr_log.bytes_observed != err.size() ||
        stderr_log.bytes_captured != err.size() || stderr_log.truncated) return 7;
    if (stdout_log.sha256_captured_bytes.size() != 64 ||
        stderr_log.sha256_captured_bytes.size() != 64) return 8;

    ChildStandardPipes capped_pipes;
    if (create_child_standard_pipes(capped_pipes) != ERROR_SUCCESS) return 9;
    const std::string noisy(4096, 'x');
    if (!write_all(capped_pipes.stdout_pipe.child_write.get(), noisy.data(),
                   static_cast<DWORD>(noisy.size()))) return 10;
    capped_pipes.stdout_pipe.child_write.reset();
    capped_pipes.stderr_pipe.child_write.reset();

    ExperimentOutputDrain capped(32, 32);
    if (capped.start(std::move(capped_pipes)) != ERROR_SUCCESS) return 11;
    capped.join();
    if (!capped.drained_to_eof() || capped.complete()) return 12;
    if (capped.stdout_evidence().bytes_observed != noisy.size() ||
        capped.stdout_evidence().bytes_captured != 32 ||
        !capped.stdout_evidence().truncated) return 13;

    std::cout << "Windows concurrent experiment output drain tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
