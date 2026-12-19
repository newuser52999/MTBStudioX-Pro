#pragma once
// MTB LSR CPU reference: materials and light sampling (path-tracing
// functional components "PBR materials", "Global illumination and MIS",
// and the dielectric part of "glass, water and refraction").
// Original code; no third-party source.
//
// Conventions: shading-space vectors, normal = +z; wo and wi both point away
// from the surface. `ior` is the material's index relative to the medium on
// the side the geometric normal points to (outside).
//
// Guarantees, each covered by Tests/lsr_path_bsdf_test.cpp:
// - Dielectric Fresnel is exact (not Schlick), handles entering and exiting
//   by the sign of cos, and returns 1 under total internal reflection.
// - refract() refuses TIR instead of returning a NaN direction, and is its
//   own inverse across the interface.
// - Refracted radiance is scaled by (eta_wo / eta_wi)^2 (radiance, not
//   importance, transport).
// - GGX uses the height-correlated Smith G2 and visible-normal sampling;
//   the metallic/roughness material never reflects more energy than it
//   receives (white-furnace test) and is reciprocal.
// - pdf() equals the density sample() actually draws from, including the
//   lobe-selection probability, so MIS weights are correct.
// - power_heuristic() weights for one direction sum to 1.
#include "lsr_path_reference.hpp"
#include <algorithm>
#include <cmath>

namespace mtb::lsr {

inline constexpr double kPi = 3.14159265358979323846;

struct Frame {
 Vec3 t, b, n;
 explicit Frame(Vec3 normal) : n(unit(normal)) {
  // Duff et al. 2017 branchless orthonormal basis.
  double s = std::copysign(1.0, n.z), a = -1.0 / (s + n.z), c = n.x * n.y * a;
  t = {1 + s * n.x * n.x * a, s * c, -s * n.x};
  b = {c, s + n.y * n.y * a, -n.y};
 }
 [[nodiscard]] Vec3 to_local(Vec3 v) const { return {dot(v, t), dot(v, b), dot(v, n)}; }
 [[nodiscard]] Vec3 to_world(Vec3 v) const { return t * v.x + b * v.y + n * v.z; }
};

inline Vec3 reflect_z(Vec3 w) { return {-w.x, -w.y, w.z}; }
inline Vec3 reflect(Vec3 w, Vec3 h) { return h * (2 * dot(w, h)) - w; }
inline double luminance(Vec3 c) { return 0.2126 * c.x + 0.7152 * c.y + 0.0722 * c.z; }
inline double max_component(Vec3 c) { return (std::max)({c.x, c.y, c.z}); }

// ---------------------------------------------------------------- dielectric

// Unpolarised Fresnel reflectance. cos_i > 0: arriving from outside
// (eta = ior); cos_i < 0: arriving from inside (eta = 1/ior).
inline double fresnel_dielectric(double cos_i, double ior) {
 if (!(ior > 0)) return 1.0;
 double eta = ior;
 if (cos_i < 0) { eta = 1.0 / ior; cos_i = -cos_i; }
 cos_i = (std::min)(cos_i, 1.0);
 double sin2_t = (1 - cos_i * cos_i) / (eta * eta);
 if (sin2_t >= 1) return 1.0;  // total internal reflection
 double cos_t = std::sqrt(1 - sin2_t);
 double rs = (cos_i - eta * cos_t) / (cos_i + eta * cos_t);
 double rp = (eta * cos_i - cos_t) / (eta * cos_i + cos_t);
 return 0.5 * (rs * rs + rp * rp);
}

// Transmitted direction for wo (pointing away from the surface on its own
// side). Returns false under total internal reflection.
inline bool refract(Vec3 wo, double ior, Vec3& wt, double& eta_rel) {
 double cos_o = wo.z, eta = ior, nz = 1;
 if (cos_o < 0) { eta = 1.0 / ior; cos_o = -cos_o; nz = -1; }
 double sin2_t = (1 - cos_o * cos_o) / (eta * eta);
 if (sin2_t >= 1) return false;
 double cos_t = std::sqrt(1 - sin2_t);
 Vec3 n{0, 0, nz};
 wt = wo * (-1.0 / eta) + n * (cos_o / eta - cos_t);
 eta_rel = eta;
 return true;
}

struct DeltaSample {
 Vec3 wi;
 double weight = 0;  // f * |cos| / pdf, scalar for a clear dielectric
 bool transmitted = false;
 bool total_internal_reflection = false;
};

inline DeltaSample sample_dielectric(Vec3 wo, double ior, double u) {
 double f = fresnel_dielectric(wo.z, ior);
 DeltaSample s;
 if (f >= 1.0) { s.wi = reflect_z(wo); s.weight = 1; s.total_internal_reflection = true; return s; }
 if (u < f) { s.wi = reflect_z(wo); s.weight = 1; return s; }
 Vec3 wt; double eta = 1;
 if (!refract(wo, ior, wt, eta)) { s.wi = reflect_z(wo); s.weight = 1; s.total_internal_reflection = true; return s; }
 s.wi = wt; s.transmitted = true; s.weight = 1.0 / (eta * eta);
 return s;
}

// ---------------------------------------------------------------------- GGX

inline double ggx_d(Vec3 h, double alpha) {
 if (h.z <= 0) return 0;
 double a2 = alpha * alpha, c2 = h.z * h.z, k = c2 * (a2 - 1) + 1;
 return a2 / (kPi * k * k);
}
inline double ggx_lambda(Vec3 w, double alpha) {
 double c2 = w.z * w.z;
 if (c2 >= 1) return 0;
 if (c2 <= 0) return 1e300;
 double tan2 = (1 - c2) / c2;
 return 0.5 * (-1 + std::sqrt(1 + alpha * alpha * tan2));
}
inline double ggx_g1(Vec3 w, double alpha) { return 1 / (1 + ggx_lambda(w, alpha)); }
inline double ggx_g2(Vec3 wo, Vec3 wi, double alpha) {
 return 1 / (1 + ggx_lambda(wo, alpha) + ggx_lambda(wi, alpha));
}

// Heitz 2018, visible-normal sampling for wo.z > 0.
inline Vec3 ggx_sample_vndf(Vec3 wo, double alpha, double u1, double u2) {
 Vec3 vh = unit(Vec3{alpha * wo.x, alpha * wo.y, wo.z});
 double len2 = vh.x * vh.x + vh.y * vh.y;
 Vec3 t1 = len2 > 0 ? Vec3{-vh.y, vh.x, 0} / std::sqrt(len2) : Vec3{1, 0, 0};
 Vec3 t2 = cross(vh, t1);
 double r = std::sqrt(u1), phi = 2 * kPi * u2;
 double p1 = r * std::cos(phi), p2 = r * std::sin(phi), s = 0.5 * (1 + vh.z);
 p2 = (1 - s) * std::sqrt((std::max)(0.0, 1 - p1 * p1)) + s * p2;
 Vec3 nh = t1 * p1 + t2 * p2 + vh * std::sqrt((std::max)(0.0, 1 - p1 * p1 - p2 * p2));
 return unit(Vec3{alpha * nh.x, alpha * nh.y, (std::max)(1e-12, nh.z)});
}
inline double ggx_vndf_pdf_wi(Vec3 wo, Vec3 h, double alpha) {
 double oh = dot(wo, h);
 if (wo.z <= 0 || oh <= 0) return 0;
 double dv = ggx_g1(wo, alpha) * oh * ggx_d(h, alpha) / wo.z;
 return dv / (4 * oh);
}

inline Vec3 schlick(Vec3 f0, double c) {
 double m = std::pow(1 - std::clamp(c, 0.0, 1.0), 5.0);
 return f0 + (Vec3{1, 1, 1} - f0) * m;
}

// ----------------------------------------------------------------- materials

struct BsdfSample {
 Vec3 wi;
 Vec3 weight;   // f * cos / pdf
 double pdf = 0;
 bool valid = false;
};

struct Lambert {
 Vec3 albedo{0.8, 0.8, 0.8};
 [[nodiscard]] Vec3 eval(Vec3 wo, Vec3 wi) const {
  if (wo.z <= 0 || wi.z <= 0) return {};
  return albedo / kPi;
 }
 [[nodiscard]] double pdf(Vec3 wo, Vec3 wi) const { return (wo.z > 0 && wi.z > 0) ? wi.z / kPi : 0; }
 [[nodiscard]] BsdfSample sample(Vec3 wo, double /*u0*/, double u1, double u2) const {
  BsdfSample s;
  if (wo.z <= 0) return s;
  double r = std::sqrt(u1), phi = 2 * kPi * u2;
  s.wi = {r * std::cos(phi), r * std::sin(phi), std::sqrt((std::max)(0.0, 1 - u1))};
  s.pdf = pdf(wo, s.wi);
  if (s.pdf <= 0) return s;
  s.weight = albedo; s.valid = true;
  return s;
 }
};

// Metallic/roughness surface: GGX specular plus a Lambert base whose
// weight is (1 - metallic)(1 - F(cos_o))(1 - F(cos_i)). The symmetric
// Fresnel factor keeps it reciprocal and bounds the energy.
struct PbrMaterial {
 Vec3 base_color{0.8, 0.8, 0.8};
 double metallic = 0;
 double roughness = 0.5;

 [[nodiscard]] double alpha() const { double r = std::clamp(roughness, 0.03, 1.0); return r * r; }
 [[nodiscard]] Vec3 f0() const {
  double m = std::clamp(metallic, 0.0, 1.0);
  return Vec3{0.04, 0.04, 0.04} * (1 - m) + base_color * m;
 }
 [[nodiscard]] double diffuse_scale(double c) const {
  return 1 - max_component(schlick(f0(), c));
 }
 [[nodiscard]] Vec3 eval(Vec3 wo, Vec3 wi) const {
  if (wo.z <= 0 || wi.z <= 0) return {};
  double a = alpha();
  Vec3 h = unit(wo + wi);
  Vec3 spec = schlick(f0(), dot(wi, h)) * (ggx_d(h, a) * ggx_g2(wo, wi, a) / (4 * wo.z * wi.z));
  double m = std::clamp(metallic, 0.0, 1.0);
  Vec3 diff = base_color * ((1 - m) * diffuse_scale(wo.z) * diffuse_scale(wi.z) / kPi);
  return spec + diff;
 }
 [[nodiscard]] double spec_probability(Vec3 wo) const {
  double s = luminance(schlick(f0(), wo.z));
  double d = (1 - std::clamp(metallic, 0.0, 1.0)) * luminance(base_color) * diffuse_scale(wo.z);
  if (d <= 0) return 1;
  return std::clamp(s / (s + d), 0.1, 0.9);
 }
 [[nodiscard]] double pdf(Vec3 wo, Vec3 wi) const {
  if (wo.z <= 0 || wi.z <= 0) return 0;
  double ps = spec_probability(wo);
  Vec3 h = unit(wo + wi);
  return ps * ggx_vndf_pdf_wi(wo, h, alpha()) + (1 - ps) * wi.z / kPi;
 }
 [[nodiscard]] BsdfSample sample(Vec3 wo, double u0, double u1, double u2) const {
  BsdfSample s;
  if (wo.z <= 0) return s;
  if (u0 < spec_probability(wo)) {
   Vec3 h = ggx_sample_vndf(wo, alpha(), u1, u2);
   s.wi = reflect(wo, h);
  } else {
   double r = std::sqrt(u1), phi = 2 * kPi * u2;
   s.wi = {r * std::cos(phi), r * std::sin(phi), std::sqrt((std::max)(0.0, 1 - u1))};
  }
  if (s.wi.z <= 0) return s;  // sampled below the horizon: no contribution
  s.pdf = pdf(wo, s.wi);
  if (!(s.pdf > 0)) return s;
  s.weight = eval(wo, s.wi) * (s.wi.z / s.pdf);
  s.valid = true;
  return s;
 }
};

// ------------------------------------------------------------- light and MIS

inline double power_heuristic(double nf, double f_pdf, double ng, double g_pdf) {
 double f = nf * f_pdf, g = ng * g_pdf;
 if (f <= 0) return 0;
 if (!std::isfinite(f)) return 1;
 return (f * f) / (f * f + g * g);
}

struct SphereLight {
 Vec3 centre;
 double radius = 1;
 Vec3 radiance{1, 1, 1};
};

// Uniform cone sampling of the solid angle the sphere subtends from p.
// pdf is per solid angle. Returns false when p is inside the light.
inline bool sample_sphere_light(const SphereLight& l, Vec3 p, double u1, double u2, Vec3& wi, double& pdf) {
 Vec3 d = l.centre - p;
 double dist2 = dot(d, d), r2 = l.radius * l.radius;
 if (dist2 <= r2) return false;
 double cos_max = std::sqrt((std::max)(0.0, 1 - r2 / dist2));
 double cos_t = 1 - u1 * (1 - cos_max), sin_t = std::sqrt((std::max)(0.0, 1 - cos_t * cos_t));
 double phi = 2 * kPi * u2;
 Frame f(d);
 wi = unit(f.to_world({sin_t * std::cos(phi), sin_t * std::sin(phi), cos_t}));
 pdf = 1 / (2 * kPi * (1 - cos_max));
 return true;
}
inline double sphere_light_pdf(const SphereLight& l, Vec3 p, Vec3 wi) {
 Vec3 d = l.centre - p;
 double dist2 = dot(d, d), r2 = l.radius * l.radius;
 if (dist2 <= r2) return 0;
 Hit h;
 if (!intersect(Ray{p, wi}, Sphere{l.centre, l.radius, {}}, 1e-9, 1e300, h)) return 0;
 double cos_max = std::sqrt((std::max)(0.0, 1 - r2 / dist2));
 return 1 / (2 * kPi * (1 - cos_max));
}

enum class DirectStrategy { light_only, bsdf_only, mis };

// One-sample-each direct-lighting estimate at a surface point with shading
// normal n, for an unoccluded sphere light. Works with any material type
// exposing eval/pdf/sample in shading space.
template <class Material>
Vec3 estimate_direct(const Material& m, const SphereLight& l, Vec3 p, Vec3 n, Vec3 wo_world, Rng& rng,
                     DirectStrategy strategy) {
 Frame frame(n);
 Vec3 wo = frame.to_local(wo_world);
 Vec3 result{};
 if (strategy != DirectStrategy::bsdf_only) {
  Vec3 wi_w; double lp = 0;
  double u1 = rng.uniform(), u2 = rng.uniform();
  if (sample_sphere_light(l, p, u1, u2, wi_w, lp)) {
   Vec3 wi = frame.to_local(wi_w);
   Vec3 f = m.eval(wo, wi);
   if (wi.z > 0 && lp > 0) {
    double w = strategy == DirectStrategy::mis ? power_heuristic(1, lp, 1, m.pdf(wo, wi)) : 1.0;
    result = result + f.mul(l.radiance) * (wi.z * w / lp);
   }
  }
 }
 if (strategy != DirectStrategy::light_only) {
  double u0 = rng.uniform(), u1 = rng.uniform(), u2 = rng.uniform();
  BsdfSample s = m.sample(wo, u0, u1, u2);
  if (s.valid) {
   Vec3 wi_w = frame.to_world(s.wi);
   double lp = sphere_light_pdf(l, p, wi_w);
   if (lp > 0) {
    double w = strategy == DirectStrategy::mis ? power_heuristic(1, s.pdf, 1, lp) : 1.0;
    result = result + s.weight.mul(l.radiance) * w;
   }
  }
 }
 return result;
}

}  // namespace mtb::lsr
