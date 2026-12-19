#include "../Source/Core/fps_session_checkpoint_file.hpp"
#include <cstdlib>
#include <iostream>
#include <chrono>
using namespace mtb::fps;
namespace fs=std::filesystem;
#define CHECK(x) do{if(!(x)){std::cerr<<"failure line "<<__LINE__<<'\n';std::exit(1);}}while(false)
int main(){
    CampaignProgress campaign;
    CHECK(campaign.configure(1,2,false,{{3,4,true}}));
    CHECK(campaign.apply(1,3,2)==MissionEventResult::Applied);
    const auto mission=campaign.checkpoint(9).value();
    std::array<PlayerCheckpoint,maximum_checkpoint_players> players{};
    std::array<SessionPlayerState,maximum_checkpoint_players> live{};
    for(std::size_t i=0;i<players.size();++i){
        auto& player=live[i];player.identity={100U+i,5};
        CHECK(player.vitals.apply_hit(static_cast<double>(i+1U)).status==VitalHitStatus::Applied);
        CHECK(player.inventory.equip(2,{500U+i,ItemResource::Unlimited,0,0,0,0}));
        player.position={static_cast<double>(i),0,0};
        players[i]=capture_player_checkpoint(player.identity,mission,player.vitals,
                                              player.inventory,player.position).value();
    }
    EncodedSessionCheckpoint bytes{};
    CHECK(encode_session_checkpoint(campaign,9,players,2,bytes));
    SessionCheckpoint saved{};
    CampaignProgress target;
    CHECK(target.configure(1,2,false,{{3,4,true}}));
    CHECK(decode_session_checkpoint(bytes,target,saved));
    CHECK(saved.player_count==2&&saved.mission.checkpoint_id==9&&target.last_event_sequence()==0);
    // Reversed local player order must not swap identities.
    std::swap(live[0],live[1]);
    for(std::size_t i=0;i<2;++i){
        CHECK(live[i].vitals.configure_new_match(VitalsRules{}));
        live[i].inventory.clear();live[i].position={99,0,0};
    }
    const auto position=[](std::uint64_t,const auto&){return true;};
    const auto item=[](std::uint64_t id,const auto& it){return it.item_id==id+400;};
    const auto fail_second=[](std::uint64_t id,const auto&){return id!=100;};
    CHECK(!restore_session_checkpoint(saved,target,live,2,fail_second,item));
    CHECK(target.last_event_sequence()==0&&live[0].vitals.snapshot().health==100&&
        live[0].inventory.count()==0&&live[0].position.x==99&&live[1].position.x==99);
    CHECK(restore_session_checkpoint(saved,target,live,2,position,item));
    CHECK(target.last_event_sequence()==1&&live[0].identity.player_id==101&&
        live[0].vitals.snapshot().health==98&&live[0].position.x==1&&
        live[1].vitals.snapshot().health==99&&live[1].inventory.item(2)->item_id==500);
    CHECK(!restore_session_checkpoint(saved,target,live,1,position,item));
    auto invalid=players;invalid[1].identity=invalid[0].identity;
    CHECK(!encode_session_checkpoint(campaign,9,invalid,2,bytes));
    invalid=players;invalid[1].checkpoint_id=10;
    CHECK(!encode_session_checkpoint(campaign,9,invalid,2,bytes));
    CHECK(!encode_session_checkpoint(campaign,9,players,0,bytes));
    CHECK(!encode_session_checkpoint(campaign,9,players,17,bytes));
    for(std::size_t i=0;i<bytes.size;++i){
        auto damaged=bytes;damaged.size=i;
        CHECK(!decode_session_checkpoint(damaged,target,saved));
        CHECK(saved.player_count==2&&saved.mission.checkpoint_id==9);
        damaged=bytes;damaged.bytes[i]^=1U;
        CHECK(!decode_session_checkpoint(damaged,target,saved));
    }
    auto damaged=bytes;damaged.bytes[10]=17;
    std::size_t end=damaged.size-8U;damaged.size=end;
    session_codec_detail::put(damaged,session_codec_detail::checksum(damaged,end),8);
    CHECK(!decode_session_checkpoint(damaged,target,saved));
    CampaignProgress incompatible;
    CHECK(incompatible.configure(1,3,false,{{3,4,true}}));
    CHECK(!decode_session_checkpoint(bytes,incompatible,saved));
    // Max objective and player count exercise all bounded write/read paths.
    CampaignProgress largest;std::vector<ObjectiveSpec> specs;
    for(std::size_t i=0;i<maximum_mission_objectives;++i)specs.push_back({i+1U,1,true});
    CHECK(largest.configure(1,2,false,specs));
    CHECK(encode_session_checkpoint(largest,9,players,players.size(),bytes));
    CHECK(bytes.size==maximum_session_checkpoint_bytes);
    CHECK(decode_session_checkpoint(bytes,largest,saved)&&saved.player_count==16);
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root=fs::absolute(fs::temp_directory_path()/("mtb_session_"+std::to_string(stamp)));
    CHECK(fs::create_directory(root));
    struct Cleanup{fs::path root;~Cleanup(){std::error_code ec;fs::remove_all(root,ec);}} cleanup{root};
    const auto path=root/"session.mtb";
    const auto replace=[](const fs::path& src,const fs::path& dst){
        std::error_code ec;fs::rename(src,dst,ec);return !ec;
    };
    CHECK(save_session_checkpoint_file(path,largest,9,players,16,replace));
    CHECK(fs::file_size(path)==maximum_session_checkpoint_bytes);
    CHECK(load_session_checkpoint_file(path,largest,saved)&&saved.player_count==16);
    CHECK(!save_session_checkpoint_file(path,largest,9,players,2,[](const auto&,const auto&){return false;}));
    CHECK(load_session_checkpoint_file(path,largest,saved)&&saved.player_count==16);
    {std::ofstream stream(path,std::ios::binary|std::ios::app);stream.put('x');CHECK(stream.good());}
    CHECK(!load_session_checkpoint_file(path,largest,saved)&&saved.player_count==16);
    CHECK(save_session_checkpoint_file(path,campaign,9,players,2,replace));
    CHECK(load_session_checkpoint_file(path,campaign,saved)&&saved.player_count==2);
}
