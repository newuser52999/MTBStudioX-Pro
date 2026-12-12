#pragma once
#include <vector>
namespace mtb::ai {
enum class Provider { None, LocalNpu, LocalGpu, LocalCpu, Claude };
struct Capability { Provider provider; bool enabled; bool ready; bool supports_task; };
struct Policy { bool online=false; bool paid=false; bool external_data=false; };
inline Provider select(const std::vector<Capability>& caps, Policy p={}, Provider preferred=Provider::None) {
 auto allowed=[&](Provider id){if(id==Provider::None)return false;if(id==Provider::Claude&&!(p.online&&p.paid&&p.external_data))return false;for(const auto& c:caps)if(c.provider==id&&c.enabled&&c.ready&&c.supports_task)return true;return false;};
 if(preferred!=Provider::None && allowed(preferred))return preferred;
 for(auto id:{Provider::LocalNpu,Provider::LocalGpu,Provider::LocalCpu})if(allowed(id))return id;
 return Provider::None;
}
}
