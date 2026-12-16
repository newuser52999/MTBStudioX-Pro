#include "../Source/Core/fps_campaign_checkpoint_codec.hpp"
#include <cstdlib>
#include <iostream>

using namespace mtb::fps;
static void require(bool ok,const char* message){
    if(!ok){std::cerr<<message<<'\n';std::exit(1);}
}
static bool equal(const EncodedCampaignCheckpoint& a,const EncodedCampaignCheckpoint& b){
    if(a.size!=b.size)return false;
    for(std::size_t i=0;i<a.size;++i)if(a.bytes[i]!=b.bytes[i])return false;
    return true;
}
static void refresh_checksum(EncodedCampaignCheckpoint& data){
    data.size-=campaign_checkpoint_checksum_bytes;
    const auto sum=campaign_codec_detail::checksum(data,data.size);
    campaign_codec_detail::write(data,sum,8);
}
int main(){
    CampaignProgress source,restored;
    const std::vector<ObjectiveSpec> plan{{10,3,true},{20,5,false},{30,4,true}};
    EncodedCampaignCheckpoint serialized{};
    require(!encode_campaign_checkpoint(source,1,serialized)&&serialized.size==0,"unconfigured");
    require(source.configure(99,2,true,plan)&&restored.configure(99,2,true,plan),"configure");
    require(source.apply(1,10,3)==MissionEventResult::Applied&&
            source.apply(2,20,2)==MissionEventResult::Applied&&
            source.apply(3,30,1)==MissionEventResult::Applied,"progress");
    require(encode_campaign_checkpoint(source,0x0102030405060708ULL,serialized),"encode");
    require(serialized.size==101&&serialized.bytes[7]==1&&serialized.bytes[8]==8&&
            serialized.bytes[15]==1,"explicit version and endian bytes");
    require(restore_campaign_checkpoint(serialized,restored)&&
            restored.last_event_sequence()==3&&restored.objective(10)->complete()&&
            restored.objective(20)->completed_count==2&&restored.objective(30)->completed_count==1,
            "restore exact progress");
    EncodedCampaignCheckpoint roundtrip{};
    require(encode_campaign_checkpoint(restored,0x0102030405060708ULL,roundtrip)&&
            equal(roundtrip,serialized),"byte exact roundtrip");
    const auto unchanged=[&](){
        EncodedCampaignCheckpoint current{};
        return encode_campaign_checkpoint(restored,0x0102030405060708ULL,current)&&
               equal(current,serialized);
    };
    for(std::size_t size=0;size<serialized.size;++size){
        auto bad=serialized;bad.size=size;
        require(!restore_campaign_checkpoint(bad,restored)&&unchanged(),"truncation atomic");
    }
    for(std::size_t i=0;i<serialized.size;++i)for(unsigned bit=0;bit<8;++bit){
        auto bad=serialized;bad.bytes[i]^=static_cast<std::uint8_t>(1U<<bit);
        require(!restore_campaign_checkpoint(bad,restored)&&unchanged(),"single-bit corruption atomic");
    }
    auto bad=serialized;bad.size=bad.bytes.size()+1;
    require(!restore_campaign_checkpoint(bad,restored)&&unchanged(),"oversize");
    bad=serialized;++bad.size;
    require(!restore_campaign_checkpoint(bad,restored)&&unchanged(),"trailing byte");
    bad=serialized;bad.bytes[40]=2;refresh_checksum(bad);
    require(!restore_campaign_checkpoint(bad,restored)&&unchanged(),"invalid ordered flag");
    bad=serialized;bad.bytes[41]=65;refresh_checksum(bad);
    require(!restore_campaign_checkpoint(bad,restored)&&unchanged(),"invalid count");
    bad=serialized;bad.bytes[58]=2;refresh_checksum(bad);
    require(!restore_campaign_checkpoint(bad,restored)&&unchanged(),"invalid required flag");
    bad=serialized;bad.bytes[54]=4;refresh_checksum(bad);
    require(!restore_campaign_checkpoint(bad,restored)&&unchanged(),"invalid objective count");
    CampaignProgress other;
    require(other.configure(99,3,true,plan)&&!restore_campaign_checkpoint(serialized,other)&&
            other.last_event_sequence()==0,"wrong mission revision");
    auto before=serialized;
    require(!encode_campaign_checkpoint(source,0,serialized)&&equal(before,serialized),"bad encode atomic");

    std::vector<ObjectiveSpec> maximum;
    for(std::uint64_t id=1;id<=maximum_mission_objectives;++id)
        maximum.push_back({id,100,true});
    require(source.configure(100,1,false,maximum)&&restored.configure(100,1,false,maximum),"max config");
    require(source.apply(1,64,7)==MissionEventResult::Applied&&
            encode_campaign_checkpoint(source,1,serialized)&&
            serialized.size==maximum_campaign_checkpoint_bytes&&
            restore_campaign_checkpoint(serialized,restored)&&
            restored.objective(64)->completed_count==7,"maximum bounded record");
    return 0;
}
