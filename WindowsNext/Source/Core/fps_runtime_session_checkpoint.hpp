#pragma once

#include "fps_session_checkpoint.hpp"
#include "fps_camera_clearance.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mtb::fps {

// The game owns the actual player/body/controller plus existing game state.
// The active project rules are not replaced by a saved checkpoint.
struct RuntimeSessionPlayer {
    PlayerCheckpointIdentity identity{};
    PlayerVitals vitals{};
    EquipmentInventory inventory{};
    PlayerState movement{};
    ControllerTuning tuning{};
    CharacterShape shape{};
    CameraClearanceTuning camera_clearance{};
    [[nodiscard]] bool valid_configuration() const noexcept {
        return identity.valid()&&tuning.valid()&&shape.valid()&&
               tuning.eye_height<=shape.height&&camera_clearance.valid();
    }
};

// One view record per core player record, paired by explicit stable identity.
// Velocity, contact caches and historical input edges are intentionally not
// saved: checkpoint resume means validated placement, not a mid-tick rewind.
struct RuntimeCheckpointView {
    PlayerCheckpointIdentity identity{};
    double yaw_degrees=0.0,pitch_degrees=0.0;
    ViewMode view=ViewMode::FirstPerson;
    [[nodiscard]] bool valid() const noexcept {
        return identity.valid()&&valid_view(view)&&std::isfinite(yaw_degrees)&&
               std::abs(yaw_degrees)<=180.0&&std::isfinite(pitch_degrees)&&
               std::abs(pitch_degrees)<=89.0;
    }
};
struct RuntimeSessionCheckpoint {
    SessionCheckpoint core{};
    std::array<RuntimeCheckpointView,maximum_checkpoint_players> views{};
};

namespace runtime_checkpoint_detail {
[[nodiscard]] inline bool same_identity(PlayerCheckpointIdentity a,
                                         PlayerCheckpointIdentity b) noexcept {
    return a.player_id==b.player_id&&a.rules_revision==b.rules_revision;
}
[[nodiscard]] inline bool valid_records(const RuntimeSessionCheckpoint& saved) noexcept {
    if(!session_codec_detail::valid_roster(saved.core))return false;
    for(std::size_t i=0;i<saved.core.player_count;++i) {
        const auto& view=saved.views[i];
        if(!view.valid()||!same_identity(view.identity,saved.core.players[i].identity))
            return false;
        EncodedPlayerCheckpoint record{};
        if(!encode_player_checkpoint(saved.core.players[i],record))return false;
    }
    return true;
}
[[nodiscard]] inline const RuntimeCheckpointView* find_view(
    const RuntimeSessionCheckpoint& saved,PlayerCheckpointIdentity identity) noexcept {
    for(std::size_t i=0;i<saved.core.player_count;++i)
        if(same_identity(saved.views[i].identity,identity))return &saved.views[i];
    return nullptr;
}
} // namespace runtime_checkpoint_detail

// Capture at one serialized simulation boundary. Derive checkpoint position
// only from the resolved body, never from a separate UI/physics cache.
[[nodiscard]] inline bool capture_runtime_session_checkpoint(
    const CampaignProgress& campaign,std::uint64_t checkpoint_id,
    const std::array<RuntimeSessionPlayer,maximum_checkpoint_players>& live,
    std::size_t count,RuntimeSessionCheckpoint& out) noexcept {
    if(count==0||count>live.size())return false;
    const auto mission=campaign.checkpoint(checkpoint_id);
    if(!mission)return false;
    RuntimeSessionCheckpoint next{};
    next.core.mission=*mission;next.core.player_count=count;
    for(std::size_t i=0;i<count;++i) {
        const auto& player=live[i];
        const auto& controller=player.movement.controller;
        if(!player.valid_configuration()||!player.movement.body.valid()||
           !std::isfinite(controller.yaw_degrees)||
           !std::isfinite(controller.pitch_degrees)||
           std::abs(controller.pitch_degrees)>player.tuning.pitch_limit||
           !valid_view(controller.view))return false;
        const auto position=player.movement.body.foot_position;
        const auto saved=capture_player_checkpoint(player.identity,*mission,
            player.vitals,player.inventory,{position.x,position.y,position.z});
        if(!saved)return false;
        next.core.players[i]=*saved;
        next.views[i]={player.identity,std::remainder(controller.yaw_degrees,360.0),
                       controller.pitch_degrees,controller.view};
    }
    if(!runtime_checkpoint_detail::valid_records(next))return false;
    out=next;return true;
}

// Validate every restored capsule and eye position as a batch against the
// already prepared checkpoint world, including inter-player overlap. The
// provider returns freshly queried grounded flags in the same request order;
// nullopt means the batch cannot safely be placed. It must be read-only.
struct RuntimeSpawnRequest {
    PlayerCheckpointIdentity identity{};
    Vec3 foot_position{};
    CharacterShape shape{};
    double eye_height=0.0;
};
struct RuntimeSpawnBatch {
    std::uint64_t mission_id=0,mission_revision=0,checkpoint_id=0;
    std::size_t count=0;
    std::array<RuntimeSpawnRequest,maximum_checkpoint_players> players{};
};
using RuntimeSpawnGrounding=std::array<bool,maximum_checkpoint_players>;

struct RuntimeRestoredCamera {
    PlayerCheckpointIdentity identity{};
    CameraIntent camera{};
};
struct RuntimeRestoreFrame {
    std::size_t count=0;
    std::array<RuntimeRestoredCamera,maximum_checkpoint_players> players{};
};

// All providers inspect the same prepared world and must not mutate it or
// the live session. SpawnAllowed(batch) -> optional<RuntimeSpawnGrounding>,
// ItemAllowed(player_id,item) -> bool, Sweep(player_id,CameraSweep) ->
// optional<CameraSweepResult>. Restore order is by stable identity rather
// than saved array index. On any rejection or exception all live objects
// and the published camera frame remain unchanged.
template<class SpawnAllowed,class ItemAllowed,class Sweep>
[[nodiscard]] bool restore_runtime_session_checkpoint(
    const RuntimeSessionCheckpoint& saved,CampaignProgress& campaign,
    std::array<RuntimeSessionPlayer,maximum_checkpoint_players>& live,
    std::size_t count,SpawnAllowed spawn_allowed,ItemAllowed item_allowed,
    Sweep sweep,RuntimeRestoreFrame& out) noexcept {
    if(count==0||count>live.size()||count!=saved.core.player_count||
       !runtime_checkpoint_detail::valid_records(saved))return false;
    try {
        auto next_campaign=campaign;
        auto next=live;
        std::array<SessionPlayerState,maximum_checkpoint_players> core{};
        for(std::size_t i=0;i<count;++i) {
            if(!next[i].valid_configuration())return false;
            core[i].identity=next[i].identity;
            core[i].vitals=next[i].vitals;
            core[i].inventory=next[i].inventory;
        }
        // Core validates mission, identity, rules, inventory and finite
        // position without publication. Complete world placement is checked
        // against the single batch below before committing to live state.
        const auto structural_position=[](std::uint64_t,const PlayerCheckpointPosition& p){
            return p.valid();
        };
        if(!restore_session_checkpoint(saved.core,next_campaign,core,count,
                                      structural_position,item_allowed))return false;
        RuntimeSpawnBatch request{};
        request.mission_id=saved.core.mission.mission_id;
        request.mission_revision=saved.core.mission.mission_revision;
        request.checkpoint_id=saved.core.mission.checkpoint_id;
        request.count=count;
        for(std::size_t i=0;i<count;++i) {
            const auto* view=runtime_checkpoint_detail::find_view(saved,next[i].identity);
            if(!view||std::abs(view->pitch_degrees)>next[i].tuning.pitch_limit)return false;
            next[i].vitals=core[i].vitals;next[i].inventory=core[i].inventory;
            const auto p=core[i].position;
            next[i].movement.body={Vec3{p.x,p.y,p.z},Vec3{},false};
            // Suppress any held jump until the first release after restore.
            next[i].movement.controller={view->yaw_degrees,view->pitch_degrees,view->view,true};
            request.players[i]={next[i].identity,next[i].movement.body.foot_position,
                                next[i].shape,next[i].tuning.eye_height};
        }
        const std::optional<RuntimeSpawnGrounding> grounding=spawn_allowed(request);
        if(!grounding)return false;
        RuntimeRestoreFrame frame{};
        frame.count=count;
        for(std::size_t i=0;i<count;++i) {
            auto& player=next[i];
            player.movement.body.grounded=(*grounding)[i];
            auto& restored=frame.players[i];
            restored.identity=player.identity;
            const auto id=player.identity.player_id;
            const CameraSweepProvider camera_query=[&sweep,id](const CameraSweep& query){
                return sweep(id,query);
            };
            if(!resolve_camera_clearance(player.movement.controller,player.tuning,
                player.camera_clearance,player.movement.body.foot_position,
                camera_query,restored.camera))return false;
        }
        campaign=next_campaign;live=next;out=frame;
        return true;
    }catch(...){return false;}
}

} // namespace mtb::fps
