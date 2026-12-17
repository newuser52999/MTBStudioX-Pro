#include "../Source/Core/fps_npc_behavior.hpp"

#include <cstdlib>
#include <iostream>

using namespace mtb::fps;
static void require(bool ok,const char* message) {
    if (!ok) { std::cerr<<message<<'\n'; std::exit(1); }
}
static bool same(NpcDirective a,NpcDirective b) {
    return a.mode==b.mode&&a.goal_kind==b.goal_kind&&a.goal_id==b.goal_id&&
           a.remaining_ms==b.remaining_ms;
}
static bool valid(NpcDirective d,const NpcRules& rules) {
    switch(d.mode) {
    case NpcMode::Disabled: case NpcMode::Idle:
        return d.goal_kind==NpcGoalKind::None&&d.goal_id==0&&d.remaining_ms==0;
    case NpcMode::Patrol:
        return d.goal_kind==NpcGoalKind::PatrolRoute&&d.goal_id!=0&&d.remaining_ms==0;
    case NpcMode::Engage:
        return d.goal_kind==NpcGoalKind::ObservedActor&&d.goal_id!=0&&d.remaining_ms==0;
    case NpcMode::Investigate:
        return d.goal_id!=0&&d.remaining_ms>0&&
            ((d.goal_kind==NpcGoalKind::LastSeenActor&&d.remaining_ms<=rules.last_seen_ms)||
             (d.goal_kind==NpcGoalKind::InterestMarker&&d.remaining_ms<=rules.investigate_ms));
    }
    return false;
}
int main() {
    NpcBehavior npc;
    NpcRules rules;rules.investigate_ms=1300;rules.last_seen_ms=600;
    require(npc.configure(rules),"config");
    NpcObservation obs;
    require(npc.update(obs,10)&&npc.snapshot().mode==NpcMode::Idle,"idle");
    obs.patrol_route_id=9;
    require(npc.update(obs,10)&&npc.snapshot().mode==NpcMode::Patrol&&
            npc.snapshot().goal_id==9,"patrol");
    obs.new_interest_marker_id=20;
    require(npc.update(obs,10)&&npc.snapshot().mode==NpcMode::Investigate&&
            npc.snapshot().remaining_ms==1300,"interest");
    obs.new_interest_marker_id=0;
    require(npc.update(obs,1000)&&npc.snapshot().remaining_ms==300,"countdown");
    require(npc.update(obs,299)&&npc.snapshot().remaining_ms==1,"boundary");
    require(npc.update(obs,1)&&npc.snapshot().mode==NpcMode::Patrol,"expires");
    obs.new_interest_marker_id=33;obs.observed_actor_id=70;
    require(npc.update(obs,10)&&npc.snapshot().goal_kind==NpcGoalKind::ObservedActor&&
            npc.snapshot().goal_id==70,"visible observation priority");
    obs.observed_actor_id=0;obs.new_interest_marker_id=0;obs.arrived_at_previous_goal=true;
    require(npc.update(obs,10)&&npc.snapshot().goal_kind==NpcGoalKind::LastSeenActor&&
            npc.snapshot().goal_id==70&&npc.snapshot().remaining_ms==600,
            "new lost-contact goal not cancelled by old arrival");
    obs.arrived_at_previous_goal=false;
    require(npc.update(obs,599)&&npc.snapshot().remaining_ms==1,"last seen countdown");
    obs.observed_actor_id=71;
    require(npc.update(obs,1)&&npc.snapshot().mode==NpcMode::Engage&&
            npc.snapshot().goal_id==71,"new observation overrides");
    obs.observed_actor_id=0;obs.new_interest_marker_id=34;
    require(npc.update(obs,10)&&npc.snapshot().goal_kind==NpcGoalKind::InterestMarker,
            "new marker overrides memory");
    obs.new_interest_marker_id=0;obs.arrived_at_previous_goal=true;
    require(npc.update(obs,10)&&npc.snapshot().mode==NpcMode::Patrol,"arrived returns to route");
    obs.enabled=false;obs.observed_actor_id=80;
    require(npc.update(obs,10)&&npc.snapshot().mode==NpcMode::Disabled,"disabled priority");
    obs.enabled=true;obs.observed_actor_id=0;obs.patrol_route_id=0;
    require(npc.update(obs,10)&&npc.snapshot().mode==NpcMode::Idle,"reenable no stale memory");
    const auto old=npc.snapshot();
    obs.observed_actor_id=88;
    require(!npc.update(obs,1001)&&same(old,npc.snapshot()),"invalid dt atomic");
    NpcRules bad=rules;bad.last_seen_ms=0;
    require(!npc.configure(bad)&&same(old,npc.snapshot())&&npc.rules().last_seen_ms==600,
            "invalid rules atomic");
    // Deterministic mixed fictional observations; every published directive
    // must have valid mode, goal type, ID and bounded remaining time.
    std::uint32_t seed=123456789U;
    for(unsigned i=0;i<10000U;++i) {
        seed=1664525U*seed+1013904223U;
        obs.enabled=(seed&15U)!=0U;
        obs.patrol_route_id=(seed&16U)?9U:0U;
        obs.observed_actor_id=(seed&96U)==96U?101U:0U;
        obs.new_interest_marker_id=(seed&384U)==384U?202U:0U;
        obs.arrived_at_previous_goal=(seed&512U)!=0U;
        require(npc.update(obs,seed%1001U)&&valid(npc.snapshot(),rules),"mixed observation invariant");
        if(!obs.enabled)require(npc.snapshot().mode==NpcMode::Disabled,"disabled invariant");
    }
    return 0;
}
