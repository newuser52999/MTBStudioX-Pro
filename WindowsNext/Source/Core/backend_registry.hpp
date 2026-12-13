#pragma once
#include <array>
#include <functional>
namespace mtb {
enum class Backend { DirectX12,Vulkan,OpenGL,MTBLSR,MTBX1,MTBX2,MTBX3,PhysX,Count };
enum class Activation { Unregistered,Unavailable,Failed,Active,AlreadyActive,Busy,Invalid };
class Registry {
 struct Entry { std::function<bool()> ready,start; std::function<void()> stop; };
 std::array<Entry,static_cast<unsigned>(Backend::Count)> entries{};
 Backend active=Backend::Count;
 static bool valid(Backend b){return static_cast<unsigned>(b)<static_cast<unsigned>(Backend::Count);}
public:
 bool add(Backend b,std::function<bool()> ready,std::function<bool()> start,std::function<void()> stop){
  if(!valid(b)||!ready||!start||!stop||active==b)return false;
  auto& entry=entries[static_cast<unsigned>(b)];
  if(entry.start)return false; // A provider registration is immutable once installed.
  entry={ready,start,stop};return true;
 }
 Activation probe(Backend b)const{
  if(!valid(b))return Activation::Invalid;
  if(active==b)return Activation::AlreadyActive;
  const auto& e=entries[static_cast<unsigned>(b)];
  if(!e.start)return Activation::Unregistered;
  try{return e.ready()?Activation::Active:Activation::Unavailable;}catch(...){return Activation::Failed;}
 }
 Activation activate(Backend b){
  if(!valid(b))return Activation::Invalid;
  if(active==b)return Activation::AlreadyActive;
  if(active!=Backend::Count)return Activation::Busy;
  auto& e=entries[static_cast<unsigned>(b)];
  if(!e.start)return Activation::Unregistered;
  try{if(!e.ready())return Activation::Unavailable;if(!e.start())return Activation::Failed;}catch(...){return Activation::Failed;}
  active=b;return Activation::Active;
 }
 bool deactivate(){if(active==Backend::Count)return true;try{entries[static_cast<unsigned>(active)].stop();}catch(...){return false;}active=Backend::Count;return true;}
 Backend current()const{return active;}
};
}
