#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace mtb::fps {

inline constexpr std::size_t maximum_mission_objectives=64U;
struct ObjectiveSpec {
    std::uint64_t objective_id=0;
    std::uint32_t target_count=0;
    bool required=true;
    [[nodiscard]] bool valid() const noexcept {
        return objective_id!=0 && target_count>0 && target_count<=1000000U;
    }
};
struct ObjectiveProgress {
    ObjectiveSpec spec{};
    std::uint32_t completed_count=0;
    [[nodiscard]] bool complete() const noexcept {
        return spec.valid() && completed_count==spec.target_count;
    }
};

struct MissionCheckpoint {
    std::uint64_t checkpoint_id=0;
    std::uint64_t mission_id=0;
    std::uint64_t mission_revision=0;
    std::uint64_t last_event_sequence=0;
    bool ordered_required=false;
    std::size_t objective_count=0;
    std::array<ObjectiveProgress,maximum_mission_objectives> objectives{};
};

enum class MissionEventResult : std::uint8_t {
    Applied, Invalid, UnknownObjective, AlreadyComplete, PrerequisitePending,
    Replayed, SequenceGap
};

// One instance per authoritative mission, shared by all participating players.
// Network/host validates player authority and assigns globally ordered event
// sequences. Clients do not directly submit their own sequence or counters.
class CampaignProgress final {
    std::uint64_t mission_id_=0;
    std::uint64_t mission_revision_=0;
    std::uint64_t last_event_sequence_=0;
    bool ordered_required_=false;
    std::size_t count_=0;
    std::array<ObjectiveProgress,maximum_mission_objectives> objectives_{};

    [[nodiscard]] bool unlocked(std::size_t index) const noexcept {
        if (!ordered_required_ || !objectives_[index].spec.required) return true;
        for (std::size_t j=0;j<index;++j)
            if (objectives_[j].spec.required && !objectives_[j].complete()) return false;
        return true;
    }
    [[nodiscard]] std::optional<std::size_t> find(std::uint64_t id) const noexcept {
        for (std::size_t i=0;i<count_;++i)
            if (objectives_[i].spec.objective_id==id) return i;
        return std::nullopt;
    }
public:
    // Defining a mission is explicit and transactional. Revision is chosen by
    // the project and must change when the mission definition changes.
    [[nodiscard]] bool configure(
        std::uint64_t mission_id,std::uint64_t revision,bool ordered_required,
        const std::vector<ObjectiveSpec>& specs) noexcept {
        if (mission_id==0 || revision==0 || specs.empty() ||
            specs.size()>maximum_mission_objectives) return false;
        std::array<ObjectiveProgress,maximum_mission_objectives> next{};
        bool required=false;
        for (std::size_t i=0;i<specs.size();++i) {
            if (!specs[i].valid()) return false;
            for (std::size_t j=0;j<i;++j)
                if (specs[j].objective_id==specs[i].objective_id) return false;
            next[i].spec=specs[i];
            required=required||specs[i].required;
        }
        if (!required) return false;
        mission_id_=mission_id;mission_revision_=revision;
        ordered_required_=ordered_required;count_=specs.size();
        objectives_=next;last_event_sequence_=0;
        return true;
    }
    [[nodiscard]] std::size_t objective_count() const noexcept { return count_; }
    [[nodiscard]] std::uint64_t last_event_sequence() const noexcept { return last_event_sequence_; }
    [[nodiscard]] bool complete() const noexcept {
        if (mission_id_==0) return false;
        for (std::size_t i=0;i<count_;++i)
            if (objectives_[i].spec.required && !objectives_[i].complete()) return false;
        return true;
    }
    [[nodiscard]] std::optional<ObjectiveProgress> objective(std::uint64_t id) const noexcept {
        const auto index=find(id);
        if (!index) return std::nullopt;
        return objectives_[*index];
    }

    // Sequence starts at 1 and advances only for accepted events. The host
    // must deduplicate source events before assignment; sequence replay/gap
    // detection protects this stream, not the underlying network transport.
    [[nodiscard]] MissionEventResult apply(
        std::uint64_t sequence,std::uint64_t objective_id,std::uint32_t amount) noexcept {
        if (mission_id_==0 || sequence==0 || objective_id==0 || amount==0)
            return MissionEventResult::Invalid;
        if (sequence<=last_event_sequence_) return MissionEventResult::Replayed;
        if (last_event_sequence_==(std::numeric_limits<std::uint64_t>::max)() ||
            sequence!=last_event_sequence_+1U) return MissionEventResult::SequenceGap;
        const auto index=find(objective_id);
        if (!index) return MissionEventResult::UnknownObjective;
        auto& target=objectives_[*index];
        if (target.complete()) return MissionEventResult::AlreadyComplete;
        if (!unlocked(*index)) return MissionEventResult::PrerequisitePending;
        target.completed_count+=(std::min)(amount,target.spec.target_count-target.completed_count);
        last_event_sequence_=sequence;
        return MissionEventResult::Applied;
    }

    [[nodiscard]] std::optional<MissionCheckpoint> checkpoint(std::uint64_t id) const noexcept {
        if (mission_id_==0 || id==0) return std::nullopt;
        return MissionCheckpoint{id,mission_id_,mission_revision_,last_event_sequence_,
                                 ordered_required_,count_,objectives_};
    }
    // Restore only a trusted host checkpoint for the exact configured mission.
    // World/inventory/player state and durable/network serialization are external.
    // Host must start a new transport epoch when rolling back to an older
    // sequence, to prevent stale messages from the previous timeline.
    [[nodiscard]] bool restore(const MissionCheckpoint& checkpoint_value) noexcept {
        if (mission_id_==0 || checkpoint_value.checkpoint_id==0 ||
            checkpoint_value.mission_id!=mission_id_ ||
            checkpoint_value.mission_revision!=mission_revision_ ||
            checkpoint_value.ordered_required!=ordered_required_ ||
            checkpoint_value.objective_count!=count_) return false;
        bool prerequisites_complete=true;
        std::uint64_t minimum_events=0,maximum_events=0;
        for (std::size_t i=0;i<count_;++i) {
            const auto& expected=objectives_[i].spec;
            const auto& candidate=checkpoint_value.objectives[i];
            if (candidate.spec.objective_id!=expected.objective_id ||
                candidate.spec.target_count!=expected.target_count ||
                candidate.spec.required!=expected.required ||
                candidate.completed_count>expected.target_count) return false;
            if (ordered_required_ && expected.required && !prerequisites_complete &&
                candidate.completed_count!=0U) return false;
            if (expected.required && !candidate.complete()) prerequisites_complete=false;
            if (candidate.completed_count!=0U) ++minimum_events;
            maximum_events+=candidate.completed_count;
        }
        // Every accepted event adds at least one unit to exactly one objective.
        if (checkpoint_value.last_event_sequence<minimum_events ||
            checkpoint_value.last_event_sequence>maximum_events) return false;
        for (std::size_t i=0;i<count_;++i)
            objectives_[i].completed_count=checkpoint_value.objectives[i].completed_count;
        last_event_sequence_=checkpoint_value.last_event_sequence;
        return true;
    }
};

} // namespace mtb::fps
