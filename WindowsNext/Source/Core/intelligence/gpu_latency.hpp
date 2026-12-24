#pragma once
#include "gpu_experiment.hpp"
#include <chrono>

namespace mtb::ai::v2::gpu {
// GUI-thread state for completed editor resize jobs only. Dimensions and
// elapsed times are deliberately absent from the durable event and prompt.
class LatencyWatch {
public:
    using Clock=std::chrono::steady_clock;
private:
    Shape last_{};
    Method method_=Method::Original;
    std::array<double,5> recent_{};
    unsigned collected_=0,next_=0,slow_=0;
    Clock::time_point eligible_{},previous_{};
public:
    void reset_series(){
        last_={};
        method_=Method::Original;
        collected_=next_=slow_=0;
    }
    bool observe(Method m,Shape s,double ms,Clock::time_point now=Clock::now()){
        if(now<eligible_||!std::isfinite(ms)||ms<=0||!s.supports(m)){
            reset_series();
            return false;
        }
        // Do not compare a cold resize after an idle period against warm
        // jobs from before the pause. Keep the retest cooldown intact.
        const bool stale=now<previous_||now-previous_>=std::chrono::minutes(1);
        previous_=now;
        if(stale||m!=method_||s.w!=last_.w||s.h!=last_.h||s.dw!=last_.dw||s.dh!=last_.dh){
            reset_series();
            method_=m;
            last_=s;
            return false; // cold first allocation
        }
        if(collected_==recent_.size()){
            auto sorted=recent_;
            std::sort(sorted.begin(),sorted.end());
            const auto median=sorted[2];
            // Require both a relative change and an absolute margin.
            // Freeze the reference window while a slowdown is suspected.
            if(ms>1.5*median&&ms>median+0.5){
                if(++slow_<3)return false;
                eligible_=now+std::chrono::minutes(10);
                reset_series();
                return true;
            }
        }
        slow_=0;
        recent_[next_]=ms;
        next_=(next_+1)%recent_.size();
        if(collected_<recent_.size())++collected_;
        return false;
    }
};
}
