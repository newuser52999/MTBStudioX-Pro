#include "memory_reservation.hpp"
#include <array>
#include <atomic>
#include <thread>
int main(){
 using mtb::knowledge::MemoryReservation;
 MemoryReservation pool(64);
 if(pool.acquire(0)||pool.acquire(65)) return 1;
 {auto a=pool.acquire(64); if(!a||pool.acquire(1)||pool.used()!=64) return 2;}
 if(pool.used()!=0) return 3;
 std::atomic<unsigned> failures{0};
 std::atomic<unsigned> active{0};
 {
 std::array<std::jthread,8> workers;
 for(auto& w:workers) w=std::jthread([&]{
  for(unsigned i=0;i<10000;++i){
   auto lease=pool.acquire(16);
   if(!lease) continue;
   if(active.fetch_add(1)>=4) ++failures;
   std::this_thread::yield();
   active.fetch_sub(1);
  }
 });
 }
 if(failures.load()||pool.used()!=0||active.load()!=0) return 4;
 return 0;
}
