#pragma once
#include "fps_split_screen_roster.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mtb::fps {
struct ViewportScaleOptions {
    float minimum=0.5f, maximum=1.0f, initial=1.0f;
    float smoothing=0.2f, step=0.05f;
    std::uint32_t settling_samples=8;
    [[nodiscard]] bool valid() const noexcept {
        return std::isfinite(minimum)&&std::isfinite(maximum)&&std::isfinite(initial)&&
            std::isfinite(smoothing)&&std::isfinite(step)&&minimum>0&&maximum<=1&&
            minimum<=initial&&initial<=maximum&&smoothing>0&&smoothing<=1&&
            step>0&&step<=1&&settling_samples>0&&settling_samples<=1000;
    }
};
struct ViewportTiming {
    std::uint64_t player_id=0;
    float measured_gpu_ms=0, budget_ms=0;
};
struct ViewportRenderScale {
    std::uint64_t player_id=0;
    float scale=1;
};
struct ViewportScalePlan {
    std::size_t count=0;
    std::array<ViewportRenderScale,maximum_local_players> views{};
};
// Caller supplies measured per-view GPU timings and apportioned budgets.
// Pure frame-thread policy; renderer, HUD dimensions and MTB LSR are external.
// Preserve scale history by player identity across viewport reflow.
class ViewportScalePolicy final {
    struct State {
        std::uint64_t id=0;
        float scale=1, ratio=1;
        int direction=0;
        std::uint32_t streak=0;
    };
    ViewportScaleOptions options_{};
    std::array<State,maximum_local_players> history_{};
public:
    [[nodiscard]] bool configure(ViewportScaleOptions options) noexcept {
        if(!options.valid())return false;
        options_=options; history_={}; return true;
    }
    [[nodiscard]] bool update(const LocalViewportLayout& layout,
        std::span<const ViewportTiming> timings, ViewportScalePlan& out) noexcept {
        if(layout.count>maximum_local_players||timings.size()!=layout.count)return false;
        std::array<State,maximum_local_players> next{};
        ViewportScalePlan plan{}; plan.count=layout.count;
        for(std::size_t i=0;i<layout.count;++i){
            const auto& view=layout.viewports[i];
            if(!view.player_id||!view.width||!view.height)return false;
            for(std::size_t j=0;j<i;++j)
                if(layout.viewports[j].player_id==view.player_id)return false;
            const ViewportTiming* sample=nullptr;
            for(const auto& t:timings)if(t.player_id==view.player_id){
                if(sample)return false;
                sample=&t;
            }
            if(!sample||!std::isfinite(sample->measured_gpu_ms)||
               !std::isfinite(sample->budget_ms)||sample->measured_gpu_ms<0||
               sample->budget_ms<=0)return false;
            const float ratio=sample->measured_gpu_ms/sample->budget_ms;
            if(!std::isfinite(ratio))return false;
            // Bound extreme spikes before smoothing to avoid overflow.
            const float bounded=(std::min)(ratio,10.0f);
            State state{view.player_id,options_.initial,bounded,0,0};
            for(const auto& old:history_)if(old.id==view.player_id){
                state=old;
                state.ratio+=(bounded-state.ratio)*options_.smoothing;
                break;
            }
            // A stale smoothed spike alone must not advance the settling streak.
            const int direction=(state.ratio>1.10f&&bounded>1.10f)?-1:
                ((state.ratio<0.85f&&bounded<0.85f)?1:0);
            state.streak=direction==0?0U:(direction==state.direction?state.streak+1U:1U);
            state.direction=direction;
            if(state.streak>=options_.settling_samples){
                state.scale=std::clamp(state.scale+static_cast<float>(direction)*options_.step,
                    options_.minimum,options_.maximum);
                state.streak=0;
            }
            next[i]=state; plan.views[i]={state.id,state.scale};
        }
        history_=next; out=plan; return true;
    }
};
} // namespace mtb::fps
