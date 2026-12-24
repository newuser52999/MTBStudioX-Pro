# Test preflight learning rule
Trigger: adding, renaming or removing a WindowsNext/Tests/*_test.cpp file.
Reuse: python WindowsNext/tools/check_test_registration.py
If registration fails, stop and coordinate the minimal CMake correction with the build owner. Do not bypass the checker or remove the test to silence it.
After registration passes, configure and build the affected target, then execute its registered test. Record revision, commands, exit codes and evidence separately for each stage. A registration pass is not a compilation or execution pass.
Source lesson: lesson_test_registration.md. This is a reference rule, not an installed hook or automated enforcement mechanism.
