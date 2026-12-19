// Regression for Core/lsr_path_bvh.hpp: traversal agrees with brute force,
// build and refit are transactional, depth and stack are bounded, and the
// ray/box test survives zero direction components.
#include "../Source/Core/lsr_path_bvh.hpp"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace mtb::lsr;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
 if (!ok) { std::printf("FAIL: %s\n", what); ++failures; }
}

std::vector<Triangle> random_soup(Rng& rng, unsigned n, double spread) {
 std::vector<Triangle> out;
 for (unsigned i = 0; i < n; ++i) {
  Vec3 c{(rng.uniform() * 2 - 1) * spread, (rng.uniform() * 2 - 1) * spread, (rng.uniform() * 2 - 1) * spread};
  auto jitter = [&] { return Vec3{rng.uniform() - 0.5, rng.uniform() - 0.5, rng.uniform() - 0.5}; };
  out.push_back({c + jitter(), c + jitter(), c + jitter(), i});
 }
 return out;
}

bool brute(const std::vector<Triangle>& tris, const Ray& r, double t_min, double t_max, TriHit& out) {
 bool found = false;
 for (std::uint32_t i = 0; i < tris.size(); ++i) {
  TriHit h;
  if (intersect(r, tris[i], t_min, t_max, h)) { h.triangle = i; out = h; t_max = h.t; found = true; }
 }
 return found;
}

Ray random_ray(Rng& rng, double spread) {
 Vec3 o{(rng.uniform() * 2 - 1) * spread * 1.5, (rng.uniform() * 2 - 1) * spread * 1.5, (rng.uniform() * 2 - 1) * spread * 1.5};
 Vec3 d = unit(Vec3{rng.uniform() * 2 - 1, rng.uniform() * 2 - 1, rng.uniform() * 2 - 1});
 return {o, d};
}

int compare_with_brute(const Bvh& bvh, const std::vector<Triangle>& tris, Rng& rng, unsigned rays, double spread) {
 int mismatches = 0;
 for (unsigned i = 0; i < rays; ++i) {
  Ray r = random_ray(rng, spread);
  TriHit a, b;
  bool ha = bvh.nearest(r, 1e-9, 1e30, a), hb = brute(tris, r, 1e-9, 1e30, b);
  if (ha != hb) { ++mismatches; continue; }
  if (ha && std::abs(a.t - b.t) > 1e-9) ++mismatches;
  if (bvh.occluded(r, 1e-9, 1e30) != hb) ++mismatches;
  // A segment ending before the nearest hit must be unoccluded.
  if (hb && bvh.occluded(r, 1e-9, b.t * 0.999)) ++mismatches;
 }
 return mismatches;
}
}  // namespace

int main() {
 Rng rng(20261220);

 // 1. Empty tree: no hits, valid.
 {
  Bvh bvh;
  check(bvh.build({}).ok, "empty build succeeds");
  TriHit h;
  check(!bvh.nearest({{0, 0, 0}, {0, 0, 1}}, 0, 1e30, h), "empty tree has no hit");
  check(bvh.validate(), "empty tree validates");
 }

 // 2. Random soups of several sizes agree with brute force.
 for (unsigned n : {1u, 3u, 5u, 64u, 1000u, 5000u}) {
  auto tris = random_soup(rng, n, 10);
  Bvh bvh;
  check(bvh.build(tris).ok, "random soup builds");
  check(bvh.validate(), "random soup validates");
  check(bvh.depth() <= Bvh::kMaxDepth, "depth within limit");
  check(compare_with_brute(bvh, tris, rng, 2000, 10) == 0, "traversal agrees with brute force");
 }

 // 3. Degenerate input: every centre identical (SAH has no split axis).
 {
  std::vector<Triangle> same(200, Triangle{{-1, -1, 5}, {1, -1, 5}, {0, 1, 5}, 0});
  Bvh bvh;
  check(bvh.build(same).ok, "coincident triangles build");
  check(bvh.validate(), "coincident triangles validate");
  check(bvh.depth() <= Bvh::kMaxDepth, "coincident depth bounded");
  TriHit h;
  check(bvh.nearest({{0, 0, 0}, {0, 0, 1}}, 1e-9, 1e30, h) && std::abs(h.t - 5) < 1e-12, "coincident hit at t=5");
 }

 // 4. Axis-aligned rays with origins exactly on slab planes (0 * inf case).
 {
  std::vector<Triangle> wall{{{-1, -1, 3}, {1, -1, 3}, {1, 1, 3}, 0}, {{-1, -1, 3}, {1, 1, 3}, {-1, 1, 3}, 1}};
  // Pad so the root is an inner node with tight child boxes.
  auto extra = random_soup(rng, 50, 20);
  for (auto& t : extra) { t.v0.z += 100; t.v1.z += 100; t.v2.z += 100; }
  wall.insert(wall.end(), extra.begin(), extra.end());
  Bvh bvh;
  check(bvh.build(wall).ok, "wall builds");
  TriHit h;
  // Origin x = 1 lies on the wall's box plane; direction x = 0.
  check(bvh.nearest({{1, 0, 0}, {0, 0, 1}}, 1e-9, 1e30, h) && std::abs(h.t - 3) < 1e-12, "ray on slab plane hits");
  check(bvh.nearest({{-1, -1, 0}, {0, 0, 1}}, 1e-9, 1e30, h), "ray through box corner hits");
  check(!bvh.nearest({{1.0000001, 0, 0}, {0, 0, 1}}, 1e-9, 1e30, h) || h.t > 50, "ray just outside misses wall");
  double e = 0;
  Aabb b; b.grow(Vec3{0, 0, 0}); b.grow(Vec3{1, 1, 1});
  check(ray_box({{0, 0.5, 0.5}, {0, 0, 1}}, b, 0, 10, e), "slab: origin on lo plane, parallel");
  check(!ray_box({{-0.1, 0.5, 0.5}, {0, 0, 1}}, b, 0, 10, e), "slab: origin outside, parallel");
 }

 // 5. Refit after motion matches a fresh build and brute force.
 {
  auto tris = random_soup(rng, 800, 8);
  Bvh bvh;
  check(bvh.build(tris).ok, "refit base builds");
  for (int frame = 0; frame < 5; ++frame) {
   for (auto& t : tris) {
    Vec3 d{rng.uniform() - 0.5, rng.uniform() - 0.5, rng.uniform() - 0.5};
    t.v0 = t.v0 + d * 3; t.v1 = t.v1 + d * 3; t.v2 = t.v2 + d * 3;
   }
   check(bvh.refit(tris).ok, "refit succeeds");
   check(bvh.validate(), "refit validates");
   check(compare_with_brute(bvh, tris, rng, 1000, 12) == 0, "refit traversal agrees with brute force");
  }
 }

 // 6. Refused build/refit leave the previous tree exactly as it was.
 {
  auto tris = random_soup(rng, 300, 5);
  Bvh bvh;
  check(bvh.build(tris).ok, "transaction base builds");
  auto nodes_before = bvh.node_count();
  auto bad = tris;
  bad[17].v1.y = std::nan("");
  auto res = bvh.build(bad);
  check(!res.ok && !res.reason.empty(), "NaN build refused with reason");
  check(bvh.node_count() == nodes_before && bvh.validate(), "tree unchanged after refused build");
  check(compare_with_brute(bvh, tris, rng, 500, 5) == 0, "old tree still answers after refused build");

  bad = tris;
  bad[3].v2.x = std::numeric_limits<double>::infinity();
  check(!bvh.refit(bad).ok, "infinite refit refused");
  auto fewer = tris; fewer.pop_back();
  check(!bvh.refit(fewer).ok, "count-changing refit refused");
  check(bvh.validate(), "tree valid after refused refits");
  check(compare_with_brute(bvh, tris, rng, 500, 5) == 0, "old tree still answers after refused refits");
 }

 // 7. Near/far limits are respected.
 {
  std::vector<Triangle> two{{{-1, -1, 2}, {1, -1, 2}, {0, 1, 2}, 0}, {{-1, -1, 4}, {1, -1, 4}, {0, 1, 4}, 1}};
  Bvh bvh; bvh.build(two);
  TriHit h;
  check(bvh.nearest({{0, 0, 0}, {0, 0, 1}}, 2.5, 10, h) && h.triangle == 1, "t_min skips nearer triangle");
  check(!bvh.nearest({{0, 0, 0}, {0, 0, 1}}, 0, 1.5, h), "t_max excludes both");
  check(!bvh.occluded({{0, 0, 0}, {0, 0, 1}}, 0, 1.99), "shadow ray stops short");
 }

 if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
 std::printf("lsr_path_bvh_test: all checks passed\n");
 return 0;
}
