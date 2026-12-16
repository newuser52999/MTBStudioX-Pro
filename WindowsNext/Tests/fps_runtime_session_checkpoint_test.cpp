#include "../Source/Core/fps_runtime_session_checkpoint.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace mtb::fps;
#define CHECK(x) do{if(!(x)){std::cerr<<"failure line "<<__LINE__<<'\n';std::exit(1);}}while(false)

using Players=std::array<RuntimeSessionPlayer,maximum_checkpoint_players>;

static bool zero_velocity(const RuntimeSessionPlayer& player) {
    const auto v=player.movement.body.velocity;
    return v.x==0.0&&v.y==0.0&&v.z==0.0;
}
static bool same_vec(Vec3 a,Vec3 b) {
    return a.x==b.x&&a.y==b.y&&a.z==b.z;
}
static bool same_player(const RuntimeSessionPlayer& a,const RuntimeSessionPlayer& b) {
    const auto x=a.vitals.snapshot(),y=b.vitals.snapshot();
    const auto& c=a.movement.controller;
    const auto& d=b.movement.controller;
    if(a.identity.player_id!=b.identity.player_id||
       a.identity.rules_revision!=b.identity.rules_revision||
       x.health!=y.health||x.shield!=y.shield||x.eliminated!=y.eliminated||
       x.recharge_wait_ms!=y.recharge_wait_ms||x.respawn_wait_ms!=y.respawn_wait_ms||
       x.protection_ms!=y.protection_ms||a.inventory.selected_slot()!=b.inventory.selected_slot()||
       !same_vec(a.movement.body.foot_position,b.movement.body.foot_position)||
       !same_vec(a.movement.body.velocity,b.movement.body.velocity)||
       a.movement.body.grounded!=b.movement.body.grounded||c.yaw_degrees!=d.yaw_degrees||
       c.pitch_degrees!=d.pitch_degrees||c.view!=d.view||c.previous_jump!=d.previous_jump)
        return false;
    for(std::size_t i=0;i<EquipmentInventory::maximum_slots;++i){
        const auto x_item=a.inventory.item(i),y_item=b.inventory.item(i);
        if(x_item.has_value()!=y_item.has_value())return false;
        if(x_item&&(x_item->item_id!=y_item->item_id||x_item->resource!=y_item->resource||
                    x_item->loaded_capacity!=y_item->loaded_capacity||
                    x_item->reserve_capacity!=y_item->reserve_capacity||
                    x_item->loaded!=y_item->loaded||x_item->reserve!=y_item->reserve))return false;
    }
    return true;
}
static bool same_players(const Players& a,const Players& b) {
    for(std::size_t i=0;i<a.size();++i)if(!same_player(a[i],b[i]))return false;
    return true;
}

int main() {
    CampaignProgress campaign;
    CHECK(campaign.configure(10,20,false,{{30,5,true}}));
    CHECK(campaign.apply(1,30,2)==MissionEventResult::Applied);
    Players live{};
    for(std::size_t i=0;i<live.size();++i) {
        auto& p=live[i];p.identity={100U+i,7};
        CHECK(p.vitals.apply_hit(static_cast<double>(i+1U)).status==VitalHitStatus::Applied);
        CHECK(p.inventory.equip(0,{1000U+i,ItemResource::Unlimited,0,0,0,0}));
        p.movement.body={{static_cast<double>(i)*4.0,2.0,3.0},{1.0,2.0,3.0},true};
        p.movement.controller={360.0+static_cast<double>(i),-20.0+static_cast<double>(i),
                               i%2U==0U?ViewMode::ThirdPerson:ViewMode::FirstPerson,false};
    }
    RuntimeSessionCheckpoint saved{};
    CHECK(capture_runtime_session_checkpoint(campaign,99,live,2,saved));
    CHECK(saved.core.player_count==2&&saved.core.mission.checkpoint_id==99&&
          saved.core.players[1].position.x==4.0&&saved.views[1].yaw_degrees==1.0&&
          saved.views[1].view==ViewMode::FirstPerson);
    CHECK(!capture_runtime_session_checkpoint(campaign,0,live,2,saved)&&
          !capture_runtime_session_checkpoint(campaign,99,live,0,saved)&&
          !capture_runtime_session_checkpoint(campaign,99,live,17,saved)&&
          saved.core.player_count==2);
    auto bad=live;bad[1].identity=bad[0].identity;
    CHECK(!capture_runtime_session_checkpoint(campaign,99,bad,2,saved));
    bad=live;bad[1].movement.body.velocity.y=std::numeric_limits<double>::quiet_NaN();
    CHECK(!capture_runtime_session_checkpoint(campaign,99,bad,2,saved));
    bad=live;bad[1].movement.controller.pitch_degrees=86.0;
    CHECK(!capture_runtime_session_checkpoint(campaign,99,bad,2,saved));
    bad=live;bad[1].movement.controller.view=static_cast<ViewMode>(99);
    CHECK(!capture_runtime_session_checkpoint(campaign,99,bad,2,saved));
    bad=live;bad[1].movement.body.foot_position.z=1000000001.0;
    CHECK(!capture_runtime_session_checkpoint(campaign,99,bad,2,saved));
    bad=live;bad[1].tuning.eye_height=4.0;
    CHECK(!capture_runtime_session_checkpoint(campaign,99,bad,2,saved));
    CHECK(saved.core.player_count==2&&saved.views[1].yaw_degrees==1.0);

    // The base records remain compatible with the existing v1 codec.
    EncodedSessionCheckpoint v1{};
    CHECK(encode_session_checkpoint(campaign,saved.core.mission.checkpoint_id,
                                   saved.core.players,saved.core.player_count,v1));
    CampaignProgress target;
    CHECK(target.configure(10,20,false,{{30,5,true}}));
    SessionCheckpoint core_readback{};
    CHECK(decode_session_checkpoint(v1,target,core_readback)&&
          core_readback.player_count==2&&core_readback.players[1].position.x==4.0);
    // v1 intentionally has no saved view; do not fabricate one on decode.

    // Reordered and mutated live players, stale velocity, contact, input.
    std::swap(live[0],live[1]);
    for(std::size_t i=0;i<2;++i){
        auto& p=live[i];
        CHECK(p.vitals.configure_new_match(p.vitals.rules()));
        p.inventory.clear();p.movement.body={{99,99,99},{9,8,7},true};
        p.movement.controller={90,30,ViewMode::FirstPerson,false};
    }
    const auto before=live;
    RuntimeRestoreFrame frame{};
    frame.count=7;frame.players[0].identity={999,999};
    frame.players[0].camera.position={9,9,9};
    const auto unchanged=[&](){
        return target.last_event_sequence()==0&&same_players(live,before)&&
               frame.count==7&&frame.players[0].identity.player_id==999&&
               same_vec(frame.players[0].camera.position,{9,9,9});
    };
    unsigned batch_calls=0,camera_calls=0;
    const auto allow_spawn=[&](const RuntimeSpawnBatch& batch)
        ->std::optional<RuntimeSpawnGrounding>{
        ++batch_calls;
        CHECK(batch.mission_id==10&&batch.mission_revision==20&&batch.checkpoint_id==99&&
              batch.count==2&&batch.players[0].identity.player_id==101&&
              batch.players[1].identity.player_id==100&&
              same_vec(batch.players[0].foot_position,{4,2,3})&&
              same_vec(batch.players[1].foot_position,{0,2,3})&&
              batch.players[0].eye_height==1.65&&batch.players[1].shape.valid());
        RuntimeSpawnGrounding grounding{};grounding[0]=false;grounding[1]=true;
        return grounding;
    };
    const auto reject_spawn=[](const RuntimeSpawnBatch&)
        ->std::optional<RuntimeSpawnGrounding>{return std::nullopt;};
    const auto throwing_spawn=[](const RuntimeSpawnBatch&)
        ->std::optional<RuntimeSpawnGrounding>{throw std::runtime_error("spawn");};
    const auto item=[](std::uint64_t id,const EquipmentItem& it){return it.item_id==id+900U;};
    const auto reject_item=[](std::uint64_t id,const EquipmentItem&){return id!=100;};
    const auto sweep=[&](std::uint64_t id,const CameraSweep& query)
        ->std::optional<CameraSweepResult>{
        ++camera_calls;
        CHECK(id==100&&query.radius==0.2&&query.from.y==3.65);
        return CameraSweepResult{0.5,false};
    };
    const auto reject_sweep=[](std::uint64_t,const CameraSweep&)
        ->std::optional<CameraSweepResult>{return std::nullopt;};
    auto invalid=saved;invalid.views[1].identity=invalid.views[0].identity;
    CHECK(!restore_runtime_session_checkpoint(invalid,target,live,2,
                                              allow_spawn,item,sweep,frame)&&unchanged());
    invalid=saved;invalid.views[1].pitch_degrees=std::numeric_limits<double>::infinity();
    CHECK(!restore_runtime_session_checkpoint(invalid,target,live,2,
                                              allow_spawn,item,sweep,frame)&&unchanged());
    invalid=saved;invalid.views[1].yaw_degrees=181.0;
    CHECK(!restore_runtime_session_checkpoint(invalid,target,live,2,
                                              allow_spawn,item,sweep,frame)&&unchanged());
    invalid=saved;invalid.views[1].identity.rules_revision=8;
    CHECK(!restore_runtime_session_checkpoint(invalid,target,live,2,
                                              allow_spawn,item,sweep,frame)&&unchanged());
    invalid=saved;invalid.core.player_count=17;
    CHECK(!restore_runtime_session_checkpoint(invalid,target,live,2,
                                              allow_spawn,item,sweep,frame)&&unchanged());
    CHECK(!restore_runtime_session_checkpoint(saved,target,live,1,
                                              allow_spawn,item,sweep,frame)&&unchanged());
    CHECK(!restore_runtime_session_checkpoint(saved,target,live,2,
                                              allow_spawn,reject_item,sweep,frame)&&unchanged());
    CHECK(batch_calls==0&&camera_calls==0);
    CHECK(!restore_runtime_session_checkpoint(saved,target,live,2,
                                              reject_spawn,item,sweep,frame)&&unchanged());
    CHECK(!restore_runtime_session_checkpoint(saved,target,live,2,
                                              throwing_spawn,item,sweep,frame)&&unchanged());
    CHECK(!restore_runtime_session_checkpoint(saved,target,live,2,
                                              allow_spawn,item,reject_sweep,frame)&&unchanged());
    CHECK(batch_calls==1&&camera_calls==0);
    const auto throwing_item=[](std::uint64_t,const EquipmentItem&)->bool{
        throw std::runtime_error("item");
    };
    const auto throwing_sweep=[](std::uint64_t,const CameraSweep&)
        ->std::optional<CameraSweepResult>{throw std::runtime_error("camera");};
    CHECK(!restore_runtime_session_checkpoint(saved,target,live,2,
                                              allow_spawn,throwing_item,sweep,frame)&&unchanged());
    CHECK(!restore_runtime_session_checkpoint(saved,target,live,2,
                                              allow_spawn,item,throwing_sweep,frame)&&unchanged());
    CHECK(batch_calls==2&&camera_calls==0);
    live[1].tuning.pitch_limit=10.0;
    CHECK(!restore_runtime_session_checkpoint(saved,target,live,2,
                                              allow_spawn,item,sweep,frame));
    live[1]=before[1];CHECK(unchanged()&&batch_calls==2);
    CHECK(restore_runtime_session_checkpoint(saved,target,live,2,allow_spawn,item,sweep,frame));
    CHECK(target.last_event_sequence()==1&&batch_calls==3&&camera_calls==1&&frame.count==2);
    CHECK(live[0].identity.player_id==101&&live[0].vitals.snapshot().health==98.0&&
          live[0].inventory.item(0)->item_id==1001&&
          same_vec(live[0].movement.body.foot_position,{4,2,3})&&
          !live[0].movement.body.grounded&&zero_velocity(live[0])&&
          live[0].movement.controller.yaw_degrees==1.0&&
          live[0].movement.controller.pitch_degrees==-19.0&&
          live[0].movement.controller.previous_jump&&
          live[1].movement.body.grounded&&zero_velocity(live[1])&&
          live[1].movement.controller.view==ViewMode::ThirdPerson);
    CHECK(frame.players[0].identity.player_id==101&&
          same_vec(frame.players[0].camera.position,{4,3.65,3})&&
          frame.players[1].identity.player_id==100&&
          frame.players[1].camera.position.z<3.0);
    ControllerInput input{};MotionIntent motion{};
    input.jump=true;
    CHECK(update_controller(live[0].movement.controller,live[0].tuning,input,0.01,motion)&&
          !motion.jump_pressed);
    input.jump=false;
    CHECK(update_controller(live[0].movement.controller,live[0].tuning,input,0.01,motion));
    input.jump=true;
    CHECK(update_controller(live[0].movement.controller,live[0].tuning,input,0.01,motion)&&
          motion.jump_pressed);

    // Full roster, reverse order, repeated restore with unique identities.
    CHECK(capture_runtime_session_checkpoint(campaign,100,live,live.size(),saved));
    std::reverse(live.begin(),live.end());
    const auto all_spawn=[](const RuntimeSpawnBatch& batch)
        ->std::optional<RuntimeSpawnGrounding>{
        CHECK(batch.mission_id==10&&batch.mission_revision==20&&batch.checkpoint_id==100&&
              batch.count==maximum_checkpoint_players);
        RuntimeSpawnGrounding result{};
        for(std::size_t i=0;i<batch.count;++i) {
            const std::uint64_t expected=i<14U?115U-i:(i==14U?100U:101U);
            CHECK(batch.players[i].identity.player_id==expected);
            result[i]=batch.players[i].identity.player_id%2U==0U;
        }
        return result;
    };
    const auto clear=[](std::uint64_t,const CameraSweep&)
        ->std::optional<CameraSweepResult>{return CameraSweepResult{};};
    for(unsigned iteration=0;iteration<1000U;++iteration) {
        CHECK(restore_runtime_session_checkpoint(saved,target,live,live.size(),
                                                  all_spawn,item,clear,frame));
        CHECK(frame.count==live.size());
        for(std::size_t i=0;i<live.size();++i)
            CHECK(frame.players[i].identity.player_id==live[i].identity.player_id&&
                  zero_velocity(live[i])&&live[i].movement.controller.previous_jump&&
                  live[i].movement.body.grounded==(live[i].identity.player_id%2U==0U));
    }
    return 0;
}
