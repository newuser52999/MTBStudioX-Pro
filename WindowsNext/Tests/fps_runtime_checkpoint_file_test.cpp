#include "../Source/Core/fps_runtime_checkpoint_file.hpp"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace mtb::fps;
namespace fs=std::filesystem;
#define CHECK(x) do{if(!(x)){std::cerr<<"failure line "<<__LINE__<<'\n';std::exit(1);}}while(false)
int main(){
    CampaignProgress campaign;
    CHECK(campaign.configure(10,20,false,{{30,5,true}}));
    CHECK(campaign.apply(1,30,2)==MissionEventResult::Applied);
    std::array<RuntimeSessionPlayer,maximum_checkpoint_players> live{};
    for(std::size_t i=0;i<live.size();++i){
        auto& p=live[i];p.identity={100U+i,7};
        p.movement.body={{static_cast<double>(i)*4.0,2,3},{1,2,3},true};
        p.movement.controller={-120.5+static_cast<double>(i),12.25,
                               i%2U==0?ViewMode::ThirdPerson:ViewMode::FirstPerson,false};
        CHECK(p.inventory.equip(0,{1000U+i,ItemResource::Unlimited,0,0,0,0}));
    }
    RuntimeSessionCheckpoint saved{};
    CHECK(capture_runtime_session_checkpoint(campaign,99,live,2,saved));
    CHECK(campaign.apply(2,30,1)==MissionEventResult::Applied);
    EncodedRuntimeCheckpoint data{};
    CHECK(encode_runtime_checkpoint(saved,campaign,data));
    CHECK(data.size==807U);
    CHECK(data.bytes[6]=='R'&&data.bytes[7]==1U);
    RuntimeSessionCheckpoint decoded{};
    CHECK(decode_runtime_checkpoint(data,campaign,decoded));
    CHECK(decoded.core.mission.last_event_sequence==1&&campaign.last_event_sequence()==2);
    CHECK(decoded.views[0].yaw_degrees==-120.5&&decoded.views[1].pitch_degrees==12.25&&
          decoded.views[0].view==ViewMode::ThirdPerson&&decoded.views[1].view==ViewMode::FirstPerson);
    EncodedRuntimeCheckpoint again{};
    CHECK(encode_runtime_checkpoint(decoded,campaign,again)&&again.bytes==data.bytes&&again.size==data.size);
    for(std::size_t i=0;i<data.size;++i){
        auto bad=data;bad.size=i;
        CHECK(!decode_runtime_checkpoint(bad,campaign,decoded));
        for(unsigned b=0;b<8U;++b){
            bad=data;bad.bytes[i]^=static_cast<std::uint8_t>(1U<<b);
            CHECK(!decode_runtime_checkpoint(bad,campaign,decoded));
        }
        CHECK(decoded.core.mission.checkpoint_id==99&&decoded.views[0].yaw_degrees==-120.5);
    }
    // Deliberately repair outer checksum and still reject schema faults.
    const std::size_t start=11U+722U;
    for(const auto offset:{std::size_t{7},std::size_t{10},start,start+32U}){
        auto bad=data;bad.bytes[offset]=77;
        const auto end=bad.size-8U;bad.size=end;
        runtime_codec_detail::put(bad,runtime_codec_detail::checksum(bad,end),8);
        CHECK(!decode_runtime_checkpoint(bad,campaign,decoded));
    }
    auto invalid=saved;invalid.views[0].yaw_degrees=std::numeric_limits<double>::quiet_NaN();
    CHECK(!encode_runtime_checkpoint(invalid,campaign,again)&&again.bytes==data.bytes);
    invalid=saved;invalid.views[1].identity=invalid.views[0].identity;
    CHECK(!encode_runtime_checkpoint(invalid,campaign,again));
    CampaignProgress wrong;CHECK(wrong.configure(10,21,false,{{30,5,true}}));
    CHECK(!decode_runtime_checkpoint(data,wrong,decoded));
    EncodedSessionCheckpoint old{};
    CHECK(encode_session_checkpoint(campaign,99,saved.core.players,2,old));
    SessionCheckpoint old_read{};CHECK(decode_session_checkpoint(old,campaign,old_read));
    EncodedRuntimeCheckpoint old_attempt{};old_attempt.size=old.size;
    for(std::size_t i=0;i<old.size;++i)old_attempt.bytes[i]=old.bytes[i];
    CHECK(!decode_runtime_checkpoint(old_attempt,campaign,decoded));
    // Restore decoded runtime record in reordered live slots.
    std::swap(live[0],live[1]);
    RuntimeRestoreFrame frame{};
    const auto spawn=[](const RuntimeSpawnBatch& request)->std::optional<RuntimeSpawnGrounding>{
        CHECK(request.count==2&&request.players[0].identity.player_id==101);
        RuntimeSpawnGrounding result{};result[0]=true;return result;
    };
    const auto item=[](std::uint64_t id,const EquipmentItem& it){return it.item_id==id+900U;};
    const auto sweep=[](std::uint64_t,const CameraSweep&)->std::optional<CameraSweepResult>{
        return CameraSweepResult{};
    };
    CHECK(restore_runtime_session_checkpoint(decoded,campaign,live,2,spawn,item,sweep,frame));
    CHECK(campaign.last_event_sequence()==1&&live[0].movement.controller.yaw_degrees==-119.5&&
          live[1].movement.controller.view==ViewMode::ThirdPerson&&live[0].movement.body.grounded);
    // Maximum size envelope: all objective and view slots, both camera modes.
    CampaignProgress largest;std::vector<ObjectiveSpec> specs;
    for(std::size_t i=0;i<maximum_mission_objectives;++i)specs.push_back({i+1U,1,true});
    CHECK(largest.configure(10,20,false,specs));
    RuntimeSessionCheckpoint full{};CHECK(capture_runtime_session_checkpoint(largest,100,live,live.size(),full));
    CHECK(encode_runtime_checkpoint(full,largest,again)&&again.size==maximum_runtime_checkpoint_bytes);
    CHECK(decode_runtime_checkpoint(again,largest,decoded)&&decoded.core.player_count==16);
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root=fs::absolute(fs::temp_directory_path()/("mtb_runtime_"+std::to_string(stamp)));
    CHECK(fs::create_directory(root));
    struct Cleanup{fs::path root;~Cleanup(){std::error_code ec;fs::remove_all(root,ec);}} cleanup{root};
    const auto path=root/"runtime.mtb";
    const auto replace=[](const fs::path& src,const fs::path& dst){
        std::error_code ec;fs::rename(src,dst,ec);return !ec;
    };
    CHECK(save_runtime_checkpoint_file(path,full,largest,replace));
    CHECK(fs::file_size(path)==maximum_runtime_checkpoint_bytes);
    CHECK(load_runtime_checkpoint_file(path,largest,decoded)&&decoded.core.player_count==16);
    CHECK(!save_runtime_checkpoint_file(path,full,largest,[](const auto&,const auto&){return false;}));
    CHECK(load_runtime_checkpoint_file(path,largest,decoded)&&decoded.core.mission.checkpoint_id==100);
    {std::ofstream stream(path,std::ios::binary|std::ios::app);stream.put('x');CHECK(stream.good());}
    CHECK(!load_runtime_checkpoint_file(path,largest,decoded)&&decoded.core.player_count==16);
    CHECK(save_runtime_checkpoint_file(path,saved,campaign,replace));
    CHECK(load_runtime_checkpoint_file(path,campaign,decoded)&&decoded.core.player_count==2);
}
