#include <mtbx/ai/native_intelligence_router.hpp>
#include <array>
#include <cassert>
#include <cmath>
using namespace mtbx::ai::native_intelligence;

int main() {
    constexpr auto code = task_bit(TaskKind::Code);
    constexpr auto image = task_bit(TaskKind::Image);
    const std::array providers{
        ProviderDescriptor{"native-code", ProviderKind::NativeAlgorithm, code, 24, 8, 94.0F, true, true, false},
        ProviderDescriptor{"gemma-small", ProviderKind::LocalModel, code | image, 850, 35, 88.0F, true, true, false},
        ProviderDescriptor{"external-api", ProviderKind::ExternalApi, code | image, 32, 120, 97.0F, true, true, true}
    };
    NativeIntelligenceRouter router;
    TaskRequest request{TaskKind::Code, OperatingMode::Hybrid, 2048, 500, 85.0F, false, false, false, false};
    auto decision = router.choose(request, providers);
    assert(decision.selected() && decision.provider_id == "native-code");
    assert(decision.reason == RouteReason::NativeFirst);

    request.mode = OperatingMode::LocalNative;
    decision = router.choose(request, providers);
    assert(decision.selected() && decision.provider_id == "native-code");

    request.mode = OperatingMode::LocalAI;
    decision = router.choose(request, providers);
    assert(decision.selected() && decision.provider_id == "gemma-small");
    assert(decision.reason == RouteReason::LocalModelSelected);

    request.mode = OperatingMode::Hybrid;
    request.task = TaskKind::Image;
    decision = router.choose(request, providers);
    assert(decision.selected() && decision.provider_id == "gemma-small");

    const std::array external_only{
        ProviderDescriptor{"paid-api", ProviderKind::ExternalApi, image, 16, 90, 96.0F, true, true, true}
    };
    decision = router.choose(request, external_only);
    assert(!decision.selected() && decision.reason == RouteReason::InternetNotEnabled);
    request.internet_enabled = true;
    decision = router.choose(request, external_only);
    assert(!decision.selected() && decision.reason == RouteReason::PaidApiNotApproved);
    request.paid_api_approved = true;
    request.private_data = true;
    decision = router.choose(request, external_only);
    assert(!decision.selected() && decision.reason == RouteReason::PrivateDataNotApproved);
    request.private_data_external_approved = true;
    decision = router.choose(request, external_only);
    assert(decision.selected() && decision.reason == RouteReason::ExternalApiApproved);

    auto restricted = external_only;
    restricted[0].licence_approved = false;
    decision = router.choose(request, restricted);
    assert(!decision.selected() && decision.reason == RouteReason::LicenceNotApproved);

    auto low_memory = providers;
    request.memory_budget_mb = 100;
    request.task = TaskKind::Image;
    decision = router.choose(request, low_memory);
    assert(decision.selected() && decision.provider_id != "gemma-small");

    request.mode = OperatingMode::LocalAI;
    request.memory_budget_mb = 2048;
    request.task = TaskKind::Code;
    decision = router.choose(request, providers);
    assert(decision.selected() && decision.provider_id == "gemma-small");

    const std::array native_only{
        ProviderDescriptor{"native", ProviderKind::NativeAlgorithm, code, 24, 8, 94.0F, true, true, false}
    };
    request.memory_budget_mb = 16;
    decision = router.choose(request, native_only);
    assert(!decision.selected());

    request.memory_budget_mb = 2048;
    request.minimum_quality = 101.0F;
    decision = router.choose(request, providers);
    assert(decision.status == RouteStatus::InvalidRequest);
    request.minimum_quality = 85.0F;
    request.latency_budget_ms = 0;
    decision = router.choose(request, providers);
    assert(decision.status == RouteStatus::InvalidRequest);
    request.latency_budget_ms = 500;
    request.minimum_quality = std::nanf("");
    decision = router.choose(request, providers);
    assert(decision.status == RouteStatus::InvalidRequest);
}
