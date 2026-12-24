#include <mtbx/ai/model_router.hpp>
// Keep checks active in Release builds.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <limits>
#include <cmath>
using namespace mtbx::ai;
int main() {
    assert(ModelRouter().choose(100.0).reason == RoutingReason::Disabled);
    RoutingSettings s; s.enabled = true;
    assert(ModelRouter(s).choose(100.0).reason == RoutingReason::MissingAuthorization);
    s.authorized = true;
    assert(ModelRouter(s).choose(100.0).reason == RoutingReason::MissingAuthorization);
    s.allow_paid_requests = true;
    assert(ModelRouter(s).choose(100.0).model == "claude-opus-5-6");
    assert(ModelRouter(s).choose(9.0).reason == RoutingReason::QuotaExhausted);
    s.fallback_enabled = true;
    assert(ModelRouter(s).choose(10.0).model == "claude-sonnet-5-6");
    assert(ModelRouter(s).choose(10.1).model == "claude-opus-5-6");
    assert(ModelRouter(s).choose(-1.0).reason == RoutingReason::InvalidSettings);
    assert(ModelRouter(s).choose(101.0).reason == RoutingReason::InvalidSettings);
    assert(ModelRouter(s).choose(0.0).ready);
    // A fallback choice still requires all three permissions, even at zero quota.
    for (int flags = 0; flags < 8; ++flags) {
        auto policy = s;
        policy.enabled = (flags & 1) != 0;
        policy.authorized = (flags & 2) != 0;
        policy.allow_paid_requests = (flags & 4) != 0;
        for (double quota : {0.0, 10.0, 100.0}) {
            const auto choice = ModelRouter(policy).choose(quota);
            if (flags != 7) {
                assert(!choice.ready && choice.model.empty());
                assert(choice.reason == (policy.enabled ? RoutingReason::MissingAuthorization
                                                        : RoutingReason::Disabled));
            } else {
                const bool fallback = quota <= policy.fallback_at_quota_percent;
                assert(choice.ready);
                assert(choice.reason == (fallback ? RoutingReason::ExplicitFallback : RoutingReason::Primary));
                assert(choice.model == (fallback ? policy.fallback_model : policy.primary_model));
            }
        }
    }
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const auto infinity = std::numeric_limits<double>::infinity();
    for (double invalid : {nan, infinity, -infinity}) {
        assert(ModelRouter(s).choose(invalid).reason == RoutingReason::InvalidSettings);
        auto bad = s;
        bad.fallback_at_quota_percent = invalid;
        assert(ModelRouter(bad).choose(50).reason == RoutingReason::InvalidSettings);
        for (auto rates : {TokenPricing{invalid,1,1},TokenPricing{1,invalid,1},TokenPricing{1,1,invalid}}) {
            bool rejected = false;
            try { (void)estimated_cost_usd(1,1,1,rates); }
            catch (const std::invalid_argument&) { rejected = true; }
            assert(rejected);
        }
    }
    bool overflow = false;
    try { (void)estimated_cost_usd(2000000,0,0,{std::numeric_limits<double>::max(),0,0}); }
    catch (const std::overflow_error&) { overflow = true; }
    assert(overflow);
    s.primary_model = "claude-opus-5-5";
    s.fallback_model = "claude-sonnet-5-5";
    assert(ModelRouter(s).choose(50).model == s.primary_model);
    assert(ModelRouter(s).choose(3).model == s.fallback_model);
    s.fallback_model = "claude-haiku-5-5";
    assert(ModelRouter(s).choose(3).model == s.fallback_model);
    s.fallback_model = "unexpected";
    assert(!ModelRouter(s).choose(3).ready);
    s.fallback_model = "claude-sonnet-5-6";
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
