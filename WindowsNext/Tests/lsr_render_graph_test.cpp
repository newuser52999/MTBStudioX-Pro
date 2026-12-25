// Regression for Core/lsr_render_graph.hpp: fixed frame cases plus random
// graphs checked by an independent replay of queues, fences and barriers.
#include "../Source/Core/lsr_render_graph.hpp"
#include <cstdio>
#include <random>

using namespace mtb::lsr;
using S = RgState;
using Q = RgQueue;

namespace {
long checks = 0, failures = 0;
void check(bool ok, const char* what) {
 ++checks;
 if (!ok && ++failures < 20) std::printf("FAIL: %s\n", what);
}

void frame_case() {
 std::vector<RgResource> res{{"depth", 8}, {"gbuffer", 32}, {"ao", 4}, {"hdr", 16},
                             {"debug", 16}, {"back", 8, true, S::Present}};
 std::vector<RgPass> passes{
  {"depth", Q::Graphics, {{0, S::DepthWrite}}},
  {"gbuffer", Q::Graphics, {{0, S::DepthRead}, {1, S::RenderTarget}}},
  {"ao", Q::Compute, {{0, S::ShaderRead}, {2, S::UnorderedAccess}}},
  {"unused", Q::Graphics, {{1, S::PixelRead}, {4, S::RenderTarget}}},
  {"light", Q::Compute, {{1, S::ShaderRead}, {2, S::ShaderRead}, {3, S::UnorderedAccess}}},
  {"present", Q::Graphics, {{3, S::PixelRead}, {5, S::RenderTarget}}}};
 const auto p = rg_compile(res, passes);
 check(p.ok, p.error.c_str());
 check(p.steps.size() == 5, "unused pass culled");
 if (p.steps.size() != 5) return;
 check(p.steps[2].pass == 2 && p.steps[2].waits.size() == 1, "ao waits for graphics");
 check(p.steps[3].waits.empty(), "redundant fence wait removed");
 check(p.steps[4].waits.size() == 1 && p.steps[4].waits[0] == 3, "present waits for light");
 bool released = false;
 for (const auto& b : p.steps[1].post) released = released || (b.resource == 0 && b.before == S::DepthRead);
 check(released, "graphics queue releases depth for compute");
}

void refusals() {
 check(!rg_compile({{"a", 1}}, {{"p", Q::Graphics, {{1, S::ShaderRead}}, true}}).ok, "bad resource");
 check(!rg_compile({{"a", 1}}, {{"p", Q::Graphics, {{0, S::ShaderRead}}, true}}).ok, "read before write");
 check(!rg_compile({{"a", 1}}, {{"p", Q::Compute, {{0, S::RenderTarget}}, true}}).ok, "compute render target");
 check(!rg_compile({{"a", 1, true}}, {{"p", Q::Graphics, {{0, S::ShaderRead}, {0, S::RenderTarget}}}}).ok,
       "feedback loop");
 check(!rg_compile({{"a", 1, true, S::Present}}, {{"p", Q::Compute, {{0, S::UnorderedAccess}}}}).ok,
       "compute cannot leave present");
 check(rg_compile({}, {}).ok, "empty graph");
}

void random_graphs() {
 std::mt19937 rng(20261225);
 const S graphics[] = {S::ShaderRead, S::CopySource, S::CopyDest, S::UnorderedAccess,
                       S::PixelRead, S::RenderTarget, S::DepthRead, S::DepthWrite};
 long compiled = 0, aliased = 0;
 for (int round = 0; round < 20000; ++round) {
  std::vector<RgResource> res(1 + rng() % 6);
  for (auto& r : res) r = {"r", 1 + rng() % 100, rng() % 4 == 0, S::Common,
                           static_cast<std::uint8_t>(rng() % 2)};
  for (auto& r : res) {
   if (r.imported && rng() % 2) r.persistent = true;
   else if (rng() % 4 == 0) r.decays = true;
  }
  std::vector<RgPass> passes(1 + rng() % 12);
  std::vector<char> written(res.size(), 0);
  for (auto& p : passes) {
   p.name = "p";
   p.queue = rng() % 3 == 0 ? Q::Compute : Q::Graphics;
   p.side_effect = rng() % 4 == 0;
   for (std::uint32_t r = 0; r < res.size(); ++r) {
    if (rng() % 3) continue;
    const S s = graphics[rng() % (p.queue == Q::Compute ? 4 : 8)];
    if (!rg_is_write(s) && !written[r] && !res[r].imported) continue;
    p.accesses.push_back({r, s});
    if (rg_is_write(s)) written[r] = 1;
   }
  }
  const auto plan = rg_compile(res, passes);
  if (!plan.ok) { check(!plan.error.empty(), "refusal has a reason"); continue; }
  ++compiled;
  const std::size_t n = plan.steps.size();
  // Independent happens-before: queue order and fence waits, transitively closed.
  std::vector<std::vector<char>> hb(n, std::vector<char>(n, 0));
  for (std::size_t i = 0; i < n; ++i) {
   for (std::size_t j = 0; j < i; ++j)
    if (plan.steps[j].queue == plan.steps[i].queue) hb[i][j] = 1;
   for (auto w : plan.steps[i].waits) {
    check(w < i && plan.steps[w].queue != plan.steps[i].queue, "wait targets earlier other-queue step");
    hb[i][w] = 1;
   }
   for (std::size_t j = i; j-- > 0;)
    if (hb[i][j]) for (std::size_t k = 0; k < j; ++k) if (hb[j][k]) hb[i][k] = 1;
  }
  // Conflicting uses must be ordered.
  for (std::size_t i = 0; i < n; ++i)
   for (std::size_t j = 0; j < i; ++j)
    for (auto a : passes[plan.steps[i].pass].accesses)
     for (auto b : passes[plan.steps[j].pass].accesses)
      if (a.resource == b.resource &&
          (rg_is_write(a.state) || rg_is_write(b.state) || (a.state != b.state && !res[a.resource].decays)))
       check(hb[i][j] != 0, "hazard ordered");
  // Replay barriers in submission order.
  std::vector<S> state(res.size(), S::Common);
  const auto apply = [&](const RgStep& st, const std::vector<RgBarrier>& bs) {
   for (const auto& b : bs) {
    if (st.queue == Q::Compute)
     check(!rg_graphics_only(b.before) && !rg_graphics_only(b.after), "legal compute barrier");
    if (b.kind != RgBarrierKind::Transition) continue;
    check(state[b.resource] == b.before, "barrier before-state");
    state[b.resource] = b.after;
   }
  };
  // A trailing barrier must wait for every earlier user of its resource.
  for (std::size_t i = 0; i < n; ++i)
   for (const auto& b : plan.steps[i].post)
    for (std::size_t j = 0; j < i; ++j)
     for (auto a : passes[plan.steps[j].pass].accesses)
      if (a.resource == b.resource) check(hb[i][j] != 0, "trailing barrier ordered");
  for (const auto& st : plan.steps) {
   apply(st, st.pre);
   for (auto a : passes[st.pass].accesses) check(state[a.resource] == a.state, "state at use");
   apply(st, st.post);
   for (std::size_t r = 0; r < res.size(); ++r)
    if (res[r].decays) state[r] = res[r].initial;
  }
  for (std::size_t r = 0; r < res.size(); ++r) {
   check(state[r] == plan.final_states[r], "final state reported");
   if (!res[r].persistent) check(state[r] == res[r].initial, "state restored");
  }
  // Resources sharing a block never have unordered lifetimes.
  for (const auto& x : plan.placements)
   for (const auto& y : plan.placements) {
    if (x.resource == y.resource || x.block != y.block) continue;
    ++aliased;
    check(res[x.resource].heap_class == res[y.resource].heap_class, "one heap class per block");
    std::vector<std::size_t> ux, uy;
    for (std::size_t i = 0; i < n; ++i)
     for (auto a : passes[plan.steps[i].pass].accesses) {
      if (a.resource == x.resource) ux.push_back(i);
      if (a.resource == y.resource) uy.push_back(i);
     }
    bool xy = true, yx = true;
    for (auto i : ux) for (auto j : uy) { xy = xy && hb[j][i]; yx = yx && hb[i][j]; }
    check(xy || yx, "aliased lifetimes ordered");
   }
  for (const auto& x : plan.placements)
   check(plan.block_bytes[x.block] >= res[x.resource].bytes, "block big enough");
 }
 std::printf("random graphs compiled=%ld aliased_pairs=%ld\n", compiled, aliased);
 check(compiled > 1000 && aliased > 100, "random coverage");
}
}  // namespace

int main() {
 frame_case();
 refusals();
 random_graphs();
 std::printf("lsr_render_graph checks=%ld failures=%ld\n", checks, failures);
 return failures ? 1 : 0;
}
