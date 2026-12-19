#include "../Source/Core/fps_player_checkpoint.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtb::fps;
#define CHECK(x) do { if(!(x)){std::cerr<<"failure line "<<__LINE__<<'\n';std::exit(1);} } while(false)
int main() {
    CampaignProgress campaign;
    CHECK(campaign.configure(1,2,false,{{9,3,true}}));
    const auto mission=campaign.checkpoint(4).value();
    const PlayerCheckpointIdentity id{5,6};
    VitalsRules rules{};
    rules.maximum_shield=25;
    rules.shield_recharge_delay_ms=500;
    PlayerVitals vitals;
    CHECK(vitals.configure_new_match(rules));
    CHECK(vitals.apply_hit(30).status==VitalHitStatus::Applied);
    EquipmentInventory items;
    CHECK(items.equip(6,{9,ItemResource::Unlimited,0,0,0,0}));
    CHECK(items.equip(2,{10,ItemResource::Limited,12,30,4,20}));
    CHECK(items.select(2));
    PlayerCheckpointPosition pos{10,-20,30};
    const auto saved=capture_player_checkpoint(id,mission,vitals,items,pos).value();
    CHECK(vitals.configure_new_match(rules));
    items.clear();pos={};
    const auto allow_pos=[](const PlayerCheckpointPosition& p){return p.x>=0;};
    const auto allow_item=[](const EquipmentItem& i){return i.item_id==9||i.item_id==10;};
    const auto restore=[&](const PlayerCheckpoint& s){
        return restore_player_checkpoint(s,id,mission,vitals,items,pos,allow_pos,allow_item);
    };
    CHECK(restore(saved));
    CHECK(vitals.snapshot().health==95);
    CHECK(vitals.snapshot().shield==0);
    CHECK(vitals.snapshot().recharge_wait_ms==500);
    CHECK(items.selected_slot()==2&&items.count()==2&&items.item(2)->loaded==4);
    CHECK(pos.x==10&&pos.y==-20&&pos.z==30);
    const auto unchanged=[&](){
        CHECK(vitals.snapshot().health==95&&items.count()==2&&items.selected_slot()==2);
        CHECK(items.item(2)->reserve==20&&pos.x==10);
    };
    auto bad=saved;bad.identity.player_id=88;CHECK(!restore(bad));unchanged();
    bad=saved;bad.identity.rules_revision=7;CHECK(!restore(bad));unchanged();
    bad=saved;bad.checkpoint_id=3;CHECK(!restore(bad));unchanged();
    bad=saved;bad.mission_revision=3;CHECK(!restore(bad));unchanged();
    bad=saved;bad.position.x=-1;CHECK(!restore(bad));unchanged();
    bad=saved;bad.position.y=std::numeric_limits<double>::infinity();CHECK(!restore(bad));unchanged();
    bad=saved;bad.vitals.health=std::numeric_limits<double>::quiet_NaN();CHECK(!restore(bad));unchanged();
    bad=saved;bad.vitals.eliminated=true;CHECK(!restore(bad));unchanged();
    bad=saved;bad.vitals.respawn_wait_ms=1;CHECK(!restore(bad));unchanged();
    bad=saved;bad.items[2]->loaded=13;CHECK(!restore(bad));unchanged();
    bad=saved;bad.items[6]->item_id=10;CHECK(!restore(bad));unchanged();
    bad=saved;bad.items[6]->item_id=99;CHECK(!restore(bad));unchanged();
    bad=saved;bad.selected=7;CHECK(!restore(bad));unchanged();
    bad=saved;bad.selected.reset();CHECK(!restore(bad));unchanged();
    CHECK(!capture_player_checkpoint({0,6},mission,vitals,items,pos));
    CHECK(!capture_player_checkpoint(id,mission,vitals,items,{1e10,0,0}));
    CHECK(vitals.apply_hit(200).status==VitalHitStatus::Eliminated);
    items.clear();
    const auto dead=capture_player_checkpoint(id,mission,vitals,items,pos).value();
    CHECK(vitals.configure_new_match(rules));
    CHECK(restore(dead));
    CHECK(vitals.snapshot().eliminated&&vitals.snapshot().respawn_wait_ms==3000);
    CHECK(items.count()==0&&!items.selected_slot());
    CHECK(vitals.tick(1000)&&vitals.tick(1000)&&vitals.tick(1000)&&vitals.can_respawn());
    CHECK(vitals.respawn());
}
