#include <mtbx/ai/model_router.hpp>
#include <cassert>
#include <cmath>
using namespace mtbx::ai;
int main() {
    assert(ModelRouter().choose(100.0).reason == RoutingReason::Disabled);
    RoutingSettings s; s.enabled = true;
    assert(ModelRouter(s).choose(100.0).reason == RoutingReason::MissingAuthorization);
    s.authorized = true;
    assert(ModelRouter(s).choose(100.0).reason == RoutingReason::MissingAuthorization);
    s.allow_paid_requests = true;
    assert(ModelRouter(s).choose(100.0).model == "claude-opus-5-5");
    assert(ModelRouter(s).choose(9.0).reason == RoutingReason::QuotaExhausted);
    s.fallback_enabled = true;
    assert(ModelRouter(s).choose(10.0).model == "claude-sonnet-5-5");
    assert(ModelRouter(s).choose(10.1).model == "claude-opus-5-5");
    assert(ModelRouter(s).choose(-1.0).reason == RoutingReason::InvalidSettings);
    assert(ModelRouter(s).choose(101.0).reason == RoutingReason::InvalidSettings);
    assert(ModelRouter(s).choose(0.0).ready);
    s.primary_model = "claude-opus-5-5-max";
    assert(ModelRouter(s).choose(100.0).reason == RoutingReason::InvalidSettings);
    s.primary_model = "claude-opus-5-5";
    s.fallback_at_quota_percent = 200.0;
    assert(ModelRouter(s).choose(100.0).reason == RoutingReason::InvalidSettings);
    assert(std::abs(estimated_cost_usd(1000000,1000000,1000000,{4.0,20.0,0.2}) - 24.2) < 1e-9);
    bool failed=false;
    try { (void)estimated_cost_usd(1,1,1,{-1,2,3}); } catch (const std::invalid_argument&) { failed=true; }
    assert(failed);
}
