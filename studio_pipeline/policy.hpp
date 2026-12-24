#pragma once
#include "course.hpp"
#include <filesystem>
#include <fstream>
#include <locale>
#include <stdexcept>

namespace mtb::agent {
// Fixed-shape inference for the 6 -> 24 -> 1 actor. No Python or network on the frame path.
struct Policy {
    std::array<float,193> values{{
#include "default_policy.inc"
    }};
    static Policy load(const std::filesystem::path& path) {
        if (std::filesystem::file_size(path)>8192) throw std::runtime_error("oversized policy");
        std::ifstream in(path);
        in.imbue(std::locale::classic());
        std::string tag;
        if (!(in>>tag) || tag!="MTBJUMP1") throw std::runtime_error("invalid policy");
        Policy model;
        for (float& v:model.values)
            if (!(in>>v) || !std::isfinite(v) || std::abs(v)>100) throw std::runtime_error("invalid weight");
        if (!(in>>std::ws).eof()) throw std::runtime_error("unexpected data");
        return model;
    }

    bool jump(const course::Observation& state) const {
        constexpr std::size_t inputs=6, hidden=24, biases=inputs*hidden;
        float logit=values.back();
        for (std::size_t i=0;i<hidden;++i) {
            float z=values[biases+i];
            for (std::size_t j=0;j<inputs;++j) z+=state[j]*values[i*inputs+j];
            logit+=std::tanh(z)*values[biases+hidden+i];
        }
        return logit>=0;
    }
};

struct Result {
    int ticks=0;
    int cleared=0;
    int jumps=0;
    bool passed=false;
};

inline Result play(const Policy& policy, std::uint32_t seed, std::ostream* trace=nullptr,
                   std::ostream* metadata=nullptr) {
    course::Game game(seed);
    Result result;
    auto write=[&](bool action) {
        if(trace) *trace<<game.tick<<','<<game.body.x<<','<<-game.body.y<<','<<game.body.vx<<','
                        <<-game.body.vy<<','<<game.body.grounded<<','<<action<<','<<game.next<<','<<game.status<<'\n';
    };
    if(trace){
        trace->imbue(std::locale::classic());
        trace->precision(12);
        *trace<<"tick,x,height,vx,vy,grounded,jump,cleared,status\n";
        write(false);
    }
    while(!game.status){
        const bool action=game.body.grounded && game.tick%6==0 && policy.jump(game.observe());
        game.step(action);
        result.jumps+=action?1:0;
        write(action);
    }
    result.ticks=game.tick;
    result.cleared=game.next;
    result.passed=game.status==1;
    if(metadata){
        metadata->imbue(std::locale::classic());
        metadata->precision(15);
        *metadata<<"{\"seed\":"<<seed<<",\"length\":"<<game.tick<<",\"passed\":"
                 <<(result.passed?"true":"false")<<",\"obstacles\":[";
        bool first=true;
        for(const auto& h:game.layout){
            if(!first)*metadata<<',';
            first=false;
            *metadata<<'['<<h.x<<','<<h.width<<','<<h.height<<']';
        }
        *metadata<<"]}\n";
    }
    return result;
}

inline Result record(const Policy& model,const std::filesystem::path& directory) {
    std::filesystem::create_directories(directory);
    std::ofstream trace(directory/"trace.csv"), meta(directory/"episode.json");
    trace.exceptions(std::ios::badbit|std::ios::failbit);
    meta.exceptions(std::ios::badbit|std::ios::failbit);
    auto result=play(model,271828,&trace,&meta);
    trace.close();
    meta.close();
    return result;
}
} // namespace mtb::agent
