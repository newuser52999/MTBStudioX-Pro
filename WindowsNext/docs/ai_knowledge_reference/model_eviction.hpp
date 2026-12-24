// C++20 reference policy; caller holds existing model registry lock.
#pragma once
#include <cstdint>
#include <span>
#include <optional>
namespace mtb::knowledge {
struct ModelResidency {
 std::uint64_t id, bytes, last_used_tick;
 std::uint32_t active_users;
 bool pinned, transitioning;
};
inline std::optional<std::uint64_t> eviction_candidate(
 std::span<const ModelResidency> models, std::uint64_t now,
 std::uint64_t min_idle_ticks) noexcept {
 if(models.size()>256) return {};
 const ModelResidency* best=nullptr;
 for(const auto& m:models){
  if(m.active_users || m.pinned || m.transitioning || !m.bytes ||
     m.last_used_tick>now || now-m.last_used_tick<min_idle_ticks) continue;
  if(!best || m.last_used_tick<best->last_used_tick ||
     (m.last_used_tick==best->last_used_tick &&
      (m.bytes>best->bytes || (m.bytes==best->bytes && m.id<best->id)))) best=&m;
 }
 if(best) return best->id;
 return {};
}
}
// Caller must atomically mark selected model transitioning under registry lock,
// await backend completion before freeing memory, and release the UMA lease only
// after actual unload. IDs must be unique. This policy does not unload models.
