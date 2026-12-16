#include "../Source/Core/fps_campaign_checkpoint_file.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace mtb::fps;
namespace fs=std::filesystem;
static void require(bool ok,const char* message){
    if(!ok){std::cerr<<message<<'\n';std::exit(1);}
}
struct TempDirectory{
    fs::path path;
    TempDirectory(){
        const auto root=fs::temp_directory_path();
        for(unsigned i=0;i<64;++i){
            auto candidate=root/("mtb-fps-checkpoint-test-"+std::to_string(i));
            std::error_code ec;
            if(fs::create_directory(candidate,ec)){path=std::move(candidate);return;}
        }
        throw std::runtime_error("no temporary directory");
    }
    ~TempDirectory(){std::error_code ec;fs::remove_all(path,ec);}
};
int main(){
    TempDirectory temp;
    const auto target=temp.path/"campaign"/"checkpoint.mtb";
    const auto backup=temp.path/"backup.mtb";
    const auto replace=[](const fs::path& from,const fs::path& to){
        std::error_code ec;fs::rename(from,to,ec);return !ec;
    };
    const auto failure=[](const fs::path&,const fs::path&){return false;};
    const std::vector<ObjectiveSpec> plan{{1,5,true},{2,3,false}};
    CampaignProgress source,destination;
    require(source.configure(99,1,true,plan)&&destination.configure(99,1,true,plan),"config");
    require(source.apply(1,1,2)==MissionEventResult::Applied,"source initial event");
    require(save_campaign_checkpoint_file(target,source,1,replace),"first save");
    require(save_campaign_checkpoint_file(backup,source,2,replace),"separate recovery copy");
    require(load_campaign_checkpoint_file(target,destination)&&
            destination.objective(1)->completed_count==2&&destination.last_event_sequence()==1,"roundtrip");
    require(source.apply(2,1,3)==MissionEventResult::Applied,"second event");
    require(!save_campaign_checkpoint_file(target,source,3,failure),"replace failure");
    require(load_campaign_checkpoint_file(target,destination)&&destination.last_event_sequence()==1,
            "previous checkpoint intact");
    require(!fs::exists(fs::path(target.string()+".save-0")),"staging cleanup");
    require(save_campaign_checkpoint_file(target,source,3,replace)&&
            load_campaign_checkpoint_file(target,destination)&&destination.complete(),"atomic replacement");
    require(!save_campaign_checkpoint_file(target,source,0,replace),"invalid checkpoint");
    require(!save_campaign_checkpoint_file(fs::path("relative.mtb"),source,4,replace),"relative rejected");
    require(!save_campaign_checkpoint_file(temp.path,source,4,replace),"directory rejected");
    require(!load_campaign_checkpoint_file(temp.path/"missing.mtb",destination)&&
            destination.last_event_sequence()==2,"missing unchanged");
    {
        std::ofstream truncated(target,std::ios::binary|std::ios::trunc);
        truncated.put('M');
    }
    require(!load_campaign_checkpoint_file(target,destination)&&
            destination.last_event_sequence()==2&&destination.complete(),"truncated unchanged");
    require(load_campaign_checkpoint_file(backup,destination)&&
            destination.last_event_sequence()==1&&!destination.complete(),"explicit recovery");
    {
        std::ofstream oversized(target,std::ios::binary|std::ios::trunc);
        for(std::size_t i=0;i<=maximum_campaign_checkpoint_bytes;++i)oversized.put('x');
    }
    require(!load_campaign_checkpoint_file(target,destination)&&
            destination.last_event_sequence()==1,"oversized unchanged");
    const auto link=temp.path/"link.mtb";
    std::error_code link_error;
    fs::create_symlink(backup,link,link_error);
    if(!link_error){
        require(!save_campaign_checkpoint_file(link,source,4,replace)&&
                !load_campaign_checkpoint_file(link,destination),"final symlink rejected");
    }
    // Maximum-size record requires the EOF probe path, not a partial read.
    std::vector<ObjectiveSpec> maximum;
    for(std::uint64_t id=1;id<=maximum_mission_objectives;++id)maximum.push_back({id,10,true});
    require(source.configure(100,1,false,maximum)&&destination.configure(100,1,false,maximum),
            "maximum config");
    require(source.apply(1,64,7)==MissionEventResult::Applied&&
            save_campaign_checkpoint_file(target,source,5,replace)&&
            fs::file_size(target)==maximum_campaign_checkpoint_bytes&&
            load_campaign_checkpoint_file(target,destination)&&
            destination.objective(64)->completed_count==7,"max file roundtrip");
    return 0;
}
