#pragma once

#include "fps_player_vitals.hpp"
#include "fps_equipment_inventory.hpp"
#include "fps_campaign_progress.hpp"
#include <cmath>

namespace mtb::fps {

// Identity is assigned by the authoritative host. Rules revision changes
// whenever project item definitions or player rules become incompatible.
struct PlayerCheckpointIdentity {
    std::uint64_t player_id=0;
    std::uint64_t rules_revision=0;
    [[nodiscard]] bool valid() const noexcept {
        return player_id!=0 && rules_revision!=0;
    }
};
struct PlayerCheckpointPosition {
    double x=0,y=0,z=0;
    [[nodiscard]] bool valid() const noexcept {
        constexpr double limit=1000000000.0;
        const auto bounded=[=](double v){return std::isfinite(v)&&v>=-limit&&v<=limit;};
        return bounded(x)&&bounded(y)&&bounded(z);
    }
};
struct PlayerCheckpoint {
    PlayerCheckpointIdentity identity{};
    std::uint64_t mission_id=0, mission_revision=0, checkpoint_id=0;
    VitalsSnapshot vitals{};
    PlayerCheckpointPosition position{};
    std::array<std::optional<EquipmentItem>,EquipmentInventory::maximum_slots> items{};
    std::optional<std::size_t> selected{};
};

[[nodiscard]] inline std::optional<PlayerCheckpoint> capture_player_checkpoint(
    PlayerCheckpointIdentity identity,const MissionCheckpoint& mission,
    const PlayerVitals& vitals,const EquipmentInventory& inventory,
    PlayerCheckpointPosition position) noexcept {
    if (!identity.valid()||mission.mission_id==0||mission.mission_revision==0||
        mission.checkpoint_id==0||!position.valid()) return std::nullopt;
    PlayerCheckpoint result{};
    result.identity=identity;
    result.mission_id=mission.mission_id;
    result.mission_revision=mission.mission_revision;
    result.checkpoint_id=mission.checkpoint_id;
    result.position=position;
    result.vitals=vitals.snapshot();
    result.selected=inventory.selected_slot();
    for(std::size_t i=0;i<result.items.size();++i)result.items[i]=inventory.item(i);
    return result;
}

// Host validates position against the loaded game world and item definitions
// against the project catalog. No network authentication or collision IO here.
// Restore all three local state components together or leave them unchanged.
// Callbacks must not mutate the destination state and must be side-effect free.
template<class PositionAllowed,class ItemAllowed>
[[nodiscard]] bool restore_player_checkpoint(
    const PlayerCheckpoint& saved,PlayerCheckpointIdentity expected,
    const MissionCheckpoint& mission,PlayerVitals& vitals,
    EquipmentInventory& inventory,PlayerCheckpointPosition& position,
    PositionAllowed position_allowed,ItemAllowed item_allowed) {
    if(!expected.valid()||saved.identity.player_id!=expected.player_id||
        saved.identity.rules_revision!=expected.rules_revision||
        mission.mission_id==0||mission.mission_revision==0||mission.checkpoint_id==0||
        saved.mission_id!=mission.mission_id||
        saved.mission_revision!=mission.mission_revision||
        saved.checkpoint_id!=mission.checkpoint_id||!saved.position.valid())return false;
    auto next_vitals=vitals;
    if(!next_vitals.restore_snapshot(saved.vitals))return false;
    EquipmentInventory next_inventory{};
    for(std::size_t i=0;i<saved.items.size();++i) {
        if(!saved.items[i])continue;
        const auto& item=*saved.items[i];
        if(!item.valid()||!item_allowed(item)||!next_inventory.equip(i,item))return false;
    }
    if(saved.selected) {
        if(!next_inventory.select(*saved.selected))return false;
    } else if(next_inventory.count()!=0U)return false;
    if(!position_allowed(saved.position))return false;
    vitals=next_vitals;
    inventory=next_inventory;
    position=saved.position;
    return true;
}

} // namespace mtb::fps
