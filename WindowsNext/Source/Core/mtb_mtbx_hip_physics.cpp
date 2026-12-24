#include "mtb_mtbx_hip_physics.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <numeric>
#include <stdexcept>

namespace mtb::physics::hip_adapter {
namespace {
template<class T> Result<T> fail(PhysicsErrorCode c,const char* m) { return Result<T>::make_error({c,m,0}); }
constexpr bool sdk_compiled=
#if defined(MTB_HAS_HIP_RUNTIME)
 true;
#else
 false;
#endif
void inc(std::uint64_t& n) noexcept { if(n!=(std::numeric_limits<std::uint64_t>::max)()) ++n; }
// Explicit hard ceilings keep a malformed configuration from disabling
// bounded allocation/work guarantees; values are policy, not hardware limits.
bool valid_limits(const PhysicsLimits& l) noexcept {
    return l.max_particles>0 && l.max_particles<=4u*1024u*1024u &&
        l.max_candidate_pairs>0 && l.max_candidate_pairs<=32u*1024u*1024u &&
        l.max_output_pairs>0 && l.max_output_pairs<=4u*1024u*1024u;
}
bool valid_config(const AdapterConfig& c) noexcept {
    return c.preferred_device_index>=0 && valid_limits(c.limits);
}
bool valid_params(const IntegrationParams& p) noexcept {
    return std::isfinite(p.dt_sec) && p.dt_sec>0 && p.gravity.finite() &&
        std::isfinite(p.linear_damping) && p.linear_damping>=0 && p.linear_damping<=1;
}
bool valid_particle(const ParticleState& p) noexcept {
    return p.position.finite() && p.velocity.finite() &&
        std::isfinite(p.inverse_mass) && p.inverse_mass>=0 &&
        std::isfinite(p.radius) && p.radius>=0;
}
bool same_vec(Vec3f a,Vec3f b) noexcept { return a.x==b.x && a.y==b.y && a.z==b.z; }
bool valid_box(const Aabb3f& b) noexcept {
    return b.min_pt.finite() && b.max_pt.finite() &&
        b.min_pt.x<=b.max_pt.x && b.min_pt.y<=b.max_pt.y && b.min_pt.z<=b.max_pt.z;
}
bool overlap(const Aabb3f& a,const Aabb3f& b) noexcept {
    return a.min_pt.x<=b.max_pt.x && a.max_pt.x>=b.min_pt.x &&
        a.min_pt.y<=b.max_pt.y && a.max_pt.y>=b.min_pt.y &&
        a.min_pt.z<=b.max_pt.z && a.max_pt.z>=b.min_pt.z;
}
float axis_value(const Vec3f& p,unsigned axis) noexcept {
    return axis==0u?p.x:axis==1u?p.y:p.z;
}
// Enumerate the complete set once, with inclusive touching semantics.
// Called only after pair_capacity has validated all bounds and capped N*(N-1)/2.
// For larger sets, count 1D candidates exactly on each axis. Choose the
// sparsest axis (x/y/z tie order), then sweep it. Dense/small sets use the
// original ID-order loop. The visitor can stop before publishing a partial
// result. All temporary storage is bounded O(N) and local to the call.
enum class VisitResult { CompleteCanonical, CompleteUnordered, Stopped };
template<class Visit>
VisitResult visit_overlaps(const std::vector<Aabb3f>& boxes,Visit&& visit) {
    const auto n=static_cast<std::uint32_t>(boxes.size());
    const auto brute=[&]() {
        for(std::uint32_t i=0;i<n;++i)
            for(std::uint32_t j=i+1;j<n;++j)
                if(overlap(boxes[i],boxes[j]) && !visit(BroadPhasePair{i,j})) return VisitResult::Stopped;
        return VisitResult::CompleteCanonical;
    };
    if(n<=32u) return brute();
    // Allocate sorting scratch only if an axis has separating intervals.
    // If all intervals on an axis share a common point, its candidate count
    // is exactly all pairs and sorting that axis cannot improve the sweep.
    std::vector<std::uint32_t> order,best_order;
    std::vector<float> ends;
    const auto all=static_cast<std::uint64_t>(n)*(n-1u)/2u;
    auto best_count=all;
    unsigned best_axis=0;
    for(unsigned axis=0;axis<3u;++axis) {
        auto max_start=axis_value(boxes.front().min_pt,axis);
        auto min_end=axis_value(boxes.front().max_pt,axis);
        for(const auto& box:boxes) {
            max_start=(std::max)(max_start,axis_value(box.min_pt,axis));
            min_end=(std::min)(min_end,axis_value(box.max_pt,axis));
        }
        if(max_start<=min_end) continue;
        if(order.empty()) {
            order.resize(n);
            ends.resize(n);
            std::iota(order.begin(),order.end(),std::uint32_t{0});
        }
        std::sort(order.begin(),order.end(),[&](std::uint32_t a,std::uint32_t b) {
            const auto av=axis_value(boxes[a].min_pt,axis);
            const auto bv=axis_value(boxes[b].min_pt,axis);
            return av<bv || (av==bv && a<b);
        });
        for(std::size_t i=0;i<ends.size();++i)
            ends[i]=axis_value(boxes[i].max_pt,axis);
        std::sort(ends.begin(),ends.end());
        std::uint64_t count=0;
        std::size_t expired=0;
        for(std::size_t j=0;j<order.size();++j) {
            const auto start=axis_value(boxes[order[j]].min_pt,axis);
            // Because each interval is valid, every expired end belongs to
            // an earlier start. Equality is a candidate, not an expiration.
            while(expired<j && ends[expired]<start) ++expired;
            count+=static_cast<std::uint64_t>(j-expired);
        }
        if(count==0) return VisitResult::CompleteCanonical;
        if(count<best_count) {
            best_count=count;
            best_axis=axis;
            best_order=order;
        }
    }
    // A dense sweep would repeat nearly all comparisons and require
    // noncanonical output ordering. Keep the cheaper ID-ordered path.
    if(best_count>=all/2u) return brute();
    for(std::size_t i=0;i<best_order.size();++i) {
        const auto a=best_order[i];
        const auto end=axis_value(boxes[a].max_pt,best_axis);
        for(std::size_t j=i+1;j<best_order.size();++j) {
            const auto b=best_order[j];
            if(axis_value(boxes[b].min_pt,best_axis)>end) break;
            if(overlap(boxes[a],boxes[b]) &&
               !visit(BroadPhasePair{(std::min)(a,b),(std::max)(a,b)})) return VisitResult::Stopped;
        }
    }
    return VisitResult::CompleteUnordered;
}
bool ordered(const BroadPhasePair& a,const BroadPhasePair& b) noexcept {
    return a.body_a<b.body_a || (a.body_a==b.body_a && a.body_b<b.body_b);
}
Result<void> validate_particles(const std::vector<ParticleState>& particles,const IntegrationParams& params,
                                const PhysicsLimits& limits) {
    if(!valid_limits(limits)) return fail<void>(PhysicsErrorCode::InvalidArgument,"Invalid physics limits.");
    if(!valid_params(params)) return fail<void>(PhysicsErrorCode::InvalidStepParameters,"Invalid integration parameters.");
    if(particles.size()>limits.max_particles) return fail<void>(PhysicsErrorCode::CapacityExceeded,"Particle limit exceeded.");
    for(const auto& p:particles)
        if(!valid_particle(p)) return fail<void>(PhysicsErrorCode::InvalidArgument,"Invalid particle.");
    return Result<void>::make_value();
}
Result<std::uint32_t> pair_capacity_count(std::size_t count,const PhysicsLimits& limits) {
    if(!valid_limits(limits)) return fail<std::uint32_t>(PhysicsErrorCode::InvalidArgument,"Invalid physics limits.");
    if(count>limits.max_particles) return fail<std::uint32_t>(PhysicsErrorCode::CapacityExceeded,"Body limit exceeded.");
    const auto n=static_cast<std::uint64_t>(count);
    const auto candidates=n<2?0u:n*(n-1u)/2u;
    if(candidates>limits.max_candidate_pairs) return fail<std::uint32_t>(PhysicsErrorCode::CapacityExceeded,"Broadphase comparison budget exceeded.");
    return Result<std::uint32_t>::make_value(static_cast<std::uint32_t>((std::min)(candidates,static_cast<std::uint64_t>(limits.max_output_pairs))));
}
Result<std::uint32_t> pair_capacity(const std::vector<Aabb3f>& bounds,const PhysicsLimits& limits) {
    const auto cap=pair_capacity_count(bounds.size(),limits);
    if(!cap) return cap;
    for(const auto& b:bounds)
        if(!valid_box(b)) return fail<std::uint32_t>(PhysicsErrorCode::InvalidArgument,"Invalid AABB.");
    return cap;
}
bool valid_integration_output(const std::vector<ParticleState>& original,const std::vector<ParticleState>& result) noexcept {
    if(original.size()!=result.size()) return false;
    for(std::size_t i=0;i<original.size();++i) {
        const auto& a=original[i]; const auto& b=result[i];
        if(!valid_particle(b) || a.inverse_mass!=b.inverse_mass || a.radius!=b.radius) return false;
        if(a.inverse_mass==0 && (!same_vec(a.position,b.position) || !same_vec(a.velocity,b.velocity))) return false;
    }
    return true;
}
bool validate_and_sort_pairs(const std::vector<Aabb3f>& boxes,std::vector<BroadPhasePair>& pairs,std::uint32_t cap) {
    if(pairs.size()>cap) return false;
    for(const auto p:pairs)
        if(p.body_a>=p.body_b || p.body_b>=boxes.size() || !overlap(boxes[p.body_a],boxes[p.body_b])) return false;
    std::sort(pairs.begin(),pairs.end(),ordered);
    if(std::adjacent_find(pairs.begin(),pairs.end())!=pairs.end()) return false;
    // A sorted, unique subset of valid pairs is not necessarily complete.
    // Count every actual overlap independently of the device output; equal
    // cardinality plus the checks above proves exact set equality. No second
    // O(pair_count) result allocation is needed. Reject as soon as one more
    // actual overlap exists than the device returned.
    std::size_t seen=0;
    const auto complete=visit_overlaps(boxes,[&](BroadPhasePair) {
        if(seen==pairs.size()) return false;
        ++seen;
        return true;
    });
    return complete!=VisitResult::Stopped && seen==pairs.size();
}
}
bool Vec3f::finite() const noexcept { return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(z); }

Result<void> integrate_particles_cpu_reference(std::vector<ParticleState>& particles,const IntegrationParams& params,
                                               const PhysicsLimits& limits) {
    const auto valid=validate_particles(particles,params,limits);
    if(!valid) return valid;
    try {
        auto next=particles;
        for(auto& p:next) {
            if(p.inverse_mass==0) continue;
            p.velocity.x=(p.velocity.x+params.gravity.x*params.dt_sec)*params.linear_damping;
            p.velocity.y=(p.velocity.y+params.gravity.y*params.dt_sec)*params.linear_damping;
            p.velocity.z=(p.velocity.z+params.gravity.z*params.dt_sec)*params.linear_damping;
            p.position.x+=p.velocity.x*params.dt_sec;
            p.position.y+=p.velocity.y*params.dt_sec;
            p.position.z+=p.velocity.z*params.dt_sec;
        }
        if(!valid_integration_output(particles,next)) return fail<void>(PhysicsErrorCode::InvalidOutput,"Integration produced invalid values.");
        particles.swap(next);
        return Result<void>::make_value();
    } catch(const std::bad_alloc&) { return fail<void>(PhysicsErrorCode::AllocationFailed,"Particle staging allocation failed."); }
}
Result<std::vector<BroadPhasePair>> broadphase_collide_cpu_reference(const std::vector<Aabb3f>& boxes,const PhysicsLimits& limits) {
    const auto cap=pair_capacity(boxes,limits);
    if(!cap) return Result<std::vector<BroadPhasePair>>::make_error(cap.error());
    try {
        std::vector<BroadPhasePair> pairs;
        const auto complete=visit_overlaps(boxes,[&](BroadPhasePair pair) {
            if(pairs.size()>=cap.value()) return false;
            pairs.push_back(pair);
            return true;
        });
        if(complete==VisitResult::Stopped)
            return fail<std::vector<BroadPhasePair>>(PhysicsErrorCode::CapacityExceeded,"Broadphase output limit exceeded.");
        if(complete==VisitResult::CompleteUnordered)
            std::sort(pairs.begin(),pairs.end(),ordered);
        return Result<std::vector<BroadPhasePair>>::make_value(std::move(pairs));
    } catch(const std::bad_alloc&) { return fail<std::vector<BroadPhasePair>>(PhysicsErrorCode::AllocationFailed,"Broadphase allocation failed."); }
}
Result<void> MtbxHipPhysicsAdapter::initialize(const AdapterConfig& cfg) {
    if(is_initialized()) return fail<void>(PhysicsErrorCode::InvalidState,"Shutdown before reinitialization.");
    if(!valid_config(cfg)) return fail<void>(PhysicsErrorCode::InvalidArgument,"Invalid adapter settings.");
    telemetry_={}; telemetry_.hip_sdk_compiled=sdk_compiled;
#if defined(MTB_HAS_HIP_RUNTIME)
    if(cfg.prefer_hip) {
        auto native=make_native_physics_executor(cfg,telemetry_);
        if(native) {
            device_=std::move(native).value(); config_=cfg; telemetry_.initialized=true;
            return Result<void>::make_value();
        }
        if(!cfg.allow_cpu_fallback) return Result<void>::make_error(native.error());
        telemetry_={}; telemetry_.hip_sdk_compiled=sdk_compiled;
    }
#endif
    if(!cfg.allow_cpu_fallback) return fail<void>(PhysicsErrorCode::HipUnavailable,"No permitted physics route.");
    config_=cfg; telemetry_.active_path=PhysicsExecutionPath::CpuReferenceFallback;
    telemetry_.device_name="CPU reference"; telemetry_.initialized=true;
    return Result<void>::make_value();
}
Result<void> MtbxHipPhysicsAdapter::initialize_simulated(const AdapterConfig& cfg,std::unique_ptr<PhysicsDeviceExecutor> device) {
    if(is_initialized()) return fail<void>(PhysicsErrorCode::InvalidState,"Shutdown before reinitialization.");
    if(!valid_config(cfg) || !device) return fail<void>(PhysicsErrorCode::InvalidArgument,"Invalid simulated route.");
    config_=cfg; telemetry_={}; telemetry_.hip_sdk_compiled=sdk_compiled; device_=std::move(device);
    telemetry_.active_path=PhysicsExecutionPath::SimulatedDevice;
    telemetry_.device_name="Simulated physics executor"; telemetry_.initialized=true;
    return Result<void>::make_value();
}
void MtbxHipPhysicsAdapter::shutdown() noexcept { device_.reset(); telemetry_={}; }
void MtbxHipPhysicsAdapter::record_success(PhysicsExecutionPath path,bool integration) noexcept {
    telemetry_.last_execution_path=path;
    if(integration) inc(telemetry_.integration_steps); else inc(telemetry_.broadphase_queries);
    if(path==PhysicsExecutionPath::CpuReferenceFallback) inc(telemetry_.cpu_fallback_steps);
    else if(path==PhysicsExecutionPath::SimulatedDevice) inc(telemetry_.simulated_operations);
    else if(path==PhysicsExecutionPath::HipGfx1150 || path==PhysicsExecutionPath::HipGenericAmd) inc(telemetry_.hip_operations);
}
Result<void> MtbxHipPhysicsAdapter::step_particles(std::vector<ParticleState>& particles,const IntegrationParams& params) {
    if(!is_initialized()) return fail<void>(PhysicsErrorCode::InvalidState,"Adapter not initialized.");
    telemetry_.last_execution_path=PhysicsExecutionPath::None;
    const auto valid=validate_particles(particles,params,config_.limits);
    if(!valid) return valid;
    if(particles.empty()) return Result<void>::make_value();
    if(device_) {
        try {
            auto candidate=device_->integrate(particles,params);
            if(candidate && valid_integration_output(particles,candidate.value())) {
                particles.swap(candidate.value()); record_success(telemetry_.active_path,true); return Result<void>::make_value();
            }
            inc(telemetry_.device_failures);
            if(!config_.allow_cpu_fallback)
                return candidate?fail<void>(PhysicsErrorCode::InvalidOutput,"Invalid device particle output."):
                    Result<void>::make_error(candidate.error());
        } catch(...) {
            inc(telemetry_.device_failures);
            if(!config_.allow_cpu_fallback) return fail<void>(PhysicsErrorCode::DeviceFailure,"Device integration threw.");
        }
    }
    auto r=integrate_particles_cpu_reference(particles,params,config_.limits);
    if(r) record_success(PhysicsExecutionPath::CpuReferenceFallback,true);
    return r;
}
Result<std::vector<BroadPhasePair>> MtbxHipPhysicsAdapter::detect_broadphase_pairs(const std::vector<Aabb3f>& bounds) {
    using R=Result<std::vector<BroadPhasePair>>;
    if(!is_initialized()) return fail<std::vector<BroadPhasePair>>(PhysicsErrorCode::InvalidState,"Adapter not initialized.");
    telemetry_.last_execution_path=PhysicsExecutionPath::None;
    const auto cap=pair_capacity(bounds,config_.limits);
    if(!cap) return R::make_error(cap.error());
    if(bounds.size()<2) return R::make_value({});
    if(device_) {
        try {
            auto candidate=device_->broadphase(bounds,cap.value());
            if(candidate && validate_and_sort_pairs(bounds,candidate.value(),cap.value())) {
                record_success(telemetry_.active_path,false); return candidate;
            }
            inc(telemetry_.device_failures);
            if(!config_.allow_cpu_fallback)
                return candidate?fail<std::vector<BroadPhasePair>>(PhysicsErrorCode::InvalidOutput,"Invalid device pair output."):
                    R::make_error(candidate.error());
        } catch(...) {
            inc(telemetry_.device_failures);
            if(!config_.allow_cpu_fallback) return fail<std::vector<BroadPhasePair>>(PhysicsErrorCode::DeviceFailure,"Device broadphase threw.");
        }
    }
    auto r=broadphase_collide_cpu_reference(bounds,config_.limits);
    if(r) record_success(PhysicsExecutionPath::CpuReferenceFallback,false);
    return r;
}
Result<PhysicsFrameStepReport> MtbxHipPhysicsAdapter::step_frame(
        std::vector<ParticleState>& particles,const IntegrationParams& params,
        std::vector<BroadPhasePair>& pairs) {
    using R=Result<PhysicsFrameStepReport>;
    if(!is_initialized()) return fail<PhysicsFrameStepReport>(PhysicsErrorCode::InvalidState,"Adapter not initialized.");
    telemetry_.last_execution_path=PhysicsExecutionPath::None;
    const auto valid=validate_particles(particles,params,config_.limits);
    if(!valid) return R::make_error(valid.error());
    // Bound quadratic work before allocation or any integration dispatch.
    const auto cap=pair_capacity_count(particles.size(),config_.limits);
    if(!cap) return R::make_error(cap.error());
    if(particles.empty()) { pairs.clear(); return R::make_value({}); }

    bool integrated=false;
    const auto rollback=[&]() noexcept {
        telemetry_.last_execution_path=PhysicsExecutionPath::None;
        if(integrated) {
            inc(telemetry_.rolled_back_frame_steps);
            integrated=false;
        }
    };
    try {
        auto next=particles;
        std::vector<Aabb3f> bounds(next.size());
        const auto advanced=step_particles(next,params);
        if(!advanced) return R::make_error(advanced.error());
        integrated=true;
        const auto integration_path=telemetry_.last_execution_path;
        for(std::size_t i=0;i<next.size();++i) {
            const auto& p=next[i];
            // Promote arithmetic before narrowing and reject out-of-range
            // endpoints. In particular, avoid float overflow from a finite
            // center plus a finite (but very large) radius.
            constexpr auto limit=static_cast<double>((std::numeric_limits<float>::max)());
            const auto endpoint=[&](float center,bool upper,float& value) noexcept {
                const auto r=static_cast<double>(p.radius);
                const auto x=static_cast<double>(center)+(upper?r:-r);
                if(!std::isfinite(x) || x < -limit || x > limit) return false;
                // Round outward when nearest rounding reduces a bound;
                // this preserves conservative discrete sphere coverage.
                auto rounded=static_cast<float>(x);
                // A tiny positive radius can also disappear in double
                // addition at a very large center. Expand in that case.
                const bool lost_radius=r>0 && x==static_cast<double>(center);
                const bool lost_outward_center=x==(upper?r:-r) && (upper?center>0:center<0);
                if(upper && (static_cast<double>(rounded)<x || lost_radius || lost_outward_center))
                    rounded=std::nextafter(rounded,(std::numeric_limits<float>::infinity)());
                if(!upper && (static_cast<double>(rounded)>x || lost_radius || lost_outward_center))
                    rounded=std::nextafter(rounded,-(std::numeric_limits<float>::infinity)());
                if(!std::isfinite(rounded)) return false;
                value=rounded;
                return true;
            };
            auto& b=bounds[i];
            if(!endpoint(p.position.x,false,b.min_pt.x) || !endpoint(p.position.y,false,b.min_pt.y) ||
               !endpoint(p.position.z,false,b.min_pt.z) || !endpoint(p.position.x,true,b.max_pt.x) ||
               !endpoint(p.position.y,true,b.max_pt.y) || !endpoint(p.position.z,true,b.max_pt.z)) {
                rollback();
                return fail<PhysicsFrameStepReport>(PhysicsErrorCode::InvalidOutput,"Post-step particle bounds exceed finite float range.");
            }
        }
        auto candidate=detect_broadphase_pairs(bounds);
        if(!candidate) {
            rollback();
            return R::make_error(candidate.error());
        }
        const auto broadphase_path=telemetry_.last_execution_path;
        // Both standard-allocator vector swaps are nonthrowing. Serialize
        // access at the owning simulation boundary, as for the adapter.
        auto report=R::make_value({integration_path,broadphase_path});
        particles.swap(next);
        pairs.swap(candidate.value());
        inc(telemetry_.committed_frame_steps);
        return report;
    } catch(const std::bad_alloc&) {
        rollback();
        return fail<PhysicsFrameStepReport>(PhysicsErrorCode::AllocationFailed,"Frame staging allocation failed.");
    } catch(const std::length_error&) {
        rollback();
        return fail<PhysicsFrameStepReport>(PhysicsErrorCode::AllocationFailed,"Frame staging size exceeded.");
    }
}
} // namespace mtb::physics::hip_adapter
