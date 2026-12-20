#include "mtb_fighting_engine.hpp"
#include <cstdlib>
#include <iostream>
#include <memory>
#include <new>
using namespace mtb::fighting::advanced;
namespace {
bool measuring=false;
std::size_t allocations=0;
bool deny(void*,Id,Vec3,Vec3*)noexcept{return false;}
}
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void* operator new(std::size_t n){
 if(measuring)++allocations;
 if(auto p=std::malloc(n?n:1))return p;
 throw std::bad_alloc{};
}
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void operator delete(void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
 auto live=std::make_unique<World>();auto scratch=std::make_unique<World>();
 Id a,b;Move m;m.button=BtnLight;m.active=1;m.recovery=1;m.damage=1;
 if(live->create(1,Mode::TwoD,a)!=Result::Ok||live->create(2,Mode::TwoD,b)!=Result::Ok||
    live->define_move(a,m)!=Result::Ok)return 1;
 auto before=live->checksum();
 if(live->tick_with_workspace(*live)!=Result::Invalid||live->checksum()!=before)return 2;
 live->set_collision_provider({nullptr,deny});
 if(live->tick_with_workspace(*scratch)!=Result::Rejected||live->checksum()!=before||live->frame()!=0)return 3;
 live->set_collision_provider({});
 auto legacy=std::make_unique<World>(*live);
 for(Frame frame=1;frame<=300;++frame){
  live->clear_events();legacy->clear_events();
  Input input{0,0,static_cast<std::uint16_t>(frame%2?BtnLight:0)};
  if(live->submit(a,frame,input)!=Result::Ok||legacy->submit(a,frame,input)!=Result::Ok)return 4;
  measuring=true;
  const auto result=live->tick_with_workspace(*scratch);
  measuring=false;
  if(result!=Result::Ok||legacy->tick()!=Result::Ok||live->checksum()!=legacy->checksum())return 5;
 }
 if(allocations!=0)return 6;
 std::cout<<"300 equivalent ticks; workspace tick ordinary allocations="<<allocations<<"; World bytes="<<sizeof(World)<<'\n';
 return 0;
}
