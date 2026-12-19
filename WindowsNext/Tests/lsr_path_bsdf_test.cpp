// Regression for Core/lsr_path_bsdf.hpp: exact dielectric Fresnel with
// entering/exiting and total internal reflection, energy conservation and
// reciprocity of the metallic/roughness material, pdf consistency, and MIS
// direct lighting converging to the analytic answer.
#include "../Source/Core/lsr_path_bsdf.hpp"
#include <cmath>
#include <cstdio>

using namespace mtb::lsr;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
 if (!ok) { std::printf("FAIL: %s\n", what); ++failures; }
}
bool close_to(double a, double b, double tol) { return std::abs(a - b) <= tol; }
Vec3 dir_from_angle(double theta, double phi = 0.3) {
 return {std::sin(theta) * std::cos(phi), std::sin(theta) * std::sin(phi), std::cos(theta)};
}
}  // namespace

int main() {
 const double ior = 1.5;

 // ---- Dielectric
 check(close_to(fresnel_dielectric(1.0, ior), 0.04, 1e-12), "normal incidence F = ((n-1)/(n+1))^2");
 check(close_to(fresnel_dielectric(-1.0, ior), 0.04, 1e-12), "normal incidence from inside");
 const double critical = std::asin(1 / ior);
 check(fresnel_dielectric(-std::cos(critical + 1e-6), ior) == 1.0, "TIR just past critical angle (exiting)");
 check(fresnel_dielectric(-std::cos(critical - 1e-3), ior) < 1.0, "no TIR just inside critical angle");
 check(fresnel_dielectric(std::cos(1.5), ior) < 1.0, "never TIR when entering");
 check(close_to(fresnel_dielectric(1e-9, ior), 1.0, 1e-6), "grazing entry reflects everything");
 {
  // Stokes: reflectance is the same for the two sides of a refraction pair.
  for (double th : {0.1, 0.4, 0.7, 1.0, 1.3}) {
   Vec3 wo = dir_from_angle(th), wt; double eta = 0;
   check(refract(wo, ior, wt, eta), "refract entering");
   check(close_to(fresnel_dielectric(wo.z, ior), fresnel_dielectric(wt.z, ior), 1e-12), "Fresnel symmetric across interface");
   check(close_to(dot(wt, wt), 1, 1e-12) && wt.z < 0, "refracted direction unit length, other side");
   // Snell: sin_t = sin_i / eta
   double sin_t = std::sqrt(wt.x * wt.x + wt.y * wt.y);
   check(close_to(sin_t, std::sin(th) / ior, 1e-12), "Snell's law");
   Vec3 back; double eta2 = 0;
   check(refract(wt, ior, back, eta2), "refract exiting");
   check(close_to(back.x, wo.x, 1e-12) && close_to(back.y, wo.y, 1e-12) && close_to(back.z, wo.z, 1e-12), "refraction reversible");
   check(close_to(eta * eta2, 1, 1e-12), "relative etas invert");
  }
  Vec3 inside = dir_from_angle(kPi - (critical + 0.05)), wt; double eta = 0;
  check(!refract(inside, ior, wt, eta), "refract refuses TIR");
  auto s = sample_dielectric(inside, ior, 0.999);
  check(s.total_internal_reflection && !s.transmitted && s.wi.z < 0 && s.weight == 1, "sample under TIR reflects inside");
 }
 {
  // Sampling frequencies match Fresnel; refraction weight is 1/eta^2.
  Vec3 wo = dir_from_angle(1.1);
  double f = fresnel_dielectric(wo.z, ior);
  Rng rng(7); int refl = 0; const int n = 200000;
  for (int i = 0; i < n; ++i) {
   auto s = sample_dielectric(wo, ior, rng.uniform());
   if (!s.transmitted) ++refl;
   else check(close_to(s.weight, 1 / (ior * ior), 1e-12), "entering radiance scale 1/eta^2");
  }
  check(close_to(double(refl) / n, f, 4 * std::sqrt(f * (1 - f) / n)), "reflection frequency equals Fresnel");
  Vec3 from_inside = dir_from_angle(kPi - 0.3);
  auto s = sample_dielectric(from_inside, ior, 0.99);
  check(s.transmitted && close_to(s.weight, ior * ior, 1e-12), "exiting radiance scale eta^2");
 }

 // ---- GGX / material
 {
  // D is normalised: integral of D(h) cos(h) over the hemisphere is 1.
  for (double a : {0.05, 0.3, 1.0}) {
   const int nt = 4000, np = 64; double sum = 0;
   for (int i = 0; i < nt; ++i) {
    double th = (i + 0.5) / nt * (kPi / 2);
    for (int j = 0; j < np; ++j) {
     double ph = (j + 0.5) / np * 2 * kPi;
     Vec3 h = dir_from_angle(th, ph);
     sum += ggx_d(h, a) * h.z * std::sin(th) * (kPi / 2 / nt) * (2 * kPi / np);
    }
   }
   check(close_to(sum, 1, 2e-3), "GGX D normalised");
  }
 }
 {
  // White furnace, energy never exceeds 1, reciprocity, pdf matches sampling.
  Rng rng(99);
  for (double rough : {0.05, 0.3, 0.7, 1.0})
   for (double metal : {0.0, 0.5, 1.0})
    for (double th : {0.0, 0.6, 1.2, 1.5}) {
     PbrMaterial m{{1, 1, 1}, metal, rough};
     Vec3 wo = dir_from_angle(th);
     const int n = 60000; double sum = 0, sum2 = 0;
     for (int i = 0; i < n; ++i) {
      auto s = m.sample(wo, rng.uniform(), rng.uniform(), rng.uniform());
      double v = s.valid ? max_component(s.weight) : 0;
      sum += v; sum2 += v * v;
     }
     double mean = sum / n, sd = std::sqrt((std::max)(0.0, sum2 / n - mean * mean) / n);
     if (!(mean <= 1 + 4 * sd + 1e-3)) {
      std::printf("  furnace rough=%.2f metal=%.1f theta=%.1f albedo=%.4f sd=%.4f\n", rough, metal, th, mean, sd);
      check(false, "white furnace: reflected energy <= 1");
     }
     for (int k = 0; k < 20; ++k) {
      Vec3 a = dir_from_angle(rng.uniform() * 1.5, rng.uniform() * 6), b = dir_from_angle(rng.uniform() * 1.5, rng.uniform() * 6);
      Vec3 fab = m.eval(a, b), fba = m.eval(b, a);
      check(close_to(fab.x, fba.x, 1e-9 * (1 + fab.x)), "material reciprocal");
     }
    }
  // pdf() is the density sample() draws from: E[1/pdf over hemisphere hits]
  // estimates the hemisphere's solid angle (2*pi) when pdf > 0 everywhere.
  for (double rough : {0.2, 0.6, 1.0}) {
   PbrMaterial m{{0.5, 0.5, 0.5}, 0.0, rough};
   Vec3 wo = dir_from_angle(0.7);
   const int n = 200000; double sum = 0;
   for (int i = 0; i < n; ++i) {
    auto s = m.sample(wo, rng.uniform(), rng.uniform(), rng.uniform());
    if (s.valid) sum += 1 / s.pdf;
   }
   check(close_to(sum / n, 2 * kPi, 0.03 * 2 * kPi), "pdf consistent with sampling (solid angle 2pi)");
  }
 }

 // ---- MIS
 check(close_to(power_heuristic(1, 0.3, 1, 0.7) + power_heuristic(1, 0.7, 1, 0.3), 1, 1e-15), "power heuristic weights sum to 1");
 check(power_heuristic(1, 0, 1, 5) == 0, "zero pdf gets zero weight");
 {
  // Lambert under an overhead sphere light: Lo = albedo * L * sin^2(theta_max).
  SphereLight light{{0, 0, 4}, 1.0, {3, 3, 3}};
  Lambert lam{{0.6, 0.6, 0.6}};
  double sin2 = (1.0 * 1.0) / (4.0 * 4.0), expected = 0.6 * 3 * sin2;
  Vec3 p{0, 0, 0}, n{0, 0, 1}, wo = unit(Vec3{0.3, 0, 1});
  for (auto strategy : {DirectStrategy::light_only, DirectStrategy::bsdf_only, DirectStrategy::mis}) {
   Rng rng(1234); const int samples = 400000; double sum = 0;
   for (int i = 0; i < samples; ++i) sum += estimate_direct(lam, light, p, n, wo, rng, strategy).x;
   double tol = strategy == DirectStrategy::bsdf_only ? 0.03 : 0.01;
   if (!close_to(sum / samples, expected, tol * expected)) {
    std::printf("  direct strategy %d: %.6f expected %.6f\n", int(strategy), sum / samples, expected);
    check(false, "direct lighting converges to analytic value");
   }
  }
  // Glossy surface: the three estimators agree (each is unbiased).
  PbrMaterial gloss{{0.9, 0.6, 0.3}, 0.3, 0.25};
  Vec3 wo2 = unit(Vec3{-0.4, 0, 1});
  double est[3];
  int k = 0;
  for (auto strategy : {DirectStrategy::light_only, DirectStrategy::bsdf_only, DirectStrategy::mis}) {
   Rng rng(4321); const int samples = 600000; double sum = 0;
   for (int i = 0; i < samples; ++i) sum += luminance(estimate_direct(gloss, light, p, n, wo2, rng, strategy));
   est[k++] = sum / samples;
  }
  check(close_to(est[0], est[2], 0.02 * est[2]) && close_to(est[1], est[2], 0.04 * est[2]), "glossy estimators agree");
 }

 if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
 std::printf("lsr_path_bsdf_test: all checks passed\n");
 return 0;
}
