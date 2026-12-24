# Learning record: missing test registration
Evidence: https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51465834703/job/159042414200
Revision: 598d56c637931576fbe11264f882c3c0ca4d7aea
Observed: WindowsNext/tools/check_test_registration.py exited 1 because Tests/intelligence_provider_contract_test.cpp was never built; diagnostic requests intelligence_provider_contract in foreach(test_name ...) list. Compilation did not start. Missing artifacts are downstream consequences; Node deprecation warning is separate.
Lesson: adding test source is not equivalent to registering or running tests. Check registration before CI, then compile and execute tests. Proposed correction: register target in appropriate CMake list with owner approval. Verify current branch first to avoid duplicate repair. Correction not applied or validated here; protected CMake/CI untouched. Diagnostic confirmed, repair pending verification.


## Follow-up evidence: Ori adapter registration (24 December 2026)
Evidence: https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51506771348/job/159178262088
Revision: 387239d0a17a08d7cb8798c8b2dbd7e65a3aafd5
Observed: `python WindowsNext/tools/check_test_registration.py` exited 1 with exactly one diagnostic: `Tests/ori_platformer_adapter_test.cpp` is never built; add `ori_platformer_adapter` to the `foreach(test_name ...)` list in `WindowsNext/CMakeLists.txt`. The workflow stopped before configure/build, so this run proves neither compilation nor test execution. Artifact upload then warned that no files existed because build steps were skipped. The Node.js 20 action deprecation warning is separate and not the cause.

Lesson: when adding a test source, register its target name in the authoritative CMake test list before running Windows smoke CI. Do not bypass the preflight or remove the test. The CMake file is protected; the minimal owner handoff is to add the single missing name, then rerun preflight, build the target, execute the test, and rerun smoke CI. No protected file was changed in this follow-up.
