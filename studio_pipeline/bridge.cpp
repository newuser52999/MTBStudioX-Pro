#include "course.hpp"
#include <algorithm>
#include <new>
#ifdef _WIN32
#define API extern "C" __declspec(dllexport)
#else
#define API extern "C"
#endif
using course::Game;
API Game* make_game(std::uint32_t seed){return new(std::nothrow) Game(seed);}
API void free_game(Game* game){delete game;}
// The Python side owns these fixed-length buffers. Snapshot reads never advance time.
API void observe(const Game* g,float* obs){
    const auto state=g->observe();
    std::copy(state.begin(),state.end(),obs);
}
API int advance(Game* g,int action,double* reward){
    *reward=g->step(action==1);return g->status;
}
API void read_course(const Game* g,double* output){
    for(auto h:g->layout){*output++=h.x;*output++=h.width;*output++=h.height;}
}

#include "policy.hpp"
// Test a candidate through the same evaluator used by the editor before activation.
API int evaluate_candidate(const char* data_path, std::uint32_t seed){
    try {
        const auto model=mtb::agent::Policy::load(std::filesystem::u8path(data_path));
        auto result=mtb::agent::play(model,seed);
        return result.passed ? result.ticks : -1;
    } catch (...) {return -2;}
}

#include "lab_policy.hpp"
using mtb::lab::Episode;
using mtb::lab::Task;
API Episode* lab_begin(int mode,std::uint32_t seed){
    if(mode<1 || mode>3)return nullptr;
    return new(std::nothrow) Episode(static_cast<Task>(mode),seed);
}
API void lab_end(Episode* episode){delete episode;}
API void lab_state(const Episode* episode,float* output){
    const auto state=episode->observe();
    std::copy(state.begin(),state.end(),output);
}
API int lab_step(Episode* episode,const float* controls){
    try{return episode->step({controls[0],controls[1],controls[2]});}
    catch(...){return -2;}
}
API int lab_evaluate(int mode,const char* path,std::uint32_t seed){
    if(mode<1||mode>3||!path)return -2;
    try{
        const auto task=static_cast<Task>(mode);
        const auto model=mtb::lab::Model::load(task,std::filesystem::u8path(path));
        const auto e=mtb::lab::play(task,model,seed);
        return e.status==1?e.decisions:-1;
    }catch(...){return -2;}
}
