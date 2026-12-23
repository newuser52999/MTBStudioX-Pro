// MTBSTUDIOX PRO | UNS-08A | Release-active contract tests
// C++20 | No external dependencies | ZERO CUDA
#include "../Source/Core/intelligence/inference_provider_contract.hpp"
#include <cstdlib>
#include <iostream>
namespace {
int failures = 0;
void check(bool condition, const char* expression, int line) {
    if (!condition) { std::cerr << "[FAIL] line " << line << ": " << expression << '\n'; ++failures; }
}
#define CHECK(expression) check((expression), #expression, __LINE__)
}
int main() {
    using namespace mtb::intelligence;
    ProviderPolicy policy{};
    CHECK(policy.mode == OperatingMode::LocalNative);
    CHECK(policy.native_algorithms_enabled());
    CHECK(!policy.ai_may_run());
    CHECK(policy.authorize(ProviderLocality::InProcess, false) == ProviderError::Disabled);
    policy.mode = OperatingMode::LocalAi;
    policy.ai_enabled = true;
    CHECK(policy.ai_may_run());
    CHECK(!policy.hybrid_combines_native_and_ai());
    CHECK(policy.authorize(ProviderLocality::InProcess, false) == ProviderError::None);
    CHECK(policy.authorize(ProviderLocality::LocalService, false) == ProviderError::None);
    policy.mode = OperatingMode::Hybrid;
    CHECK(policy.hybrid_combines_native_and_ai());
    CHECK(policy.native_algorithms_enabled());
    CHECK(policy.authorize(ProviderLocality::RemoteService, false) == ProviderError::ApprovalRequired);
    CHECK(policy.authorize(ProviderLocality::RemoteService, true) == ProviderError::NetworkPermissionDenied);
    policy.internet.internet_enabled = true;
    CHECK(!policy.internet.permits(NetworkOperation::RemoteInference));
    policy.internet.remote_inference = true;
    CHECK(policy.internet.permits(NetworkOperation::RemoteInference));
    CHECK(!policy.internet.permits(NetworkOperation::WebResearch));
    CHECK(policy.authorize(ProviderLocality::RemoteService, true) == ProviderError::None);
    CHECK(policy.authorize(ProviderLocality::RemoteService, false) == ProviderError::ApprovalRequired);
    policy.internet.internet_enabled = false;
    CHECK(!policy.internet.permits(NetworkOperation::RemoteInference));
    CHECK(policy.authorize(ProviderLocality::RemoteService, true) == ProviderError::NetworkPermissionDenied);
    policy.internet.internet_enabled = true;
    policy.internet.github_access = true;
    CHECK(policy.internet.permits(NetworkOperation::GitHubAccess));
    CHECK(!policy.internet.permits(NetworkOperation::ModelDownload));
    InferenceRequest request{};
    CHECK(validate_request(request) == ProviderError::InvalidRequest);
    request.prompt = "Create a forest stage";
    CHECK(validate_request(request) == ProviderError::ResourceLimit);
    request.memory_budget_bytes = 1024u;
    CHECK(validate_request(request) == ProviderError::None);
    request.prompt.assign(kMaxPromptBytes + 1u, 'x');
    CHECK(validate_request(request) == ProviderError::InvalidRequest);
    if (failures == 0) {
        std::cout << "[PASS] UNS-08A provider contract: all checks passed\n";
        return EXIT_SUCCESS;
    }
    std::cerr << failures << " check(s) failed\n";
    return EXIT_FAILURE;
}
