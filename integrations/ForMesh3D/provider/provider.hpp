#pragma once
#include <string>
#include <functional>
#include <chrono>
namespace mtb::formesh {
struct Reply { int status=0; std::string body; };
using Get = std::function<Reply(const std::string&,std::chrono::milliseconds)>;
enum class State { Disabled, Offline, SchemaUnavailable, Reachable };
class Provider {
 bool enabled_; Get get_;
public:
 explicit Provider(Get get, bool enabled=false):enabled_(enabled),get_(std::move(get)){}
 State probe() const noexcept {
  if(!enabled_) return State::Disabled;
  try {
   auto h=get_("http://localhost:7842/api/v1/system/health",std::chrono::milliseconds(1500));
   if(h.status!=200) return State::Offline;
   auto s=get_("http://localhost:7842/openapi.json",std::chrono::milliseconds(1500));
   return s.status==200 && !s.body.empty()?State::Reachable:State::SchemaUnavailable;
  } catch(...) { return State::Offline; }
 }
};
}
