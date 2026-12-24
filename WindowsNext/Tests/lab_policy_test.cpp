#include "../../studio_pipeline/lab_replay.hpp"
#include <iostream>
#include <sstream>

using namespace mtb::lab;

static bool mechanics(Task task){
    Episode e(task,12345);
    if(task==Task::Combat){
        if(strike(1.6,100,52,false)!=100 || strike(1,100,52,true)!=87)return false;
        e.duel.gap=1;
        e.duel.windup=1;
        e.step({0,1,0});
        if(e.duel.player!=87)return false;
        e.step({0,0,1});
        e.step({0,0,1});
        return e.progress==1 && e.duel.enemy==75;
    }
    if(task==Task::Racing){
        e.race.y=e.race.center(0)+3;
        if(e.step({0,0,0})!=-1 || e.progress!=0)return false;
        Episode brake(task,12345);
        const double speed=brake.race.speed;
        brake.step({0,-1,0});
        return brake.race.speed<speed;
    }
    e.npc.pose.x=0;
    e.npc.pose.y=4.95;
    return e.step({0,1,0})==-1 && e.progress==0;
}

int main(int argc,char** argv){
    if(argc!=2)return 1;
    const auto task=static_cast<Task>(std::stoi(argv[1]));
    if(!mechanics(task))return 2;
    const auto model=bundled(task);
    std::ostringstream first,second;
    auto result=play(task,model,demo_seed,&first);
    play(task,model,demo_seed,&second);
    if(result.status!=1 || result.progress!=goal(task) || first.str()!=second.str())return 3;
    if(play(task,Model{},demo_seed).status!=-1)return 4;
    int passed=0;
    for(unsigned seed=82000;seed<82128;++seed)passed+=play(task,model,seed).status==1;
    std::cout<<name(task)<<" "<<passed<<"/128 fresh scenarios passed\n";
    if(passed<115)return 5;
    const auto file=std::string(name(task))+"-sample.mtb";
    {
        std::ofstream out(file);
        out.precision(10);
        out<<"MTBLAB1 "<<name(task)<<'\n';
        for(float v:model.values)out<<v<<'\n';
    }
    if(Model::load(task,file).values!=model.values)return 6;
    bool rejected=false;
    try{Model::load(task==Task::Combat?Task::Npc:Task::Combat,file);}
    catch(const std::runtime_error&){rejected=true;}
    std::filesystem::remove(file);
    if(!rejected)return 7;
    return 0;
}
