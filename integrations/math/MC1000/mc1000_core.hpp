#pragma once
// Copyright (c) 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// MC1000 Mathematical Intelligence Core — compact, deterministic CPU foundation.
// C++17-compatible header-only primitives. No allocation, model weights, CUDA or I/O.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace mtb::math::mc1000 {

enum class Status : unsigned char {
    Ok, InvalidInput, Degenerate, Overflow, NotPositiveDefinite, Singular
};

enum class Domain : unsigned char {
    LinearAlgebra, NonlinearSolvers, Optimization, DifferentialEquations,
    Geometry, ProbabilityStatistics, Physics, Rendering, Image, Video,
    Audio, ProceduralGeneration
};

enum class Maturity : unsigned char { Catalogued, Prototype, Verified, Integrated };

struct DomainDescriptor {
    Domain domain;
    const char* name;
    Maturity maturity;
};

// These are the twelve planned shared domains, not twelve claims of completed solvers.
// Maturity advances only when a domain has independent tests and integration evidence.
inline constexpr std::array<DomainDescriptor, 12> domains{{
    {Domain::LinearAlgebra, "linear-algebra", Maturity::Catalogued},
    {Domain::NonlinearSolvers, "nonlinear-solvers", Maturity::Catalogued},
    {Domain::Optimization, "optimization", Maturity::Catalogued},
    {Domain::DifferentialEquations, "differential-equations", Maturity::Catalogued},
    {Domain::Geometry, "geometry", Maturity::Catalogued},
    {Domain::ProbabilityStatistics, "probability-statistics", Maturity::Catalogued},
    {Domain::Physics, "physics", Maturity::Catalogued},
    {Domain::Rendering, "rendering", Maturity::Catalogued},
    {Domain::Image, "image", Maturity::Catalogued},
    {Domain::Video, "video", Maturity::Catalogued},
    {Domain::Audio, "audio", Maturity::Catalogued},
    {Domain::ProceduralGeneration, "procedural-generation", Maturity::Catalogued}
}};

struct Vec3 { double x=0.0, y=0.0, z=0.0; };
struct Mat3 { double m[3][3]{}; };
struct ScalarResult { Status status=Status::InvalidInput; double value=0.0; };
struct Vec3Result { Status status=Status::InvalidInput; Vec3 value{}; };

inline bool finite(double x) noexcept { return std::isfinite(x); }

inline ScalarResult divide(double numerator, double denominator) noexcept {
    if (!finite(numerator) || !finite(denominator)) return {Status::InvalidInput, 0.0};
    if (denominator == 0.0) return {Status::Degenerate, 0.0};
    const double value = numerator / denominator;
    if (!finite(value)) return {Status::Overflow, 0.0};
    return {Status::Ok, value};
}

// HM / High Math Advanced Algorithms. Use binary64 even on platforms
// where long double has no more precision than double.
namespace hm_aml {
// FastTwoSum with the larger operand first. Requires a finite rounded sum.
inline double sum_error(double x,double y,double sum) noexcept {
    return std::abs(x)>=std::abs(y) ? (x-sum)+y : (y-sum)+x;
}

inline double difference_of_products(double a,double b,double c,double d) noexcept {
    const double cd=c*d;
    return std::fma(a,b,-cd)+std::fma(-c,d,cd);
}

// Retain product and addition residuals. Keep this operation order in
// the OpenCL kernel. Inputs must be finite. This is compensated binary64.
inline double dot3(Vec3 a,Vec3 b) noexcept {
    const double x=a.x*b.x, y=a.y*b.y, z=a.z*b.z;
    if (!finite(x)||!finite(y)||!finite(z))
        return std::fma(a.x,b.x,std::fma(a.y,b.y,z));
    double second=y, last=z;
    double pair=x+second;
    if (!finite(pair)) {
        // A third term of the opposite sign can keep the result finite.
        second=z;
        last=y;
        pair=x+second;
        if (!finite(pair)) return pair;
    }
    const double total=pair+last;
    if (!finite(total)) return total;
    const double products=(std::fma(a.x,b.x,-x)+std::fma(a.y,b.y,-y))+std::fma(a.z,b.z,-z);
    const double additions=sum_error(x,second,pair)+sum_error(pair,last,total);
    return total+(products+additions);
}
} // namespace hm_aml

inline ScalarResult dot(Vec3 a, Vec3 b) noexcept {
    const double v[] = {a.x,a.y,a.z,b.x,b.y,b.z};
    for (double x : v) if (!finite(x)) return {Status::InvalidInput, 0.0};
    const double value = hm_aml::dot3(a,b);
    if (!finite(value)) return {Status::Overflow, 0.0};
    return {Status::Ok,value};
}

inline ScalarResult norm(Vec3 v) noexcept {
    if (!finite(v.x)||!finite(v.y)||!finite(v.z)) return {Status::InvalidInput,0.0};
    const double value=std::hypot(std::hypot(v.x,v.y),v.z);
    if (!finite(value)) return {Status::Overflow,0.0};
    return {Status::Ok,value};
}

inline Vec3Result normalize(Vec3 v, double minimum_norm=0.0) noexcept {
    if (!finite(minimum_norm)||minimum_norm<0.0||
        !finite(v.x)||!finite(v.y)||!finite(v.z)) return {Status::InvalidInput,{}};
    // Near the limits, the length can round to a subnormal or exceed DBL_MAX
    // even though the direction is representable. Compare in scaled units.
    const double scale=(std::max)({std::abs(v.x),std::abs(v.y),std::abs(v.z)});
    if (scale==0.0) return {Status::Degenerate,{}};
    if (scale<std::numeric_limits<double>::min() ||
        scale>std::numeric_limits<double>::max()/2.0) {
        v={v.x/scale,v.y/scale,v.z/scale};
        // The scaled length lies in [1,sqrt(3)]. Bound the ratio before division.
        if (minimum_norm<scale) minimum_norm=0.0;
        else {
            if (minimum_norm-scale>=scale) return {Status::Degenerate,{}};
            minimum_norm/=scale;
        }
    }
    const double length=std::hypot(std::hypot(v.x,v.y),v.z);
    if (!(length>minimum_norm)) return {Status::Degenerate,{}};
    const Vec3 result{v.x/length,v.y/length,v.z/length};
    if (!finite(result.x)||!finite(result.y)||!finite(result.z)) return {Status::Overflow,{}};
    return {Status::Ok,result};
}

// Neumaier compensated summation. The caller owns the input range.
template <class Iterator>
ScalarResult compensated_sum(Iterator first, Iterator last) noexcept {
    double sum=0.0, correction=0.0;
    for (; first!=last; ++first) {
        const double x=static_cast<double>(*first);
        if (!finite(x)) return {Status::InvalidInput,0.0};
        const double next=sum+x;
        if (!finite(next)) return {Status::Overflow,0.0};
        correction+=hm_aml::sum_error(sum,x,next);
        if (!finite(correction)) return {Status::Overflow,0.0};
        sum=next;
    }
    const double value=sum+correction;
    if (!finite(value)) return {Status::Overflow,0.0};
    return {Status::Ok,value};
}

inline ScalarResult lerp(double a,double b,double t) noexcept {
    if (!finite(a)||!finite(b)||!finite(t)) return {Status::InvalidInput,0.0};
    if (t==0.0) return {Status::Ok,a};
    if (t==1.0) return {Status::Ok,b};
    // With opposite signs b-a may overflow even for a finite midpoint.
    const bool opposite=(a<0.0 && b>0.0) || (a>0.0 && b<0.0);
    const double value=opposite ? std::fma(t,b,std::fma(-t,a,a)) : std::fma(t,b-a,a);
    if (!finite(value)) return {Status::Overflow,0.0};
    return {Status::Ok,value};
}

// Solve A*x=b for symmetric positive-definite 3x3 A using Cholesky.
// Rejects asymmetry rather than silently averaging inconsistent matrix entries.
inline Vec3Result solve_spd3(const Mat3& a, Vec3 b, double symmetry_tolerance=1e-12) noexcept {
    for (const auto& row : a.m) for (double x : row)
        if (!finite(x)) return {Status::InvalidInput,{}};
    if (!finite(b.x)||!finite(b.y)||!finite(b.z)||
        !finite(symmetry_tolerance)||symmetry_tolerance<0.0)
        return {Status::InvalidInput,{}};
    for (std::size_t i=0;i<3;++i) for (std::size_t j=i+1;j<3;++j) {
        const double scale=(std::max)(1.0,(std::max)(std::abs(a.m[i][j]),std::abs(a.m[j][i])));
        if (std::abs(a.m[i][j]-a.m[j][i])>symmetry_tolerance*scale)
            return {Status::InvalidInput,{}};
    }
    const double l00sq=a.m[0][0];
    if (!(l00sq>0.0)) return {Status::NotPositiveDefinite,{}};
    const double l00=std::sqrt(l00sq);
    const double l10=a.m[1][0]/l00, l20=a.m[2][0]/l00;
    const double l11sq=std::fma(-l10,l10,a.m[1][1]);
    if (!(l11sq>0.0)||!finite(l11sq)) return {Status::NotPositiveDefinite,{}};
    const double l11=std::sqrt(l11sq);
    const double l21=(a.m[2][1]-l20*l10)/l11;
    const double l22sq=std::fma(-l21,l21,std::fma(-l20,l20,a.m[2][2]));
    if (!(l22sq>0.0)||!finite(l22sq)) return {Status::NotPositiveDefinite,{}};
    const double l22=std::sqrt(l22sq);
    const double y0=b.x/l00;
    const double y1=(b.y-l10*y0)/l11;
    const double y2=(b.z-l20*y0-l21*y1)/l22;
    const double x2=y2/l22;
    const double x1=(y1-l21*x2)/l11;
    const double x0=(y0-l10*x1-l20*x2)/l00;
    const Vec3 result{x0,x1,x2};
    if (!finite(x0)||!finite(x1)||!finite(x2)) return {Status::Overflow,{}};
    return {Status::Ok,result};
}

} // namespace mtb::math::mc1000
