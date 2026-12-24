#pragma once
// MTBStudioX Pro: original, engine-independent gameplay and rendering formulas.
// Units are SI (metres, seconds, radians). Inputs that make no sense return
// false or a safe value instead of producing NaN.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace mtb::formulas {

inline constexpr double pi = 3.14159265358979323846;

struct Vec3 { double x = 0, y = 0, z = 0; };
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// ---- Movement ---------------------------------------------------------------

struct Jump { double gravity = 0, speed = 0; };
// Designer inputs (apex height, time to apex) -> physics values.
inline Jump jump_from_apex(double height, double time_to_apex) {
    if (!(height > 0) || !(time_to_apex > 0)) return {};
    return {2 * height / (time_to_apex * time_to_apex), 2 * height / time_to_apex};
}

// Frame-rate independent smoothing toward a target.
inline double damp(double current, double target, double rate, double dt) {
    if (!(rate > 0) || !(dt > 0)) return current;
    return target + (current - target) * std::exp(-rate * dt);
}

// Exact critically damped spring (cameras, UI, aim sway). omega in rad/s.
struct Spring { double position = 0, velocity = 0; };
inline void spring_step(Spring& s, double target, double omega, double dt) {
    if (!(omega > 0) || !(dt > 0)) return;
    const double x = s.position - target, v = s.velocity;
    const double decay = std::exp(-omega * dt), k = v + omega * x;
    s.position = target + (x + k * dt) * decay;
    s.velocity = (v - omega * k * dt) * decay;
}

// Earliest time a shot of the given speed can meet a constant-velocity target.
inline bool intercept_time(Vec3 to_target, Vec3 target_velocity, double shot_speed, double& t) {
    if (!(shot_speed > 0)) return false;
    const double a = dot(target_velocity, target_velocity) - shot_speed * shot_speed;
    const double b = 2 * dot(to_target, target_velocity);
    const double c = dot(to_target, to_target);
    if (c == 0) { t = 0; return true; }
    if (std::abs(a) < 1e-12) {
        if (!(b < 0)) return false;
        t = -c / b;
        return true;
    }
    const double disc = b * b - 4 * a * c;
    if (disc < 0) return false;
    const double root = std::sqrt(disc);
    double lo = (-b - root) / (2 * a), hi = (-b + root) / (2 * a);
    if (lo > hi) std::swap(lo, hi);
    if (hi < 0) return false;
    t = lo >= 0 ? lo : hi;
    return true;
}

// Pacejka "magic formula" tyre force. slip is slip angle (rad) or slip ratio.
inline double tyre_force(double slip, double load, double B = 10, double C = 1.9, double D = 1.0, double E = 0.97) {
    const double bx = B * slip;
    return load * D * std::sin(C * std::atan(bx - E * (bx - std::atan(bx))));
}

// Impulse magnitude for a collision. closing = dot(va - vb, normal from b to a).
inline double collision_impulse(double closing, double inv_mass_a, double inv_mass_b, double restitution) {
    const double total = inv_mass_a + inv_mass_b;
    if (!(total > 0) || closing >= 0) return 0;
    return -(1 + std::clamp(restitution, 0.0, 1.0)) * closing / total;
}

// Two-bone IK (arm, leg). elbow is the interior angle; pi means straight.
struct TwoBone { double shoulder_offset = 0, elbow = 0; };
inline bool two_bone_ik(double upper, double lower, double target_distance, TwoBone& out) {
    if (!(upper > 0) || !(lower > 0) || !std::isfinite(target_distance)) return false;
    const double d = std::clamp(target_distance, std::max(std::abs(upper - lower), 1e-9), upper + lower);
    out.shoulder_offset = std::acos(std::clamp((upper * upper + d * d - lower * lower) / (2 * upper * d), -1.0, 1.0));
    out.elbow = std::acos(std::clamp((upper * upper + lower * lower - d * d) / (2 * upper * lower), -1.0, 1.0));
    return true;
}

// ---- Ray tracing and path tracing -------------------------------------------

// Slab test against an axis-aligned box.
inline bool ray_box(Vec3 origin, Vec3 direction, Vec3 lo, Vec3 hi, double& t_enter) {
    double near_t = 0, far_t = std::numeric_limits<double>::max();
    const double o[3] = {origin.x, origin.y, origin.z}, d[3] = {direction.x, direction.y, direction.z};
    const double a[3] = {lo.x, lo.y, lo.z}, b[3] = {hi.x, hi.y, hi.z};
    for (int i = 0; i < 3; ++i) {
        if (d[i] == 0) {
            if (o[i] < a[i] || o[i] > b[i]) return false;
            continue;
        }
        double t0 = (a[i] - o[i]) / d[i], t1 = (b[i] - o[i]) / d[i];
        if (t0 > t1) std::swap(t0, t1);
        near_t = std::max(near_t, t0);
        far_t = std::min(far_t, t1);
        if (near_t > far_t) return false;
    }
    t_enter = near_t;
    return true;
}

// Moller-Trumbore ray/triangle, double sided.
inline bool ray_triangle(Vec3 origin, Vec3 direction, Vec3 v0, Vec3 v1, Vec3 v2, double& t, double& u, double& v) {
    const Vec3 e1 = v1 - v0, e2 = v2 - v0, p = cross(direction, e2);
    const double det = dot(e1, p);
    if (std::abs(det) < 1e-12) return false;
    const double inv = 1 / det;
    const Vec3 s = origin - v0, q = cross(s, e1);
    u = dot(s, p) * inv;
    v = dot(direction, q) * inv;
    t = dot(e2, q) * inv;
    return u >= 0 && v >= 0 && u + v <= 1 && t > 0;
}

inline double fresnel_schlick(double cos_theta, double f0) {
    const double m = 1 - std::clamp(cos_theta, 0.0, 1.0);
    return f0 + (1 - f0) * m * m * m * m * m;
}

// GGX (Trowbridge-Reitz) normal distribution. alpha = roughness squared.
inline double ggx_distribution(double n_dot_h, double alpha) {
    if (n_dot_h <= 0) return 0;
    const double a2 = std::max(alpha * alpha, 1e-8);
    const double k = n_dot_h * n_dot_h * (a2 - 1) + 1;
    return a2 / (pi * k * k);
}

// Multiple importance sampling weight for strategy a (power heuristic).
inline double power_heuristic(double pdf_a, double pdf_b) {
    const double a = pdf_a * pdf_a, b = pdf_b * pdf_b;
    return a + b > 0 ? a / (a + b) : 0;
}

// Weighted reservoir sampling, the selection step used by ReSTIR.
struct Reservoir {
    std::uint32_t sample = 0, count = 0;
    double weight_sum = 0;
    void add(std::uint32_t candidate, double weight, double random01) {
        ++count;
        if (!(weight > 0)) return;
        weight_sum += weight;
        if (random01 * weight_sum < weight) sample = candidate;
    }
};

// ---- Stage generation -------------------------------------------------------

inline double lattice_value(std::int32_t x, std::int32_t y, std::uint32_t seed) {
    std::uint32_t h = seed ^ (static_cast<std::uint32_t>(x) * 0x8da6b343u) ^ (static_cast<std::uint32_t>(y) * 0xd8163841u);
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    return h / 4294967295.0;
}

// Deterministic 2D value noise in [0, 1].
inline double value_noise(double x, double y, std::uint32_t seed) {
    if (!(std::abs(x) < 1e9) || !(std::abs(y) < 1e9)) return 0;
    const double fx = std::floor(x), fy = std::floor(y);
    const auto ix = static_cast<std::int32_t>(fx), iy = static_cast<std::int32_t>(fy);
    double u = x - fx, v = y - fy;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    const double a = lattice_value(ix, iy, seed), b = lattice_value(ix + 1, iy, seed);
    const double c = lattice_value(ix, iy + 1, seed), d = lattice_value(ix + 1, iy + 1, seed);
    return (a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v;
}

// Fractal sum of noise octaves for terrain height, in [0, 1].
inline double fbm(double x, double y, std::uint32_t seed, unsigned octaves = 5) {
    double sum = 0, range = 0, amplitude = 1, frequency = 1;
    for (unsigned i = 0; i < std::min(octaves, 16u); ++i) {
        sum += amplitude * value_noise(x * frequency, y * frequency, seed + i);
        range += amplitude;
        amplitude *= 0.5;
        frequency *= 2;
    }
    return range > 0 ? sum / range : 0;
}

} // namespace mtb::formulas
