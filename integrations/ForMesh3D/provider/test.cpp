#include "provider.hpp"
#include <cassert>
#include <stdexcept>
using namespace mtb::formesh;
int main(){int calls=0; Get ok=[&](const std::string& u,auto t){++calls;assert(t.count()==1500);return Reply{200,u};};assert(Provider(ok).probe()==State::Disabled);assert(calls==0);assert(Provider(ok,true).probe()==State::Reachable);assert(calls==2);assert(Provider([](auto,auto){return Reply{503,""};},true).probe()==State::Offline);assert(Provider([](auto u,auto){return Reply{u.find("openapi")!=std::string::npos?404:200,""};},true).probe()==State::SchemaUnavailable);assert(Provider([](auto,auto)->Reply{throw std::runtime_error("offline");},true).probe()==State::Offline);}
