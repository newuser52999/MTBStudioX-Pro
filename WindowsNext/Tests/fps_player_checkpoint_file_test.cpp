#include "../Source/Core/fps_player_checkpoint_file.hpp"
#include <cstdlib>
#include <iostream>
#include <chrono>
#include <limits>

using namespace mtb::fps;
namespace fs=std::filesystem;
#define CHECK(x) do{if(!(x)){std::cerr<<"failure line "<<__LINE__<<'\n';std::exit(1);}}while(false)

int main(){
    CampaignProgress campaign;
    CHECK(campaign.configure(1,2,false,{{3,2,true}}));
    const auto mission=campaign.checkpoint(4).value();
    const PlayerCheckpointIdentity id{5,6};
    PlayerVitals vitals;
    CHECK(vitals.apply_hit(27.5).status==VitalHitStatus::Applied);
    EquipmentInventory inventory;
    CHECK(inventory.equip(7,{42,ItemResource::Limited,10,20,7,12}));
    PlayerCheckpointPosition position{-10.125,20.25,0.5};
    const auto saved=capture_player_checkpoint(id,mission,vitals,inventory,position).value();
    EncodedPlayerCheckpoint bytes{};
    CHECK(encode_player_checkpoint(saved,bytes));
    CHECK(bytes.bytes[0]=='M'&&bytes.bytes[6]=='P'&&bytes.bytes[7]==1&&bytes.bytes[8]==5);
    PlayerCheckpoint decoded{};
    CHECK(decode_player_checkpoint(bytes,bytes.bytes.size(),decoded));
    EncodedPlayerCheckpoint roundtrip{};
    CHECK(encode_player_checkpoint(decoded,roundtrip)&&roundtrip.bytes==bytes.bytes);
    CHECK(vitals.configure_new_match(VitalsRules{}));
    inventory.clear();position={};
    CHECK(restore_player_checkpoint(decoded,id,mission,vitals,inventory,position,
        [](const auto&){return true;},[](const auto& x){return x.item_id==42;}));
    CHECK(vitals.snapshot().health==72.5&&position.x==-10.125&&inventory.selected_slot()==7);
    const auto unchanged=[&](){CHECK(decoded.identity.player_id==5&&decoded.vitals.health==72.5);};
    for(std::size_t len=0;len<bytes.bytes.size();++len){
        CHECK(!decode_player_checkpoint(bytes,len,decoded));unchanged();
    }
    CHECK(!decode_player_checkpoint(bytes,bytes.bytes.size()+1U,decoded));
    for(std::size_t i=0;i<bytes.bytes.size();++i)
        for(unsigned bit=0;bit<8;++bit){
            auto changed=bytes;
            changed.bytes[i]^=static_cast<std::uint8_t>(1U<<bit);
            CHECK(!decode_player_checkpoint(changed,changed.bytes.size(),decoded));unchanged();
        }
    auto invalid=saved;
    invalid.vitals.health=std::numeric_limits<double>::quiet_NaN();
    CHECK(!encode_player_checkpoint(invalid,roundtrip)&&roundtrip.bytes==bytes.bytes);
    invalid=saved;invalid.selected.reset();CHECK(!encode_player_checkpoint(invalid,roundtrip));
    // Repair checksum after deliberate schema modifications: decoder still rejects.
    for(const auto offset:{7U,100U,101U,102U,103U}){
        auto changed=bytes;changed.bytes[offset]=77;
        std::size_t tail=changed.bytes.size()-8;
        player_codec_detail::put(changed,tail,player_codec_detail::checksum(changed),8);
        CHECK(!decode_player_checkpoint(changed,changed.bytes.size(),decoded));unchanged();
    }
    // All eight slots, including both abstract resource modes.
    PlayerCheckpoint full=saved;
    for(std::size_t i=0;i<full.items.size();++i)
        full.items[i]=EquipmentItem{100U+i,ItemResource::Unlimited,0,0,0,0};
    full.selected=0;
    CHECK(encode_player_checkpoint(full,roundtrip));
    CHECK(decode_player_checkpoint(roundtrip,roundtrip.bytes.size(),decoded));
    CHECK(decoded.items[0]->item_id==100&&decoded.items[7]->item_id==107);
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root=fs::absolute(fs::temp_directory_path()/("mtb_fps_player_"+std::to_string(stamp)));
    CHECK(fs::create_directory(root));
    struct Cleanup{fs::path root;~Cleanup(){std::error_code ec;fs::remove_all(root,ec);}} cleanup{root};
    const auto path=root/"player.mtb";
    const auto replace=[](const fs::path& src,const fs::path& dst){
        std::error_code ec;fs::rename(src,dst,ec);return !ec;
    };
    CHECK(save_player_checkpoint_file(path,saved,replace));
    CHECK(fs::file_size(path)==player_checkpoint_bytes);
    CHECK(load_player_checkpoint_file(path,decoded));unchanged();
    auto changed=saved;changed.position.x=99;
    CHECK(!save_player_checkpoint_file(path,changed,[](const auto&,const auto&){return false;}));
    CHECK(load_player_checkpoint_file(path,decoded)&&decoded.position.x==-10.125);
    CHECK(!fs::exists(fs::path(path.string()+".save-0")));
    CHECK(save_player_checkpoint_file(path,changed,replace));
    CHECK(load_player_checkpoint_file(path,decoded)&&decoded.position.x==99);
    const auto backup=root/"recovery.mtb";
    CHECK(save_player_checkpoint_file(backup,saved,replace));
    {std::ofstream out(path,std::ios::binary|std::ios::app);out.put('x');CHECK(out.good());}
    CHECK(!load_player_checkpoint_file(path,decoded)&&decoded.position.x==99);
    {std::ofstream out(path,std::ios::binary|std::ios::trunc);out.put('x');CHECK(out.good());}
    CHECK(!load_player_checkpoint_file(path,decoded)&&decoded.position.x==99);
    CHECK(load_player_checkpoint_file(backup,decoded)&&decoded.position.x==-10.125);
    CHECK(!load_player_checkpoint_file(root/"missing",decoded));
    CHECK(!save_player_checkpoint_file(fs::path("relative.mtb"),saved,replace));
    CHECK(!save_player_checkpoint_file(root,saved,replace));
}
