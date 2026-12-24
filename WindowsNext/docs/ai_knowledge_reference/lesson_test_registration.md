# Learning record: missing test registration
Evidence: https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51465834703/job/159042414200
Revision: 598d56c637931576fbe11264f882c3c0ca4d7aea
Observed: WindowsNext/tools/check_test_registration.py exited 1 because Tests/intelligence_provider_contract_test.cpp was never built; diagnostic requests intelligence_provider_contract in foreach(test_name ...) list. Compilation did not start. Missing artifacts are downstream consequences; Node deprecation warning is separate.
Lesson: adding test source is not equivalent to registering or running tests. Check registration before CI, then compile and execute tests. Proposed correction: register target in appropriate CMake list with owner approval. Verify current branch first to avoid duplicate repair. Correction not applied or validated here; protected CMake/CI untouched. Diagnostic confirmed, repair pending verification.
