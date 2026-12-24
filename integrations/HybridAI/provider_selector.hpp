#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>
namespace mtb::ai {
enum class Provider { None, LocalNpu, LocalGpu, LocalCpu, Claude, Qwen, DeepSeek, Gemini };

inline const char* provider_name(Provider id) noexcept {
 switch(id) {
  case Provider::None: return "none";
  case Provider::LocalNpu: return "local-npu";
  case Provider::LocalGpu: return "local-gpu";
  case Provider::LocalCpu: return "local-cpu";
  case Provider::Claude: return "claude";
  case Provider::Qwen: return "qwen";
  case Provider::DeepSeek: return "deepseek";
  case Provider::Gemini: return "gemini";
 }
 return "unknown";
}
inline bool is_local_provider(Provider id) noexcept {
 return id==Provider::LocalNpu||id==Provider::LocalGpu||id==Provider::LocalCpu;
}
inline bool is_external_provider(Provider id) noexcept {
 return id==Provider::Claude||id==Provider::Qwen||id==Provider::DeepSeek||id==Provider::Gemini;
}
struct Capability { Provider provider; bool enabled; bool ready; bool supports_task; };
struct Policy { bool online=false; bool paid=false; bool external_data=false; };
struct ProviderHealth {
 unsigned consecutive_failures=0;
 std::uint64_t cooldown_until_tick=0;
};

class ProviderHealthTracker {
 std::unordered_map<int,ProviderHealth> state_;
 unsigned failure_threshold_=2;
 std::uint64_t cooldown_ticks_=30;
public:
 explicit ProviderHealthTracker(unsigned failure_threshold=2,std::uint64_t cooldown_ticks=30)
  : failure_threshold_(failure_threshold?failure_threshold:1),cooldown_ticks_(cooldown_ticks) {}
 void record_success(Provider id) {
  state_.erase(static_cast<int>(id));
 }
 void record_failure(Provider id,std::uint64_t now_tick) {
  auto& entry=state_[static_cast<int>(id)];
  ++entry.consecutive_failures;
  if(entry.consecutive_failures>=failure_threshold_){
   entry.cooldown_until_tick=now_tick+cooldown_ticks_;
  }
 }
 bool in_cooldown(Provider id,std::uint64_t now_tick)const {
  const auto it=state_.find(static_cast<int>(id));
  if(it==state_.end())return false;
  return it->second.consecutive_failures>=failure_threshold_&&now_tick<it->second.cooldown_until_tick;
 }
 unsigned failures(Provider id)const {
  const auto it=state_.find(static_cast<int>(id));
  return it==state_.end()?0u:it->second.consecutive_failures;
 }
 void reset(){state_.clear();}
};

inline bool provider_allowed(const Capability& c,Policy p) {
 if(c.provider==Provider::None||!c.enabled||!c.ready||!c.supports_task)return false;
 if(is_external_provider(c.provider)&&!(p.online&&p.paid&&p.external_data))return false;
 return true;
}

inline Provider select(const std::vector<Capability>& caps, Policy p={}, Provider preferred=Provider::None) {
 auto allowed=[&](Provider id){
  if(id==Provider::None)return false;
  for(const auto& c:caps)if(c.provider==id&&provider_allowed(c,p))return true;
  return false;
 };
 if(preferred!=Provider::None && allowed(preferred))return preferred;
 for(auto id:{Provider::LocalNpu,Provider::LocalGpu,Provider::LocalCpu})if(allowed(id))return id;
 return Provider::None;
}

inline Provider select_resilient(const std::vector<Capability>& caps,const ProviderHealthTracker& health,
                                 std::uint64_t now_tick,Policy p={},Provider preferred=Provider::None) {
 auto available=[&](Provider id){
  if(id==Provider::None||health.in_cooldown(id,now_tick))return false;
  for(const auto& c:caps)if(c.provider==id&&provider_allowed(c,p))return true;
  return false;
 };
 if(preferred!=Provider::None&&available(preferred))return preferred;
 for(auto id:{Provider::LocalNpu,Provider::LocalGpu,Provider::LocalCpu})if(available(id))return id;
 return Provider::None;
}
inline Provider select_external_resilient(const std::vector<Capability>& caps,
                                          const ProviderHealthTracker& health,
                                          std::uint64_t now_tick,Policy p={},
                                          Provider preferred=Provider::None) {
 auto available=[&](Provider id){
  if(!is_external_provider(id)||health.in_cooldown(id,now_tick))return false;
  for(const auto& c:caps)if(c.provider==id&&provider_allowed(c,p))return true;
  return false;
 };
 if(preferred!=Provider::None&&available(preferred))return preferred;
 // Stable default research-provider order; callers can explicitly prefer another provider.
 for(auto id:{Provider::Qwen,Provider::DeepSeek,Provider::Gemini,Provider::Claude})
  if(available(id))return id;
 return Provider::None;
}

}
