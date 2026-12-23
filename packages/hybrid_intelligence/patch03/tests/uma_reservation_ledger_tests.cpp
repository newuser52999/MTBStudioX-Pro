#include "mtbx/hi/uma_reservation_ledger.hpp"
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>
namespace { int checks=0, failures=0; void check(bool ok,const char* expr,int line){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL line %d: %s\n",line,expr);}} }
#define CHECK(x) check((x),#x,__LINE__)
int main() {
 using namespace mtbx::hi::patch03;
 static_assert(!std::is_copy_constructible_v<UmaReservationToken>);
 static_assert(std::is_nothrow_move_constructible_v<UmaReservationToken>);
 UmaReservationLedger ledger(1024u,2u);
 auto a=ledger.try_reserve(400u,"model-a",RetirementPolicy::FenceTracked);
 CHECK(a.active()); CHECK(a.bytes()==400u); CHECK(ledger.snapshot().in_use_bytes==400u);
 auto b=ledger.try_reserve(624u,"exact-fit"); CHECK(b.active()); CHECK(ledger.snapshot().in_use_bytes==1024u);
 auto full=ledger.try_reserve(1u,"over-capacity"); CHECK(!full.active()); CHECK(ledger.snapshot().rejected_reservations==1u);
 CHECK(a.release_once(9u)); CHECK(!a.active()); CHECK(!a.release_once(9u));
 CHECK(ledger.snapshot().in_use_bytes==1024u); CHECK(ledger.snapshot().pending_release_bytes==400u);
 ledger.complete_fence(8u); CHECK(ledger.snapshot().in_use_bytes==1024u);
 ledger.complete_fence(9u); CHECK(ledger.snapshot().in_use_bytes==624u); CHECK(ledger.snapshot().pending_release_bytes==0u);
 CHECK(b.release_once(0u)); CHECK(ledger.snapshot().in_use_bytes==0u);
 auto zero=ledger.try_reserve(0u,"zero"); CHECK(!zero.active());
 auto huge=ledger.try_reserve(std::numeric_limits<std::uint64_t>::max(),"overflow"); CHECK(!huge.active());
 CHECK(ledger.snapshot().peak_bytes==1024u);
 auto c=ledger.try_reserve(100u,"slot-1"); auto d=ledger.try_reserve(100u,"slot-2"); auto e=ledger.try_reserve(100u,"slot-3");
 CHECK(c.active()&&d.active()); CHECK(!e.active()); CHECK(ledger.snapshot().active_reservations==2u);
 CHECK(c.release_once(0u)); CHECK(d.release_once(0u));
 auto first=ledger.try_reserve(64u,"generation-1"); UmaReservationToken moved(std::move(first));
 CHECK(!first.active()&&moved.active()); CHECK(moved.release_once(0u));
 auto second=ledger.try_reserve(64u,"generation-2"); CHECK(second.active()); CHECK(!first.release_once(0u));
 CHECK(ledger.snapshot().in_use_bytes==64u); CHECK(second.release_once(0u));
 { auto quarantined=ledger.try_reserve(128u,"quarantine",RetirementPolicy::FenceTracked); CHECK(quarantined.active()); }
 CHECK(ledger.snapshot().in_use_bytes==128u); CHECK(ledger.snapshot().pending_release_bytes==128u);
 ledger.complete_fence(std::numeric_limits<std::uint64_t>::max()); CHECK(ledger.snapshot().in_use_bytes==0u);
 UmaReservationToken orphan;
 { UmaReservationLedger short_lived(256u); orphan=short_lived.try_reserve(128u,"orphan"); CHECK(orphan.active()); }
 CHECK(orphan.release_once(0u)); CHECK(!orphan.active());
 UmaReservationLedger concurrent(4096u,64u); std::atomic<int> successes{0}; std::vector<std::thread> workers;
 for(int i=0;i<16;++i) workers.emplace_back([&concurrent,&successes](){for(int j=0;j<100;++j){
  auto token=concurrent.try_reserve(16u,"thread"); if(token.active()){++successes;(void)token.release_once(0u);}
 }});
 for(auto& worker:workers) worker.join();
 CHECK(successes.load()==1600); CHECK(concurrent.snapshot().in_use_bytes==0u);
 CHECK(concurrent.snapshot().active_reservations==0u);
 std::printf("uma_reservation_ledger_tests: %d/%d passed (%d failed)\n",checks-failures,checks,failures);
 return failures==0?0:1;
}
