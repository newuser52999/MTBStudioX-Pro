#pragma once
// © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Bounded CPU contact projection for a single common time window.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace mtb::geometry::contact {
using Vector = std::array<double, 3>;
inline constexpr std::size_t max_contacts = 16;
inline constexpr double max_component = 1e6;
inline constexpr double tolerance = 1e-8;
struct Constraint {
    Vector normal{};
    Vector surface_displacement{};
    std::uint64_t feature_id{};
};
enum class Status { Resolved, Blocked, Infeasible, InvalidInput, NumericalUncertainty, CapacityExceeded };
struct Result {
    Status status = Status::InvalidInput;
    Vector displacement{};
    std::size_t active_count{};
    double maximum_violation{};
    [[nodiscard]] bool usable() const noexcept {
        return status == Status::Resolved || status == Status::Blocked;
    }
};
namespace detail {
inline double dot(const Vector& a, const Vector& b) noexcept {
    return (a[0]*b[0]+a[1]*b[1])+a[2]*b[2];
}
inline bool bounded(const Vector& a) noexcept {
    for (double x : a) if (!std::isfinite(x) || std::abs(x)>max_component) return false;
    return true;
}
struct Plane { Vector n{}; double b{}; std::uint64_t id{}; };
using Planes = std::array<Plane,max_contacts>;
using Indices = std::array<std::size_t,4>;
// Small fixed Gaussian elimination. Near-singular systems are not trusted.
inline bool solve(std::array<std::array<double,5>,4>& a, std::size_t k,
                  std::array<double,4>& x) noexcept {
    for (std::size_t i=0;i<k;++i) {
        std::size_t p=i;
        for (std::size_t j=i+1;j<k;++j)
            if (std::abs(a[j][i])>std::abs(a[p][i])) p=j;
        if (std::abs(a[p][i])<1e-12) return false;
        std::swap(a[p],a[i]);
        const double pivot=a[i][i];
        for (std::size_t c=i;c<=k;++c) a[i][c]/=pivot;
        for (std::size_t r=0;r<k;++r) if (r!=i) {
            const double f=a[r][i];
            for (std::size_t c=i;c<=k;++c) a[r][c]-=f*a[i][c];
        }
    }
    for (std::size_t i=0;i<k;++i) { x[i]=a[i][k]; if (!std::isfinite(x[i])) return false; }
    return true;
}
inline bool candidate(const Planes& p, std::size_t count, const Vector& desired,
                      const Indices& ids, std::size_t k, Result& out) noexcept {
    std::array<std::array<double,5>,4> a{};
    std::array<double,4> lambda{};
    for (std::size_t i=0;i<k;++i) {
        for (std::size_t j=0;j<k;++j) a[i][j]=dot(p[ids[i]].n,p[ids[j]].n);
        a[i][k]=p[ids[i]].b-dot(p[ids[i]].n,desired);
    }
    if (k && !solve(a,k,lambda)) return false;
    Vector d=desired;
    for (std::size_t i=0;i<k;++i) {
        if (lambda[i]<0.0 || lambda[i]>4*max_component) return false;
        for (std::size_t j=0;j<3;++j) d[j]+=lambda[i]*p[ids[i]].n[j];
    }
    if (!bounded(d)) return false;
    double violation=0;
    for (std::size_t i=0;i<count;++i) {
        const double gap=dot(p[i].n,d)-p[i].b;
        if (gap < -tolerance) return false;
        if (-gap>violation) violation=-gap;
    }
    // KKT complementarity for the chosen active subset.
    for (std::size_t i=0;i<k;++i)
        if (std::abs(dot(p[ids[i]].n,d)-p[ids[i]].b)>tolerance) return false;
    out={Status::Resolved,d,k,violation};
    if (k && dot(d,d)<=tolerance*tolerance) out.status=Status::Blocked;
    return true;
}
// Positive multipliers certify infeasibility within |d_j| <= max_component.
// Residual and a deliberately generous rounding margin prevent treating an
// ill-conditioned failed solve as a crushing diagnosis.
inline bool certificate(const Planes& p,const Indices& ids,std::size_t k) noexcept {
    std::array<std::array<double,5>,4> a{};
    std::array<double,4> w{};
    for (std::size_t i=0;i<k;++i) {
        for (std::size_t j=0;j<k;++j) a[i][j]=1+dot(p[ids[i]].n,p[ids[j]].n);
        a[i][k]=1;
    }
    if (!solve(a,k,w)) return false;
    Vector residual{};
    double rhs=0,sum=0;
    for (std::size_t i=0;i<k;++i) {
        if (w[i]<0 || w[i]>2) return false;
        sum+=w[i]; rhs+=w[i]*p[ids[i]].b;
        for (std::size_t j=0;j<3;++j) residual[j]+=w[i]*p[ids[i]].n[j];
    }
    if (sum<0.5 || sum>2) return false;
    const double limit=max_component*(std::abs(residual[0])+std::abs(residual[1])+std::abs(residual[2]));
    return rhs>limit+1e-6;
}
} // namespace detail

// IDs must uniquely identify contacts within the same time window. Normals
// point from the surface toward the capsule. All motion is world displacement,
// not velocity. Caller may commit only usable() results and must re-sweep.
[[nodiscard]] inline Result project(const Vector& desired,
                                     std::span<const Constraint> contacts) noexcept {
    using namespace detail;
    if (contacts.size()>max_contacts) return {Status::CapacityExceeded};
    if (!bounded(desired)) return {};
    Planes p{};
    std::size_t count=0;
    for (const auto& c:contacts) {
        if (!bounded(c.normal)||!bounded(c.surface_displacement)) return {};
        const double len=std::sqrt(dot(c.normal,c.normal));
        if (len<1e-12 || !std::isfinite(len)) return {};
        Plane v{{c.normal[0]/len,c.normal[1]/len,c.normal[2]/len},0,c.feature_id};
        v.b=dot(v.n,c.surface_displacement);
        // Insertion sort is fixed-storage and deterministic.
        std::size_t pos=count;
        while (pos && p[pos-1].id>v.id) { p[pos]=p[pos-1]; --pos; }
        if (pos && p[pos-1].id==v.id) return {};
        p[pos]=v; ++count;
    }
    Result out{};
    if (candidate(p,count,desired,{},0,out)) return out;
    for (std::size_t i=0;i<count;++i)
        if (candidate(p,count,desired,{i},1,out)) return out;
    for (std::size_t i=0;i<count;++i) for (std::size_t j=i+1;j<count;++j)
        if (candidate(p,count,desired,{i,j},2,out)) return out;
    for (std::size_t i=0;i<count;++i) for (std::size_t j=i+1;j<count;++j)
        for (std::size_t k=j+1;k<count;++k)
            if (candidate(p,count,desired,{i,j,k},3,out)) return out;
    for (std::size_t i=0;i<count;++i) for (std::size_t j=i+1;j<count;++j) {
        if (certificate(p,{i,j},2)) return {Status::Infeasible};
        for (std::size_t k=j+1;k<count;++k) {
            if (certificate(p,{i,j,k},3)) return {Status::Infeasible};
            for (std::size_t l=k+1;l<count;++l)
                if (certificate(p,{i,j,k,l},4)) return {Status::Infeasible};
        }
    }
    return {Status::NumericalUncertainty};
}
} // namespace mtb::geometry::contact
