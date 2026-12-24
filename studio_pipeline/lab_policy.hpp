#pragma once
#include "scenarios.hpp"
#include <filesystem>
#include <fstream>
#include <locale>
#include <stdexcept>

namespace mtb::lab {
// Tensor order is first layer weights and bias, then output weights and bias.
struct Model {
    std::array<float,291> values{};
    Controls predict(const State& input)const{
        Controls result{values[288],values[289],values[290]};
        for(int i=0;i<24;++i){
            float z=values[192+i];
            for(int k=0;k<8;++k)z+=values[8*i+k]*input[k];
            const float h=std::tanh(z);
            for(int k=0;k<3;++k)result[k]+=h*values[216+24*k+i];
        }
        return result;
    }
    static Model load(Task task,const std::filesystem::path& path){
        if(std::filesystem::file_size(path)>16384)throw std::runtime_error("policy size");
        std::ifstream in(path);
        in.imbue(std::locale::classic());
        std::string header,mode;
        if(!(in>>header>>mode)||header!="MTBLAB1"||mode!=name(task))
            throw std::runtime_error("wrong policy type");
        Model model;
        for(float& v:model.values)
            if(!(in>>v)||!std::isfinite(v)||std::abs(v)>100)throw std::runtime_error("bad policy");
        if(!(in>>std::ws).eof())throw std::runtime_error("extra data");
        return model;
    }
};

inline Episode play(Task task,const Model& model,std::uint32_t seed,std::ostream* trace=nullptr){
    Episode e(task,seed);
    if(trace){
        trace->imbue(std::locale::classic());
        *trace<<"decision,x,y,speed,health,enemy_health,action0,action1,action2,progress,status\n";
    }
    while(!e.status){
        const auto controls=model.predict(e.observe());
        e.step(controls);
        if(trace){
            *trace<<e.decisions<<',';
            if(task==Task::Combat)*trace<<e.duel.gap<<",0,0,"<<e.duel.player<<','<<e.duel.enemy;
            if(task==Task::Racing)*trace<<e.race.x<<','<<e.race.y<<','<<e.race.speed<<",0,0";
            if(task==Task::Npc)*trace<<e.npc.pose.x<<','<<e.npc.pose.y<<",0,0,0";
            for(float value:controls)*trace<<','<<value;
            *trace<<','<<e.progress<<','<<e.status<<'\n';
        }
    }
    return e;
}
} // namespace mtb::lab
