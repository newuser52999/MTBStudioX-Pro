#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <limits>

struct Vec2Q16 { std::int64_t x=0, y=0; };
struct MotionSample {
    std::uint32_t tick=0;
    Vec2Q16 position{};
    bool valid=false;
};
struct Prediction {
    Vec2Q16 position{};
    Vec2Q16 velocity_per_tick{};
    std::uint16_t confidence_permille=0;
    bool valid=false;
};

class FixedPointMovementPredictor {
public:
    static constexpr std::size_t History=4;
    static constexpr std::uint32_t MaxHorizonTicks=24; // 200 ms at 120 Hz
    static constexpr std::int64_t MaxSpeedQ16=8LL<<16; // 8 world units per simulation second converted by caller's scale
    static constexpr std::int64_t MaxAccelerationQ16=1LL<<14;

    bool observe(MotionSample sample) {
        if(!sample.valid) return false;
        if(count_>0) {
            const auto& last=samples_[(next_+History-1)%History];
            if(sample.tick<=last.tick) return false;
            const std::uint32_t delta=sample.tick-last.tick;
            if(delta>120) { clear(); }
        }
        samples_[next_]=sample;
        next_=(next_+1)%History;
        if(count_<History) ++count_;
        return true;
    }

    Prediction predict(std::uint32_t now,std::uint32_t horizon) const {
        Prediction out{};
        if(count_<2 || horizon==0 || horizon>MaxHorizonTicks) return out;
        const auto& newest=samples_[(next_+History-1)%History];
        const auto& previous=samples_[(next_+History-2)%History];
        if(now<newest.tick || now-newest.tick>12 || newest.tick<=previous.tick) return out;
        const std::uint32_t elapsed=newest.tick-previous.tick;
        Vec2Q16 velocity{
            clamp_abs((newest.position.x-previous.position.x)/static_cast<std::int64_t>(elapsed),MaxSpeedQ16),
            clamp_abs((newest.position.y-previous.position.y)/static_cast<std::int64_t>(elapsed),MaxSpeedQ16)
        };
        Vec2Q16 acceleration{};
        if(count_>=3) {
            const auto& older=samples_[(next_+History-3)%History];
            if(previous.tick>older.tick) {
                const auto prior_dt=static_cast<std::int64_t>(previous.tick-older.tick);
                const auto prior_vx=(previous.position.x-older.position.x)/prior_dt;
                const auto prior_vy=(previous.position.y-older.position.y)/prior_dt;
                acceleration.x=clamp_abs((velocity.x-prior_vx)/static_cast<std::int64_t>(elapsed),MaxAccelerationQ16);
                acceleration.y=clamp_abs((velocity.y-prior_vy)/static_cast<std::int64_t>(elapsed),MaxAccelerationQ16);
            }
        }
        const auto h=static_cast<std::int64_t>(horizon);
        out.position.x=newest.position.x+velocity.x*h+(acceleration.x*h*(h+1))/2;
        out.position.y=newest.position.y+velocity.y*h+(acceleration.y*h*(h+1))/2;
        out.velocity_per_tick={velocity.x+acceleration.x*h,velocity.y+acceleration.y*h};
        const std::uint16_t base=count_==History?900:count_==3?750:550;
        const std::uint32_t age=now-newest.tick;
        out.confidence_permille=static_cast<std::uint16_t>(age>0?base-(std::min<std::uint32_t>(age,12)*base/16):base);
        out.valid=true;
        return out;
    }

    void clear() { samples_={}; next_=0; count_=0; }
    std::size_t sample_count() const { return count_; }

private:
    static std::int64_t clamp_abs(std::int64_t v,std::int64_t limit) {
        return std::clamp(v,-limit,limit);
    }
    std::array<MotionSample,History> samples_{};
    std::size_t next_=0;
    std::size_t count_=0;
};

int main() {
    FixedPointMovementPredictor p{};
    constexpr std::int64_t one=1LL<<16;
    if(!p.observe({10,{0,0},true})) return EXIT_FAILURE;
    if(!p.observe({11,{one,0},true})) return EXIT_FAILURE;
    auto first=p.predict(11,12);
    if(!first.valid || first.position.x!=13*one/1) return EXIT_FAILURE;
    if(p.observe({11,{2*one,0},true})) return EXIT_FAILURE; // reject out-of-order sample
    if(p.predict(11,25).valid) return EXIT_FAILURE; // bounded horizon
    if(p.predict(30,12).valid) return EXIT_FAILURE; // stale observation

    FixedPointMovementPredictor accel{};
    accel.observe({1,{0,0},true});
    accel.observe({2,{one,0},true});
    accel.observe({3,{3*one,0},true});
    auto forecast=accel.predict(3,2);
    if(!forecast.valid || forecast.position.x<=3*one) return EXIT_FAILURE;

    accel.clear();
    if(accel.sample_count()!=0 || accel.predict(3,1).valid) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
