#pragma once
// MTB LSR render graph: pass culling, hazard ordering, state barriers,
// graphics/async-compute fence waits and transient memory aliasing.
// API-neutral CPU scheduling only: it records no GPU commands. Original code.
//
// Contract
// - Passes are declared in a valid serial order; a read sees the latest earlier write.
// - A write replaces the whole resource. A pass that keeps old contents
//   (blending, partial update) must list the resource as a read as well,
//   using the same state.
// - Each queue runs its passes in declared order. `waits` name the pass on the
//   other queue whose fence must be reached first.
// - Resources return to their initial state at the end of the frame, except
//   `persistent` imports, which keep their last state (see final_states), and
//   `decays` resources (D3D12 buffers), which the API resets after every step.
//   The caller must also fence one frame against the next.
// - ShaderRead means non-pixel shader access; PixelRead is graphics-only.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mtb::lsr {

enum class RgQueue : std::uint8_t { Graphics, Compute };
enum class RgState : std::uint8_t {
 Common, ShaderRead, CopySource, CopyDest, UnorderedAccess,
 PixelRead, RenderTarget, DepthRead, DepthWrite, Present
};
inline bool rg_is_write(RgState s) {
 return s == RgState::CopyDest || s == RgState::UnorderedAccess ||
        s == RgState::RenderTarget || s == RgState::DepthWrite;
}
inline bool rg_graphics_only(RgState s) { return s >= RgState::PixelRead; }

struct RgResource {
 std::string name;
 std::uint64_t bytes = 0;
 bool imported = false;               // owned outside the graph; never aliased
 RgState initial = RgState::Common;
 std::uint8_t heap_class = 0;       // only equal classes may share memory
 bool persistent = false;           // imported only: state carries to the next frame
 bool decays = false;               // back to `initial` after every step (buffers)
};
struct RgAccess { std::uint32_t resource = 0; RgState state = RgState::Common; };
struct RgPass {
 std::string name;
 RgQueue queue = RgQueue::Graphics;
 std::vector<RgAccess> accesses;      // read and write of one resource: two entries
 bool side_effect = false;            // never culled
};

enum class RgBarrierKind : std::uint8_t { Transition, Uav, Alias };
struct RgBarrier {
 RgBarrierKind kind = RgBarrierKind::Transition;
 std::uint32_t resource = 0;
 RgState before = RgState::Common, after = RgState::Common;
};
struct RgStep {
 std::uint32_t pass = 0;              // index into the declared passes
 RgQueue queue = RgQueue::Graphics;
 std::vector<std::uint32_t> waits;    // step indices on the other queue
 std::vector<RgBarrier> pre, post;    // recorded on this step's queue
};
struct RgPlacement { std::uint32_t resource = 0, block = 0; };
struct RgPlan {
 bool ok = false;
 std::string error;
 std::vector<RgStep> steps;
 std::vector<RgPlacement> placements; // live transient resources only
 std::vector<std::uint64_t> block_bytes;
 std::vector<RgState> final_states;   // state of each resource after the frame
};

inline RgPlan rg_compile(const std::vector<RgResource>& resources, const std::vector<RgPass>& passes) {
 constexpr std::uint32_t none = 0xffffffffu;
 RgPlan plan;
 const auto fail = [&](std::string why) { RgPlan p; p.error = std::move(why); return p; };
 const std::size_t np = passes.size(), nr = resources.size();
 if (np >= none || nr >= none) return fail("graph too large");
 for (const auto& r : resources)
  if (r.persistent && (!r.imported || r.decays)) return fail(r.name + ": only an imported texture can persist");

 // Merge each pass's accesses, validate, and record data (read-after-write) edges.
 struct Use { std::uint32_t resource; RgState state; bool read, write; };
 std::vector<std::vector<Use>> uses(np);
 std::vector<std::vector<std::uint32_t>> producers(np);
 std::vector<std::uint32_t> writer(nr, none);
 for (std::size_t i = 0; i < np; ++i) {
  for (const auto& a : passes[i].accesses) {
   if (a.resource >= nr) return fail(passes[i].name + ": unknown resource");
   if (passes[i].queue == RgQueue::Compute && rg_graphics_only(a.state))
    return fail(passes[i].name + ": graphics-only state on the compute queue");
   const bool w = rg_is_write(a.state);
   auto it = std::find_if(uses[i].begin(), uses[i].end(), [&](const Use& u) { return u.resource == a.resource; });
   if (it == uses[i].end()) { uses[i].push_back({a.resource, a.state, !w, w}); continue; }
   // One pass can hold a resource in one state only. UAV and depth writes may also read.
   const bool depth_pair = (it->state == RgState::DepthWrite && a.state == RgState::DepthRead) ||
                           (it->state == RgState::DepthRead && a.state == RgState::DepthWrite);
   if (it->state != a.state && !depth_pair) return fail(passes[i].name + ": conflicting states");
   if (w) it->state = a.state;
   it->read = it->read || !w;
   it->write = it->write || w;
  }
  for (const auto& u : uses[i]) {
   // UnorderedAccess listed once may read old contents, so keep its producer.
   const bool reads = u.read || u.state == RgState::UnorderedAccess;
   if (reads) {
    if (writer[u.resource] != none) producers[i].push_back(writer[u.resource]);
    else if (u.read && !resources[u.resource].imported)
     return fail(passes[i].name + ": reads " + resources[u.resource].name + " before any write");
   }
  }
  for (const auto& u : uses[i]) if (u.write) writer[u.resource] = static_cast<std::uint32_t>(i);
 }

 // Cull: keep side effects, writers of imported resources and their producers.
 std::vector<char> live(np, 0);
 for (std::size_t i = np; i-- > 0;) {
  if (passes[i].side_effect) live[i] = 1;
  for (const auto& u : uses[i]) if (u.write && resources[u.resource].imported) live[i] = 1;
  if (live[i]) for (auto p : producers[i]) live[p] = 1;
 }
 for (std::size_t i = 0; i < np; ++i)
  if (live[i]) {
   RgStep s; s.pass = static_cast<std::uint32_t>(i); s.queue = passes[i].queue;
   plan.steps.push_back(std::move(s));
  }

 // Hazards and barriers. A state change is exclusive, like a write.
 const std::size_t ns = plan.steps.size();
 std::vector<std::vector<std::uint32_t>> deps(ns), users(nr), all_users(nr);
 std::vector<std::uint32_t> owner(nr, none);
 std::vector<RgState> state(nr);
 for (std::size_t r = 0; r < nr; ++r) state[r] = resources[r].initial;
 for (std::uint32_t s = 0; s < ns; ++s) {
  RgStep& step = plan.steps[s];
  for (const auto& u : uses[step.pass]) {
   const std::uint32_t r = u.resource;
   if (resources[r].decays) {
    // Each step starts from the initial state, so only writes order readers.
    if (owner[r] != none) deps[s].push_back(owner[r]);
    if (resources[r].initial != u.state)
     step.pre.push_back({RgBarrierKind::Transition, r, resources[r].initial, u.state});
    if (u.write) {
     deps[s].insert(deps[s].end(), users[r].begin(), users[r].end());
     owner[r] = s; users[r].clear();
    } else users[r].push_back(s);
    all_users[r].push_back(s);
    continue;
   }
   const bool change = state[r] != u.state;
   if (owner[r] != none) deps[s].push_back(owner[r]);
   if (u.write || change) {
    deps[s].insert(deps[s].end(), users[r].begin(), users[r].end());
    if (change) {
     const RgBarrier b{RgBarrierKind::Transition, r, state[r], u.state};
     if (step.queue == RgQueue::Compute && rg_graphics_only(state[r])) {
      // The compute queue cannot leave this state: release it on graphics.
      if (all_users[r].empty())
       return fail(resources[r].name + ": needs a graphics pass before compute use");
      plan.steps[all_users[r].back()].post.push_back(b);
     } else step.pre.push_back(b);
    } else if (u.state == RgState::UnorderedAccess && (!all_users[r].empty() || resources[r].persistent)) {
     step.pre.push_back({RgBarrierKind::Uav, r, u.state, u.state});
    }
    owner[r] = s; users[r].clear(); state[r] = u.state;
   } else users[r].push_back(s);
   all_users[r].push_back(s);
  }
 }

 // Return resources to their initial state after every user has finished.
 for (std::uint32_t r = 0; r < nr; ++r) {
  if (resources[r].persistent || state[r] == resources[r].initial || all_users[r].empty()) continue;
  const std::uint32_t last = all_users[r].back();
  RgStep& step = plan.steps[last];
  if (step.queue == RgQueue::Compute &&
      (rg_graphics_only(resources[r].initial) || rg_graphics_only(state[r])))
   return fail(resources[r].name + ": cannot restore initial state on the compute queue");
  for (auto other : users[r]) if (other != last) deps[last].push_back(other);
  if (owner[r] != last) deps[last].push_back(owner[r]);
  step.post.push_back({RgBarrierKind::Transition, r, state[r], resources[r].initial});
 }

 for (std::size_t r = 0; r < nr; ++r)
  plan.final_states.push_back(resources[r].persistent ? state[r] : resources[r].initial);

 // before[b][a]: step a is guaranteed to finish before step b starts.
 std::vector<std::vector<char>> before(ns, std::vector<char>(ns, 0));
 std::uint32_t previous[2] = {none, none};
 std::uint32_t waited[2] = {0, 0};   // per queue: 1 + newest other-queue step waited on
 for (std::uint32_t s = 0; s < ns; ++s) {
  const int q = static_cast<int>(plan.steps[s].queue);
  std::uint32_t newest = 0;          // 1 + newest cross-queue dependency
  for (auto d : deps[s])
   if (plan.steps[d].queue != plan.steps[s].queue) newest = (std::max)(newest, d + 1);
  if (newest > waited[q]) { plan.steps[s].waits.push_back(newest - 1); waited[q] = newest; }
  const auto inherit = [&](std::uint32_t d) {
   before[s][d] = 1;
   for (std::uint32_t k = 0; k < d; ++k) if (before[d][k]) before[s][k] = 1;
  };
  if (previous[q] != none) inherit(previous[q]);
  for (auto w : plan.steps[s].waits) inherit(w);
  previous[q] = s;
 }

 // Alias memory only when all users of one resource finish before the next starts.
 std::vector<std::vector<std::uint32_t>> blocks;
 for (std::uint32_t s = 0; s < ns; ++s)
  for (const auto& u : uses[plan.steps[s].pass]) {
   const std::uint32_t r = u.resource;
   if (resources[r].imported || all_users[r].front() != s) continue;
   std::size_t chosen = blocks.size();
   for (std::size_t b = 0; b < blocks.size() && chosen == blocks.size(); ++b) {
    bool free = resources[blocks[b].front()].heap_class == resources[r].heap_class;
    for (auto other : blocks[b])
     for (auto x : all_users[other])
      for (auto y : all_users[r]) free = free && before[y][x];
    if (free) chosen = b;
   }
   if (chosen == blocks.size()) { blocks.push_back({}); plan.block_bytes.push_back(0); }
   blocks[chosen].push_back(r);
   plan.block_bytes[chosen] = (std::max)(plan.block_bytes[chosen], resources[r].bytes);
   plan.placements.push_back({r, static_cast<std::uint32_t>(chosen)});
  }
 // Activation barrier for every resident of a shared block, first one included.
 for (const auto& block : blocks)
  if (block.size() > 1)
   for (auto r : block) {
    auto& pre = plan.steps[all_users[r].front()].pre;
    pre.insert(pre.begin(), {RgBarrierKind::Alias, r, resources[r].initial, resources[r].initial});
   }
 plan.ok = true;
 return plan;
}

}  // namespace mtb::lsr
