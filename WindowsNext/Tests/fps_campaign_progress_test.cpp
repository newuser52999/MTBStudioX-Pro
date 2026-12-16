#include "../Source/Core/fps_campaign_progress.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtb::fps;
static void require(bool condition,const char* message) {
    if(!condition){std::cerr<<message<<'\n';std::exit(1);}
}
static bool same(const MissionCheckpoint& a,const MissionCheckpoint& b) {
    if(a.checkpoint_id!=b.checkpoint_id||a.mission_id!=b.mission_id||
       a.mission_revision!=b.mission_revision||a.last_event_sequence!=b.last_event_sequence||
       a.ordered_required!=b.ordered_required||a.objective_count!=b.objective_count)return false;
    for(std::size_t i=0;i<a.objective_count;++i) {
        const auto& x=a.objectives[i];const auto& y=b.objectives[i];
        if(x.spec.objective_id!=y.spec.objective_id||x.spec.target_count!=y.spec.target_count||
           x.spec.required!=y.spec.required||x.completed_count!=y.completed_count)return false;
    }
    return true;
}
int main() {
    CampaignProgress campaign;
    const std::vector<ObjectiveSpec> plan{{10,3,true},{20,2,false},{30,4,true}};
    require(!campaign.complete()&&!campaign.checkpoint(1)&&
            campaign.apply(1,10,1)==MissionEventResult::Invalid,"unconfigured");
    require(campaign.configure(99,1,true,plan),"configure");
    require(campaign.objective_count()==3&&!campaign.complete()&&!campaign.objective(40),
            "initial mission");
    require(campaign.apply(1,30,1)==MissionEventResult::PrerequisitePending&&
            campaign.last_event_sequence()==0,"ordered prerequisites");
    require(campaign.apply(2,10,1)==MissionEventResult::SequenceGap,"sequence gap");
    require(campaign.apply(1,20,1)==MissionEventResult::Applied,"optional independent");
    require(campaign.apply(1,10,1)==MissionEventResult::Replayed,"duplicate sequence");
    require(campaign.apply(2,10,1)==MissionEventResult::Applied,"shared objective player event one");
    require(campaign.apply(3,10,2)==MissionEventResult::Applied,"shared objective player event two");
    require(campaign.objective(10)->complete(),"first objective complete");
    const auto earlier=*campaign.checkpoint(123);
    require(campaign.apply(4,10,1)==MissionEventResult::AlreadyComplete&&
            campaign.last_event_sequence()==3,"completed objective not counted twice");
    require(campaign.apply(4,999,1)==MissionEventResult::UnknownObjective,"unknown objective");
    require(campaign.apply(4,30,(std::numeric_limits<std::uint32_t>::max)())==
            MissionEventResult::Applied&&campaign.objective(30)->completed_count==4&&
            campaign.complete(),"saturates and completes required mission");
    require(campaign.apply(5,20,1)==MissionEventResult::Applied&&campaign.complete(),
            "optional after required completion allowed");
    const auto final=*campaign.checkpoint(124);
    require(!campaign.checkpoint(0),"invalid checkpoint ID");
    require(campaign.restore(earlier)&&!campaign.complete()&&campaign.last_event_sequence()==3,
            "checkpoint rollback");
    require(campaign.apply(3,30,1)==MissionEventResult::Replayed,"restored sequence");
    require(campaign.restore(final)&&campaign.complete(),"checkpoint resume");
    const auto before=*campaign.checkpoint(125);
    auto bad=final;bad.mission_revision=2;
    require(!campaign.restore(bad)&&same(before,*campaign.checkpoint(125)),"revision mismatch atomic");
    bad=final;bad.objectives[0].completed_count=0;
    require(!campaign.restore(bad)&&same(before,*campaign.checkpoint(125)),"ordered inconsistency");
    bad=final;bad.objectives[0].completed_count=4;
    require(!campaign.restore(bad)&&same(before,*campaign.checkpoint(125)),"count overflow");
    bad=final;bad.last_event_sequence=100;
    require(!campaign.restore(bad)&&same(before,*campaign.checkpoint(125)),"unreachable sequence");
    bad=final;bad.objectives[0].spec.objective_id=20;
    require(!campaign.restore(bad)&&same(before,*campaign.checkpoint(125)),"wrong spec");
    require(!campaign.configure(99,1,true,{{1,2,false}})&&
            !campaign.configure(99,1,true,{{1,2,true},{1,2,false}})&&
            same(before,*campaign.checkpoint(125)),"invalid configure atomic");
    CampaignProgress reconnect;
    require(reconnect.configure(99,1,true,plan)&&reconnect.restore(earlier)&&
            same(earlier,*reconnect.checkpoint(123)),"fresh instance checkpoint resume");
    require(reconnect.apply(4,30,4)==MissionEventResult::Applied&&reconnect.complete(),
            "resume progression");

    // Independent order mode: count conservation over mixed host-issued events.
    std::uint32_t seed=12345U;
    for(unsigned round=0;round<100U;++round) {
        require(campaign.configure(99,1,false,plan),"unordered reset");
        std::array<std::uint32_t,3> expected{};
        std::uint64_t serial=0;
        for(unsigned i=0;i<100U;++i) {
            seed=1664525U*seed+1013904223U;
            const auto j=static_cast<std::size_t>(seed%3U);
            const auto amount=1U+((seed>>8U)%5U);
            const auto result=campaign.apply(serial+1,plan[j].objective_id,amount);
            if(expected[j]==plan[j].target_count)
                require(result==MissionEventResult::AlreadyComplete,"sweep repeat");
            else {
                require(result==MissionEventResult::Applied,"sweep accepted");
                expected[j]+=(std::min)(amount,plan[j].target_count-expected[j]);
                ++serial;
            }
            for(std::size_t k=0;k<3;++k)
                require(campaign.objective(plan[k].objective_id)->completed_count==expected[k],
                        "sweep count");
            require(campaign.last_event_sequence()==serial,"sweep event sequence");
            const auto snap=*campaign.checkpoint(1);
            CampaignProgress copy;
            require(copy.configure(99,1,false,plan)&&copy.restore(snap)&&
                    same(snap,*copy.checkpoint(1)),"sweep restore");
        }
    }
    return 0;
}
