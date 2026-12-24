#include "../../studio_pipeline/live_session.hpp"
#include <iostream>

int main(int argc,char** argv){
    if(argc!=2)return 1;
    const auto home=std::filesystem::path(argv[1])/"live-test-fixtures";
    std::filesystem::create_directories(home);
    for(int m=0;m<=3;++m){
        mtb::live::Session first(m,1000000,home), second(m,1000000,home);
        first.advance(1,{});
        if(first.ticks()!=0 || first.save(home))return 2;
        first.paused=second.paused=false;
        second.slow=true;
        for(int i=0;i<800;++i){
            first.advance(1./60,{});
            second.advance(1./60,{});
            second.advance(1./60,{});
            if(first.ticks()!=second.ticks() || first.progress()!=second.progress())return 3;
        }
        if(first.status()!=1 || first.progress()!=first.goal() || first.can_teach())return 4;
        first.restart(false);
        if(first.ticks()!=0 || first.status() || !first.paused)return 5;
        // One keyboard decision, then hand steering back to the network.
        first.manual=true;
        first.paused=false;
        mtb::live::Input keys;
        keys.up=true;
        first.advance(m?.1:1./120,keys);
        if(first.human_count!=1 || first.can_teach())return 6;
        first.manual=false;
        for(int i=0;i<130;++i)first.advance(.1,{});
        if(!first.can_teach())return 7;
        const auto file=home/"Demonstrations"/mtb::live::mode_name(m)/"1000000.play";
        if(std::filesystem::exists(file)){
            if(!std::filesystem::is_regular_file(file) || std::filesystem::is_symlink(file))return 11;
            std::filesystem::remove(file);
        }
        if(!first.save(home) || !std::filesystem::is_regular_file(file) || first.save(home))return 8;
        first.restart(true);
        if(first.seed!=1000001 || first.human_count!=0 || first.saved)return 9;
        std::cout<<mtb::live::mode_name(m)<<" passed clock, takeover, save and reset checks\n";
    }
    mtb::live::Session failure(0,1000002,home);
    failure.manual=true;
    failure.paused=false;
    for(int i=0;i<100;++i)failure.advance(.1,{});
    return failure.status()==-1 && !failure.save(home)?0:10;
}
