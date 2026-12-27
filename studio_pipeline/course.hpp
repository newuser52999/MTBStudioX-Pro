#pragma once
#include "../WindowsNext/Source/Core/platformer_motion.hpp"
#include <array>
#include <cstdint>

namespace course {
constexpr int hz=120, limit=1440, hurdles=5;
constexpr double dt=1.0/hz, radius=.22;
using Observation=std::array<float,6>;
struct Hurdle { double x, width, height; };

struct Game {
    mtb::platformer::Motion body{};
    mtb::platformer::Tuning tuning{};
    std::array<Hurdle,hurdles> layout{};
    int next=0, tick=0, status=0; // 1 finished, -1 hit or timeout
    explicit Game(std::uint32_t seed) {
        auto unit=[&seed](){
            seed=1664525u*seed+1013904223u;
            return (seed>>8)/16777216.0;
        };
        tuning.run_speed=5+3*unit();
        body.vx=tuning.run_speed;
        body.grounded=true;
        double x=0;
        for(auto& obstacle:layout){
            x+=7.5+unit()*3;
            obstacle={x,.45+.5*unit(),.55+.78*unit()};
        }
    }
    Observation observe() const {
        Hurdle h=next<hurdles ? layout[next] : Hurdle{body.x+20,0,0};
        return {float((h.x-body.x-radius)/10),float(body.vx/8),float(-body.y/3),
                float(-body.vy/12),float(h.height/2),float(h.width)};
    }
    // A forward runner chooses wait (0) or jump (1) while grounded.
    double step(bool jump){
        if(status) return 0;
        const bool accepted=jump && body.grounded;
        mtb::platformer::step(body,tuning,{1.0,accepted,false},dt);
        ++tick;
        if(body.y>=0){
            body.y=body.vy=0;
            body.grounded=true;
        }
        double reward=-.001-(accepted?.01:0);
        if(next<hurdles){
            const auto& h=layout[next];
            if(body.x-radius>h.x+h.width){++next;reward+=1;}
            else if(body.x+radius>=h.x && -body.y<h.height){status=-1;return -1;}
        }
        if(next==hurdles && body.x>layout.back().x+4 && body.grounded){
            status=1;
            return reward+2;
        }
        if(tick>=limit){status=-1;return -1;}
        return reward;
    }
};
} // namespace course
