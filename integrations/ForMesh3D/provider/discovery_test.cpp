#include "discovery.hpp"
#include <cassert>
#include <stdexcept>
using namespace mtb::formesh;
int main(){
 int calls=0;
 Get ok=[&](const std::string& u,auto t){++calls;assert(t.count()==1500);if(u.find("health")!=std::string::npos)return Reply{200,"ok"};if(u.find("openapi")!=std::string::npos)return Reply{200,"{\"openapi\":\"3.0.0\"}"};if(u.find("models")!=std::string::npos)return Reply{200,"{\"models\":[{\"id\":\"example\"}]}"};return Reply{200,"[\"mesh\",\"texture\"]"};};
 assert(discover(ok,false).status==DiscoveryStatus::Disabled && calls==0);
 const auto d=discover(ok,true);assert(d.status==DiscoveryStatus::Available && calls==4);assert(d.models_json.find("example")!=std::string::npos);
 assert(discover([](auto,auto){return Reply{503,""};},true).status==DiscoveryStatus::Offline);
 assert(discover([](const std::string& u,auto){return Reply{200,u.find("openapi")!=std::string::npos?"{" : "{}"};},true).status==DiscoveryStatus::InvalidResponse);
 assert(discover([](const std::string& u,auto){return Reply{200,u.find("models")!=std::string::npos?"{bad}" : "{}"};},true).status==DiscoveryStatus::InvalidResponse);
 assert(discover([](auto,auto)->Reply{throw std::runtime_error("down");},true).status==DiscoveryStatus::Offline);
 assert(detail::JsonSyntax("{\"a\":[true,false,null,-2.4e3,\"test\\u1234\"]}").valid());
 assert(!detail::JsonSyntax("{\"a\": 1,}").valid());
 assert(!detail::JsonSyntax("[1,,2]").valid());
 assert(!detail::JsonSyntax("{\"a\":01}").valid());
}
