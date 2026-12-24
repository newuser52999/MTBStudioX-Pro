#pragma once
#include "lab_policy.hpp"

namespace mtb::lab {
inline Model bundled(Task task){
    switch(task){
        case Task::Combat:return Model{{
#include "combat.inc"
        }};
        case Task::Racing:return Model{{
#include "racing.inc"
        }};
        case Task::Npc:return Model{{
#include "npc.inc"
        }};
    }
    throw std::runtime_error("unknown task");
}

inline Episode record(Task task,const Model& model,const std::filesystem::path& directory){
    std::ofstream trace(directory/"trace.csv"), info(directory/"episode.json");
    trace.exceptions(std::ios::badbit|std::ios::failbit);
    info.exceptions(std::ios::badbit|std::ios::failbit);
    auto e=play(task,model,demo_seed,&trace);
    info.imbue(std::locale::classic());
    info<<"{\"task\":\""<<name(task)<<"\",\"seed\":"<<demo_seed<<",\"decisions\":"<<e.decisions
        <<",\"progress\":"<<e.progress<<",\"goal\":"<<goal(task)
        <<",\"passed\":"<<(e.status==1?"true":"false")<<"}\n";
    trace.close();
    info.close();
    return e;
}
} // namespace mtb::lab
