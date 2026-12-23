#include "mtbx/hi/uma_reservation_ledger.hpp"
#include <cstdio>
#include <cstdint>
#include <limits>
#include <utility>
namespace { int checks=0, failures=0; void check(bool ok,const char* expr,int line){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL line %d: %s\n",line,expr);}} }
#define CHECK(x) check((x),#x,__LINE__)
int main(){
 using mtbx::hi::patch03::UmaReservationLedger; using mtbx::hi::patch03::UmaReservationToken;
 UmaReservationLedger ledger(1024u); auto a=ledger.try_reserve(400u,"model-a");
 CHECK(a.active()); CHECK(ledger.snapshot().in_use_bytes==400u); auto b=ledger.try_reserve(700u,"model-b");
 CHECK(!b.active()); CHECK(ledger.snapshot().rejected_reservations==1u);
 CHECK(a.release_once(9u)); CHECK(!a.release_once(9u)); CHECK(ledger.snapshot().in_use_bytes==400u);
 CHECK(ledger.snapshot().pending_release_bytes==400u); ledger.complete_fence(8u); CHECK(ledger.snapshot().in_use_bytes==400u);
 ledger.complete_fence(9u); CHECK(ledger.snapshot().in_use_bytes==0u); CHECK(ledger.snapshot().pending_release_bytes==0u);
 UmaReservationToken orphan; { UmaReservationLedger short_lived(256u); orphan=short_lived.try_reserve(128u,"orphan"); CHECK(orphan.active()); }
 CHECK(orphan.release_once(0u)); CHECK(!orphan.active());
 auto c=ledger.try_reserve(128u,"move"); UmaReservationToken moved(std::move(c)); CHECK(!c.active()); CHECK(moved.active());
 CHECK(moved.release_once(0u)); CHECK(ledger.snapshot().in_use_bytes==0u);
 auto d=ledger.try_reserve(0u,"zero"); CHECK(!d.active()); auto e=ledger.try_reserve(std::numeric_limits<std::uint64_t>::max(),"overflow");
 CHECK(!e.active()); CHECK(ledger.snapshot().peak_bytes==400u);
 std::printf("uma_reservation_ledger_tests: %d/%d passed (%d failed)\n",checks-failures,checks,failures); return failures==0?0:1;
}