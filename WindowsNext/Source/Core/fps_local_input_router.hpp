#pragma once

#include "fps_player_controller.hpp"
#include "fps_split_screen_roster.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mtb::fps {

inline constexpr std::size_t local_input_axis_count=8U;
inline constexpr std::size_t local_input_button_count=32U;

struct InputAxisBinding {
    std::size_t axis=0;
    bool inverted=false;
    double dead_zone=0.0;
    [[nodiscard]] bool valid() const noexcept {
        return axis<local_input_axis_count&&std::isfinite(dead_zone)&&
               dead_zone>=0.0&&dead_zone<=0.95;
    }
    [[nodiscard]] double map(double value) const noexcept {
        const double magnitude=std::abs(value);
        if(magnitude<=dead_zone)return 0.0;
        const double scaled=std::copysign((magnitude-dead_zone)/(1.0-dead_zone),value);
        return inverted?-scaled:scaled;
    }
};

struct LocalInputMapping {
    // Logical raw axes are populated by the host (including digital keys).
    std::array<InputAxisBinding,4> axes{{{0,false,0.0},{1,false,0.0},
                                         {2,false,0.0},{3,false,0.0}}};
    std::size_t sprint_button=0, jump_button=1;
    bool mouse_enabled=false, invert_mouse_y=false;
    [[nodiscard]] bool valid() const noexcept {
        if(sprint_button>=local_input_button_count||
           jump_button>=local_input_button_count||sprint_button==jump_button)return false;
        for(std::size_t i=0;i<axes.size();++i) {
            if(!axes[i].valid())return false;
            for(std::size_t j=0;j<i;++j)if(axes[i].axis==axes[j].axis)return false;
        }
        return true;
    }
};

struct LocalInputBinding {
    std::uint64_t player_id=0, device_id=0;
    std::size_t seat=0;
    LocalInputMapping mapping{};
};

struct LocalInputSample {
    // device_id is a host-owned logical input device, not a network device ID.
    std::uint64_t device_id=0, binding_revision=0, frame=0;
    std::array<double,local_input_axis_count> axes{};
    std::uint32_t buttons=0;
    double mouse_right=0.0, mouse_up=0.0;
    [[nodiscard]] bool valid() const noexcept {
        if(device_id==0||binding_revision==0||frame==0||
           !std::isfinite(mouse_right)||!std::isfinite(mouse_up)||
           std::abs(mouse_right)>100000.0||std::abs(mouse_up)>100000.0)return false;
        for(double axis:axes)
            if(!std::isfinite(axis)||axis<-1.0||axis>1.0)return false;
        return true;
    }
};

enum class LocalInputStatus : std::uint8_t { Unbound, Missing, Ready };
struct RoutedLocalInput {
    std::uint64_t player_id=0;
    std::size_t seat=0;
    LocalInputStatus status=LocalInputStatus::Unbound;
    ControllerInput input{};
};
struct LocalInputFrame {
    std::uint64_t binding_revision=0, frame=0;
    std::size_t count=0;
    std::array<RoutedLocalInput,maximum_local_players> players{};
};

// Host-owned, serialized per session; use the same roster instance throughout.
// Configure a fresh, monotonically
// increasing binding revision on device/roster lifecycle changes (including
// reconnect or new session). The host must tag newly collected samples with
// that revision and frame; no device or network authentication happens here.
class LocalInputRouter final {
    std::array<std::optional<LocalInputBinding>,maximum_local_players> bindings_{};
    std::uint64_t revision_=0,last_frame_=0,roster_revision_=0;
public:
    [[nodiscard]] std::uint64_t revision() const noexcept {return revision_;}

    // Replace the entire set of local mappings atomically. A given device
    // may control at most one local player; one binding per local seat.
    [[nodiscard]] bool configure(const SplitScreenRoster& roster,
        std::uint64_t revision,
        const std::array<LocalInputBinding,maximum_local_players>& bindings,
        std::size_t count) noexcept {
        if(revision==0||revision<=revision_||roster.local_revision()==0||
           count>bindings.size())return false;
        decltype(bindings_) next{};
        for(std::size_t i=0;i<count;++i) {
            const auto& b=bindings[i];
            const auto p=roster.connected_local_at(b.seat);
            if(!p||p->player_id!=b.player_id||b.device_id==0||
               !b.mapping.valid()||next[b.seat])return false;
            for(const auto& existing:next)
                if(existing&&existing->device_id==b.device_id)return false;
            next[b.seat]=b;
        }
        bindings_=next;revision_=revision;last_frame_=0;
        roster_revision_=roster.local_revision();
        return true;
    }

    // Complete current input snapshot, never a cached device state. Missing
    // or unbound local players get neutral inputs and explicit status.
    // Replayed/malformed frames fail closed with empty output, without
    // consuming the frame index. The host must not advance controllers with
    // failed frames or reuse the last input. Frame gaps are allowed.
    [[nodiscard]] bool route(const SplitScreenRoster& roster,std::uint64_t frame,
        const std::array<LocalInputSample,maximum_local_players>& samples,
        std::size_t count,LocalInputFrame& out) noexcept {
        out={};
        if(revision_==0||roster.local_revision()!=roster_revision_||
           frame==0||frame<=last_frame_||count>samples.size())return false;
        std::array<const LocalInputSample*,maximum_local_players> by_seat{};
        for(std::size_t i=0;i<count;++i) {
            const auto& sample=samples[i];
            if(!sample.valid()||sample.frame!=frame||
               sample.binding_revision!=revision_)return false;
            std::size_t seat=0;
            for(;seat<bindings_.size();++seat)
                if(bindings_[seat]&&bindings_[seat]->device_id==sample.device_id)break;
            if(seat==bindings_.size()||by_seat[seat])return false;
            by_seat[seat]=&sample;
        }
        LocalInputFrame next{};
        next.frame=frame;next.binding_revision=revision_;
        for(std::size_t seat=0;seat<bindings_.size();++seat) {
            const auto p=roster.connected_local_at(seat);
            if(!p)continue;
            auto& result=next.players[next.count++];
            result.player_id=p->player_id;result.seat=seat;
            const auto& binding=bindings_[seat];
            if(!binding||binding->player_id!=p->player_id)continue;
            result.status=LocalInputStatus::Missing;
            const auto* sample=by_seat[seat];
            if(!sample)continue;
            const auto& m=binding->mapping;
            const auto axis=[&](std::size_t i){
                return m.axes[i].map(sample->axes[m.axes[i].axis]);
            };
            const auto down=[&](std::size_t i){
                return (sample->buttons&(std::uint32_t{1}<<i))!=0U;
            };
            result.input.move_right=axis(0);result.input.move_forward=axis(1);
            result.input.stick_look_right=axis(2);result.input.stick_look_up=axis(3);
            result.input.sprint=down(m.sprint_button);result.input.jump=down(m.jump_button);
            if(m.mouse_enabled) {
                result.input.mouse_right=sample->mouse_right;
                result.input.mouse_up=m.invert_mouse_y?-sample->mouse_up:sample->mouse_up;
            }
            result.status=LocalInputStatus::Ready;
        }
        out=next;last_frame_=frame;
        return true;
    }
};

} // namespace mtb::fps
