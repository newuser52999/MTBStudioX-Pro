#include "../Source/Core/fps_player_vitals.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtb::fps;
static void require(bool ok,const char* message) {
    if (!ok) { std::cerr<<message<<'\n'; std::exit(1); }
}
static bool near(double a,double b) { return std::abs(a-b)<1e-9; }
static bool same(VitalsSnapshot a,VitalsSnapshot b) {
    return a.health==b.health&&a.shield==b.shield&&
           a.recharge_wait_ms==b.recharge_wait_ms&&a.respawn_wait_ms==b.respawn_wait_ms&&
           a.protection_ms==b.protection_ms&&a.eliminated==b.eliminated;
}
int main() {
    PlayerVitals vitals;
    require(vitals.snapshot().health==100&&vitals.snapshot().shield==0,"default classic health");
    require(!vitals.respawn(),"living player cannot respawn");
    auto hit=vitals.apply_hit(25);
    require(hit.status==VitalHitStatus::Applied&&near(hit.health_removed,25)&&
            near(vitals.snapshot().health,75),"health-only damage");
    require(near(vitals.restore_health(99),25)&&near(vitals.snapshot().health,100),"heal capped");
    require(vitals.restore_shield(5)==0,"disabled shield");
    VitalsRules rules;
    rules.maximum_shield=50;
    rules.shield_recharge_per_second=20;
    rules.shield_recharge_delay_ms=750;
    rules.respawn_delay_ms=1250;
    rules.spawn_protection_ms=250;
    require(vitals.configure_new_match(rules),"configure shield mode");
    hit=vitals.apply_hit(50);
    require(hit.status==VitalHitStatus::IgnoredProtected&&vitals.snapshot().shield==50,"spawn immunity");
    require(vitals.tick(249)&&vitals.snapshot().protection_ms==1,"protection timer");
    require(vitals.apply_hit(10).status==VitalHitStatus::IgnoredProtected,"last protected ms");
    require(vitals.tick(1),"protection expiry");
    hit=vitals.apply_hit(30);
    require(hit.status==VitalHitStatus::Applied&&near(hit.shield_removed,30)&&
            near(hit.health_removed,0)&&near(vitals.snapshot().shield,20),"shield first");
    require(vitals.tick(500)&&near(vitals.snapshot().shield,20),"recharge waits");
    require(vitals.tick(500)&&near(vitals.snapshot().shield,25),"partial tick after delay");
    hit=vitals.apply_hit(45);
    require(near(hit.shield_removed,25)&&near(hit.health_removed,20)&&
            near(vitals.snapshot().health,80)&&vitals.snapshot().recharge_wait_ms==750,
            "shield overflow and renew delay");
    require(near(vitals.restore_shield(500),50)&&near(vitals.snapshot().shield,50),"shield pickup capped");
    require(vitals.tick(1000)&&near(vitals.snapshot().shield,50),"shield regen capped");
    hit=vitals.apply_hit(1e300);
    require(hit.status==VitalHitStatus::Eliminated&&near(hit.health_removed,80)&&
            near(hit.shield_removed,50)&&vitals.snapshot().eliminated,"elimination and overkill");
    auto dead=vitals.snapshot();
    require(vitals.apply_hit(1).status==VitalHitStatus::IgnoredEliminated&&
            same(dead,vitals.snapshot())&&vitals.restore_health(50)==0&&
            vitals.restore_shield(50)==0,"dead cannot mutate via hit or pickups");
    require(!vitals.respawn()&&vitals.tick(1000)&&!vitals.can_respawn(),"respawn delay");
    require(vitals.tick(249)&&!vitals.can_respawn()&&vitals.tick(1)&&vitals.can_respawn(),"exact timer");
    require(vitals.respawn()&&vitals.snapshot().health==100&&vitals.snapshot().shield==50&&
            vitals.snapshot().protection_ms==250&&!vitals.snapshot().eliminated,"respawn reset");

    auto before=vitals.snapshot();
    for(double invalid:{0.0,-1.0,std::numeric_limits<double>::infinity(),
                        std::numeric_limits<double>::quiet_NaN()}) {
        require(vitals.apply_hit(invalid).status==VitalHitStatus::Invalid&&
                vitals.restore_health(invalid)==0&&vitals.restore_shield(invalid)==0&&
                same(before,vitals.snapshot()),"invalid input atomic");
    }
    require(!vitals.tick(1001)&&same(before,vitals.snapshot()),"oversized tick atomic");
    VitalsRules bad=rules;bad.maximum_health=0;
    require(!vitals.configure_new_match(bad)&&same(before,vitals.snapshot()),"invalid rules atomic");
    bad=rules;bad.shield_recharge_delay_ms=600001;
    require(!vitals.configure_new_match(bad)&&same(before,vitals.snapshot()),"invalid timer");

    rules.spawn_protection_ms=0;rules.respawn_enabled=false;
    require(vitals.configure_new_match(rules),"single-life mode");
    require(vitals.apply_hit(1000).status==VitalHitStatus::Eliminated,"single life eliminate");
    require(vitals.tick(1000)&&vitals.tick(1000)&&!vitals.can_respawn()&&!vitals.respawn(),"no respawn");

    // Compare split and combined simulation time across the recharge boundary.
    rules.respawn_enabled=true;
    PlayerVitals a,b;
    require(a.configure_new_match(rules)&&b.configure_new_match(rules),"split setup");
    require(a.apply_hit(40).status==VitalHitStatus::Applied&&
            b.apply_hit(40).status==VitalHitStatus::Applied,"split hit");
    require(a.tick(1000)&&b.tick(333)&&b.tick(334)&&b.tick(333),"split advance");
    require(near(a.snapshot().shield,b.snapshot().shield)&&
            a.snapshot().recharge_wait_ms==b.snapshot().recharge_wait_ms,"split equivalence");

    // Sweep input damage values, including every shield/health boundary.
    for(int shield=0;shield<=50;++shield) {
        rules.maximum_shield=static_cast<double>(shield);
        for(int amount=1;amount<=160;++amount) {
            require(vitals.configure_new_match(rules),"sweep reset");
            const auto result=vitals.apply_hit(static_cast<double>(amount));
            const auto state=vitals.snapshot();
            require(near(result.shield_removed,(std::min)(shield,amount))&&
                    near(result.health_removed,(std::min)(100,(std::max)(0,amount-shield)))&&
                    state.health>=0&&state.health<=100&&state.shield>=0&&state.shield<=shield&&
                    state.eliminated==(amount>=100+shield),"sweep conservation and bounds");
        }
    }
    return 0;
}
