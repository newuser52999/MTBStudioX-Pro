#pragma once
// MTB LSR CPU reference: triangle BVH (path-tracing functional component
// "BVH acceleration structures"). Original code; no third-party source.
//
// Guarantees, each covered by Tests/lsr_path_bvh_test.cpp:
// - build() and refit() are transactional: they work on local copies and
//   swap them in only when every step succeeded, so a refused input or an
//   allocation failure leaves the previous, valid tree untouched.
// - Input is validated: non-finite vertices and counts the 32-bit node
//   layout cannot index are refused with a reason.
// - Tree depth is bounded at build time (kMaxDepth), so the fixed-size
//   traversal stack can never overflow.
// - Ray/box tests handle zero direction components without 0*inf NaNs.
// - refit() keeps the topology, recomputes every bound bottom-up and is
//   refused if the triangle count changed (that needs a rebuild).
#include "lsr_path_reference.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace mtb::lsr {

struct Triangle {
 Vec3 v0, v1, v2;
 std::uint32_t material = 0;
};

struct Aabb {
 Vec3 lo{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(),
         std::numeric_limits<double>::infinity()};
 Vec3 hi{-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
         -std::numeric_limits<double>::infinity()};
 void grow(Vec3 p) {
  lo = {(std::min)(lo.x, p.x), (std::min)(lo.y, p.y), (std::min)(lo.z, p.z)};
  hi = {(std::max)(hi.x, p.x), (std::max)(hi.y, p.y), (std::max)(hi.z, p.z)};
 }
 void grow(const Aabb& b) { grow(b.lo); grow(b.hi); }
 [[nodiscard]] bool valid() const { return lo.x <= hi.x && lo.y <= hi.y && lo.z <= hi.z; }
 [[nodiscard]] bool contains(const Aabb& b) const {
  return b.lo.x >= lo.x && b.lo.y >= lo.y && b.lo.z >= lo.z && b.hi.x <= hi.x && b.hi.y <= hi.y && b.hi.z <= hi.z;
 }
 [[nodiscard]] double area() const {
  if (!valid()) return 0;
  Vec3 d = hi - lo;
  return 2 * (d.x * d.y + d.y * d.z + d.z * d.x);
 }
 [[nodiscard]] Vec3 centre() const { return (lo + hi) * 0.5; }
};

inline Aabb bounds_of(const Triangle& t) {
 Aabb b; b.grow(t.v0); b.grow(t.v1); b.grow(t.v2); return b;
}

inline bool all_finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// Slab test on one axis. A zero direction component means the ray is
// parallel to the slab: it hits only if the origin lies between the planes.
// This avoids (plane - origin) * inf = 0 * inf = NaN when the origin is on a plane.
inline bool slab(double o, double d, double lo, double hi, double& t0, double& t1) {
 if (d == 0.0) return o >= lo && o <= hi;
 double inv = 1.0 / d, a = (lo - o) * inv, b = (hi - o) * inv;
 if (a > b) std::swap(a, b);
 if (a > t0) t0 = a;
 if (b < t1) t1 = b;
 return t0 <= t1;
}

inline bool ray_box(const Ray& r, const Aabb& b, double t_min, double t_max, double& t_entry) {
 double t0 = t_min, t1 = t_max;
 if (!slab(r.origin.x, r.direction.x, b.lo.x, b.hi.x, t0, t1)) return false;
 if (!slab(r.origin.y, r.direction.y, b.lo.y, b.hi.y, t0, t1)) return false;
 if (!slab(r.origin.z, r.direction.z, b.lo.z, b.hi.z, t0, t1)) return false;
 t_entry = t0;
 return true;
}

struct TriHit {
 double t = 0, u = 0, v = 0;
 std::uint32_t triangle = 0;
};

// Moller-Trumbore, double precision; degenerate triangles never hit.
inline bool intersect(const Ray& r, const Triangle& tri, double t_min, double t_max, TriHit& hit) {
 Vec3 e1 = tri.v1 - tri.v0, e2 = tri.v2 - tri.v0, p = cross(r.direction, e2);
 double det = dot(e1, p);
 double scale = std::sqrt(dot(e1, e1) * dot(e2, e2) * dot(r.direction, r.direction));
 if (!(std::abs(det) > 1e-14 * scale)) return false;
 double inv = 1.0 / det;
 Vec3 s = r.origin - tri.v0;
 double u = dot(s, p) * inv;
 if (u < 0 || u > 1) return false;
 Vec3 q = cross(s, e1);
 double v = dot(r.direction, q) * inv;
 if (v < 0 || u + v > 1) return false;
 double t = dot(e2, q) * inv;
 if (!(t >= t_min && t <= t_max)) return false;
 hit.t = t; hit.u = u; hit.v = v;
 return true;
}

class Bvh {
public:
 static constexpr unsigned kMaxDepth = 48;
 static constexpr unsigned kLeafSize = 4;
 static constexpr unsigned kStackSize = kMaxDepth + 2;

 struct Node {
  Aabb box;
  std::uint32_t first = 0;  // leaf: first index into order_; inner: right child
  std::uint32_t count = 0;  // leaf: primitive count; inner: 0 (left child is this+1)
 };

 struct Result {
  bool ok = false;
  std::string reason;
 };

 // Builds over `tris`. On failure the previous tree (if any) is kept.
 Result build(const std::vector<Triangle>& tris) {
  if (tris.size() > (std::numeric_limits<std::uint32_t>::max)() / 2)
   return {false, "too many triangles for 32-bit node indices"};
  for (const auto& t : tris)
   if (!all_finite(t.v0) || !all_finite(t.v1) || !all_finite(t.v2)) return {false, "non-finite vertex"};
  try {
   std::vector<Triangle> tri_copy = tris;
   std::vector<std::uint32_t> order(tris.size());
   std::vector<Aabb> boxes(tris.size());
   std::vector<Vec3> centres(tris.size());
   for (std::uint32_t i = 0; i < order.size(); ++i) {
    order[i] = i; boxes[i] = bounds_of(tris[i]); centres[i] = boxes[i].centre();
   }
   std::vector<Node> nodes;
   nodes.reserve(tris.empty() ? 1 : 2 * tris.size());
   unsigned depth = 0;
   if (!tris.empty()) build_node(nodes, order, boxes, centres, 0, static_cast<std::uint32_t>(order.size()), 0, depth);
   // Commit: nothing below can throw.
   tris_.swap(tri_copy); order_.swap(order); nodes_.swap(nodes); depth_ = depth;
   return {true, {}};
  } catch (const std::bad_alloc&) {
   return {false, "out of memory; previous tree kept"};
  }
 }

 // Moves vertices without changing topology. Refused (tree unchanged) if
 // the count differs or a vertex is not finite.
 Result refit(const std::vector<Triangle>& moved) {
  if (moved.size() != tris_.size()) return {false, "triangle count changed; rebuild required"};
  for (const auto& t : moved)
   if (!all_finite(t.v0) || !all_finite(t.v1) || !all_finite(t.v2)) return {false, "non-finite vertex"};
  try {
   std::vector<Triangle> tri_copy = moved;
   std::vector<Node> nodes = nodes_;
   // Pre-order layout: every child has a larger index than its parent.
   for (std::size_t i = nodes.size(); i-- > 0;) {
    Node& n = nodes[i];
    Aabb b;
    if (n.count) {
     for (std::uint32_t k = 0; k < n.count; ++k) b.grow(bounds_of(tri_copy[order_[n.first + k]]));
    } else {
     b.grow(nodes[i + 1].box); b.grow(nodes[n.first].box);
    }
    n.box = b;
   }
   tris_.swap(tri_copy); nodes_.swap(nodes);
   return {true, {}};
  } catch (const std::bad_alloc&) {
   return {false, "out of memory; previous tree kept"};
  }
 }

 bool nearest(const Ray& r, double t_min, double t_max, TriHit& out) const {
  if (nodes_.empty()) return false;
  std::array<std::uint32_t, kStackSize> stack{};
  unsigned top = 0;
  double entry = 0;
  if (!ray_box(r, nodes_[0].box, t_min, t_max, entry)) return false;
  stack[top++] = 0;
  bool found = false;
  while (top) {
   const Node& n = nodes_[stack[--top]];
   double e = 0;
   if (!ray_box(r, n.box, t_min, t_max, e)) continue;  // t_max may have shrunk
   if (n.count) {
    for (std::uint32_t k = 0; k < n.count; ++k) {
     std::uint32_t idx = order_[n.first + k];
     TriHit h;
     if (intersect(r, tris_[idx], t_min, t_max, h)) { h.triangle = idx; out = h; t_max = h.t; found = true; }
    }
    continue;
   }
   std::uint32_t a = static_cast<std::uint32_t>(&n - nodes_.data()) + 1, b = n.first;
   double ea = 0, eb = 0;
   bool ha = ray_box(r, nodes_[a].box, t_min, t_max, ea), hb = ray_box(r, nodes_[b].box, t_min, t_max, eb);
   if (ha && hb) {  // push far child first so the near one is visited first
    if (ea < eb) { stack[top++] = b; stack[top++] = a; } else { stack[top++] = a; stack[top++] = b; }
   } else if (ha) stack[top++] = a;
   else if (hb) stack[top++] = b;
  }
  return found;
 }

 // Shadow query: any hit in (t_min, t_max).
 bool occluded(const Ray& r, double t_min, double t_max) const {
  TriHit h;
  if (nodes_.empty()) return false;
  std::array<std::uint32_t, kStackSize> stack{};
  unsigned top = 0;
  stack[top++] = 0;
  while (top) {
   const Node& n = nodes_[stack[--top]];
   double e = 0;
   if (!ray_box(r, n.box, t_min, t_max, e)) continue;
   if (n.count) {
    for (std::uint32_t k = 0; k < n.count; ++k)
     if (intersect(r, tris_[order_[n.first + k]], t_min, t_max, h)) return true;
    continue;
   }
   stack[top++] = n.first;
   stack[top++] = static_cast<std::uint32_t>(&n - nodes_.data()) + 1;
  }
  return false;
 }

 // Structural check used by tests: every node's box contains its children
 // or primitives, every primitive appears in exactly one leaf.
 [[nodiscard]] bool validate() const {
  if (tris_.empty()) return nodes_.empty();
  std::vector<unsigned> seen(tris_.size(), 0);
  for (std::size_t i = 0; i < nodes_.size(); ++i) {
   const Node& n = nodes_[i];
   if (n.count) {
    if (n.first + n.count > order_.size()) return false;
    for (std::uint32_t k = 0; k < n.count; ++k) {
     std::uint32_t idx = order_[n.first + k];
     if (idx >= tris_.size() || !n.box.contains(bounds_of(tris_[idx]))) return false;
     ++seen[idx];
    }
   } else {
    if (i + 1 >= nodes_.size() || n.first <= i || n.first >= nodes_.size()) return false;
    if (!n.box.contains(nodes_[i + 1].box) || !n.box.contains(nodes_[n.first].box)) return false;
   }
  }
  for (unsigned s : seen) if (s != 1) return false;
  return true;
 }

 [[nodiscard]] const std::vector<Triangle>& triangles() const { return tris_; }
 [[nodiscard]] std::size_t node_count() const { return nodes_.size(); }
 [[nodiscard]] unsigned depth() const { return depth_; }

private:
 static double axis(Vec3 v, int a) { return a == 0 ? v.x : a == 1 ? v.y : v.z; }

 // Binned SAH split; falls back to a median split, and to a leaf when the
 // depth limit is reached, so depth never exceeds kMaxDepth.
 static void build_node(std::vector<Node>& nodes, std::vector<std::uint32_t>& order, const std::vector<Aabb>& boxes,
                        const std::vector<Vec3>& centres, std::uint32_t begin, std::uint32_t end, unsigned depth,
                        unsigned& max_depth) {
  max_depth = (std::max)(max_depth, depth);
  std::uint32_t self = static_cast<std::uint32_t>(nodes.size());
  nodes.push_back({});
  Aabb box, cbox;
  for (std::uint32_t i = begin; i < end; ++i) { box.grow(boxes[order[i]]); cbox.grow(centres[order[i]]); }
  nodes[self].box = box;
  std::uint32_t count = end - begin;
  auto make_leaf = [&] { nodes[self].first = begin; nodes[self].count = count; };
  if (count <= kLeafSize || depth >= kMaxDepth) { make_leaf(); return; }

  constexpr int kBins = 12;
  int best_axis = -1; int best_split = 0; double best_cost = std::numeric_limits<double>::infinity();
  for (int a = 0; a < 3; ++a) {
   double lo = axis(cbox.lo, a), hi = axis(cbox.hi, a);
   if (!(hi > lo)) continue;
   std::array<Aabb, kBins> bin_box{}; std::array<std::uint32_t, kBins> bin_n{};
   double scale = kBins / (hi - lo);
   for (std::uint32_t i = begin; i < end; ++i) {
    int b = (std::min)(kBins - 1, static_cast<int>((axis(centres[order[i]], a) - lo) * scale));
    bin_box[b].grow(boxes[order[i]]); ++bin_n[b];
   }
   for (int s = 1; s < kBins; ++s) {
    Aabb l, r; std::uint32_t nl = 0, nr = 0;
    for (int b = 0; b < s; ++b) if (bin_n[b]) { l.grow(bin_box[b]); nl += bin_n[b]; }
    for (int b = s; b < kBins; ++b) if (bin_n[b]) { r.grow(bin_box[b]); nr += bin_n[b]; }
    if (!nl || !nr) continue;
    double cost = l.area() * nl + r.area() * nr;
    if (cost < best_cost) { best_cost = cost; best_axis = a; best_split = s; }
   }
  }
  std::uint32_t mid = begin;
  if (best_axis >= 0) {
   double lo = axis(cbox.lo, best_axis), hi = axis(cbox.hi, best_axis), scale = kBins / (hi - lo);
   auto it = std::partition(order.begin() + begin, order.begin() + end, [&](std::uint32_t idx) {
    int b = (std::min)(kBins - 1, static_cast<int>((axis(centres[idx], best_axis) - lo) * scale));
    return b < best_split;
   });
   mid = static_cast<std::uint32_t>(it - order.begin());
  }
  if (mid == begin || mid == end) {
   // All centres coincide on every axis (or SAH found nothing): median split by index.
   mid = begin + count / 2;
  }
  build_node(nodes, order, boxes, centres, begin, mid, depth + 1, max_depth);
  std::uint32_t right = static_cast<std::uint32_t>(nodes.size());
  build_node(nodes, order, boxes, centres, mid, end, depth + 1, max_depth);
  nodes[self].first = right; nodes[self].count = 0;
 }

 std::vector<Triangle> tris_;
 std::vector<std::uint32_t> order_;
 std::vector<Node> nodes_;
 unsigned depth_ = 0;
};

}  // namespace mtb::lsr
