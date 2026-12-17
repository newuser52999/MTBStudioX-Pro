// Platformer play mode (StagePlay): where the player starts and comes back.
// A start point a little inside the ground or a platform stands on top of it,
// lifts are back in place after a respawn, and a stage with no start point
// starts on a floor with room for the player.
#include "../Source/AppShell/stage_object_editor.hpp"
#include "../Source/Core/stage_generation.hpp"
#include "../Source/Core/stage_play.hpp"
#include <cmath>
#include <cstdio>
using mtb::stage::InteractiveObject;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::PlayInput;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

static const double dt=1.0/60.0;
static const double tall=StagePlay::player_height;
static bool piece(InteractiveStage& stage,std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
    InteractiveObject object;
    object.visual.id=id;object.visual.bounds={x,y,w,h};object.kind=kind;
    return stage.add(object);
}
static bool frames(StagePlay& game,int count,PlayInput input={}){
    for(int i=0;i<count;++i)if(!game.update(dt,input))return false;
    return true;
}
static double feet(const StagePlay& game){return game.player().y+tall;}
// Loads the stage with one start point, or none, and waits ten seconds.
static bool settled(StagePlay& game,const InteractiveStage& stage,double x,double y,double stands_on){
    StageCheckpointSystem points;
    return points.add(1,x,y)&&points.activate(1)&&game.load(stage,points)&&frames(game,600)&&
           game.deaths()==0&&game.player().grounded&&std::abs(feet(game)-stands_on)<1e-6;
}
static bool starts(StagePlay& game,const InteractiveStage& stage,double x,double stands_on){
    return game.load(stage,{})&&std::abs(game.player().x-x)<1e-6&&std::abs(feet(game)-stands_on)<1e-6&&
           frames(game,600)&&game.deaths()==0&&game.player().grounded&&std::abs(feet(game)-stands_on)<1e-6;
}
#define CHECK(n,cond) do{ if(!(cond)){std::printf("stage play start check %d failed: x=%g feet=%g grounded=%d deaths=%u\n",n,game.player().x,feet(game),int(game.player().grounded),game.deaths());return n;} }while(0)

int main(){
    StagePlay game;
    // Sunk into the ground by any amount up to the player's whole height.
    for(const double sunk:{0.0,0.001,0.5,1.0,8.0,30.0,39.0,45.0,47.9}){
        InteractiveStage stage;
        CHECK(1,piece(stage,1,ObjectKind::Static,0,320,800,40));
        CHECK(2,settled(game,stage,100,320-tall+sunk,320));
    }
    // Feet inside a one-way platform over a pit. The editor calls this playable.
    for(const double sunk:{0.5,6.0,12.0}){
        InteractiveStage stage;StageCheckpointSystem points;
        CHECK(3,piece(stage,1,ObjectKind::Platform,0,320,800,12)&&points.add(1,100,320-tall+sunk)&&points.activate(1));
        // With the feet right at its underside the editor refuses the point; play copes.
        CHECK(4,mtb::app::stage_edit::check_stage(stage,points,StagePlay::player_width,tall).playable()==(sunk<12));
        CHECK(5,settled(game,stage,100,320-tall+sunk,320));
    }
    {
        // A platform at chest height is no floor: the player stays on the ground.
        InteractiveStage stage;
        CHECK(6,piece(stage,1,ObjectKind::Static,0,320,800,40)&&piece(stage,2,ObjectKind::Platform,80,290,80,12));
        CHECK(7,settled(game,stage,100,320-tall,320));
    }
    {
        // Beside and partly inside a tall wall: not put on top of the wall.
        InteractiveStage stage;
        CHECK(8,piece(stage,1,ObjectKind::Static,0,320,800,40)&&piece(stage,2,ObjectKind::Static,110,200,40,120));
        CHECK(9,settled(game,stage,100,320-tall,320));
        CHECK(10,settled(game,stage,100,320-tall+4,320)); // sunk as well
    }
    {
        // Never pushed up into a ceiling: no room, so the point is left alone.
        InteractiveStage stage;StageCheckpointSystem points;
        CHECK(11,piece(stage,1,ObjectKind::Static,0,320,800,40)&&piece(stage,2,ObjectKind::Static,0,260,800,20)&&
                 points.add(1,100,290)&&points.activate(1)&&game.load(stage,points)&&game.player().y==290);
    }
    {
        // The same after a death: a checkpoint reached later is sunk too.
        InteractiveStage stage;StageCheckpointSystem points;
        CHECK(12,piece(stage,1,ObjectKind::Static,0,320,400,40)&&points.add(1,20,320-tall)&&
                 points.add(2,200,320-tall+10)&&points.activate(1)&&game.load(stage,points));
        for(int i=0;i<600&&game.deaths()==0;++i)CHECK(13,game.update(dt,{1}));
        CHECK(14,game.deaths()==1&&game.checkpoint()==2);
        CHECK(15,frames(game,600)&&game.deaths()==1&&game.player().grounded&&feet(game)==320&&game.player().x==200);
    }
    for(const bool returning:{true,false}){
        // A start point on a lift over a pit: the lift is there again after a
        // death, and a lift that only goes one way has not left for good.
        InteractiveStage stage;StageCheckpointSystem points;
        CHECK(16,piece(stage,1,ObjectKind::Platform,40,300,100,12)&&
                 stage.configure_platform(1,40,300,2000,300,100,returning)&&
                 points.add(1,60,300-tall)&&points.activate(1)&&game.load(stage,points));
        CHECK(17,frames(game,300)&&game.carrier()==1&&game.deaths()==0);
        for(int i=0;i<600&&game.deaths()==0;++i)CHECK(18,game.update(dt,{-1})); // step off the back
        CHECK(19,game.deaths()==1&&frames(game,300));
        CHECK(20,game.deaths()==1&&game.carrier()==1&&game.player().grounded);
    }
    {
        // Put back exactly where the stage had it, part way along its path.
        InteractiveStage stage;StageCheckpointSystem points;
        CHECK(21,piece(stage,1,ObjectKind::Static,0,320,200,40)&&piece(stage,2,ObjectKind::Platform,300,320,100,12)&&
                 stage.configure_platform(2,300,320,900,320,120,true)&&stage.advance_platforms(.25)&&
                 points.add(1,150,320-tall)&&points.activate(1)&&game.load(stage,points));
        const double before=stage.find(2)->visual.bounds.x,progress=stage.find(2)->progress;
        CHECK(22,before>300&&progress>0);
        bool back=false;
        for(int i=0;i<600&&!back;++i){
            CHECK(23,game.update(dt,{game.deaths()?0.0:1.0}));
            back=game.deaths()==1;
        }
        const auto* lift=game.stage().find(2);
        CHECK(24,back&&lift->visual.bounds.x==before&&lift->progress==progress);
    }
    // No start point.
    {
        InteractiveStage stage; // floor under a ceiling, between two walls
        CHECK(25,piece(stage,1,ObjectKind::Static,0,320,800,40)&&piece(stage,2,ObjectKind::Static,0,10,800,20)&&
                 piece(stage,3,ObjectKind::Static,-20,-200,20,600)&&piece(stage,4,ObjectKind::Static,800,-200,20,600));
        CHECK(26,starts(game,stage,4,320));
    }
    {
        InteractiveStage stage; // all the ground is on the right
        CHECK(27,piece(stage,1,ObjectKind::Static,700,320,400,40)&&starts(game,stage,704,320));
    }
    for(const double level:{0.0,-40.0,-300.0}){
        InteractiveStage stage; // ground at or above the top of the first screen
        CHECK(28,piece(stage,1,ObjectKind::Static,0,level,800,40)&&starts(game,stage,4,level));
        StageCheckpointSystem points;
        CHECK(29,settled(game,stage,100,level-tall,level));
    }
    {
        InteractiveStage stage; // everything left of x 0
        CHECK(30,piece(stage,1,ObjectKind::Static,-900,320,400,40)&&starts(game,stage,-896,320));
    }
    {
        InteractiveStage stage; // a lift is the last choice, but it will do
        CHECK(31,piece(stage,1,ObjectKind::Platform,20,330,100,12)&&stage.configure_platform(1,20,330,1000,330,100,true)&&
                 game.load(stage,{})&&frames(game,60)&&game.carrier()==1);
        CHECK(32,piece(stage,2,ObjectKind::Static,300,200,300,40)&&starts(game,stage,304,200));
    }
    {
        InteractiveStage stage; // a crate, a shut door and spikes stand on the left end
        CHECK(33,piece(stage,1,ObjectKind::Static,0,320,800,40)&&piece(stage,2,ObjectKind::Destructible,0,272,40,48)&&
                 piece(stage,3,ObjectKind::Door,40,200,30,120)&&piece(stage,4,ObjectKind::Hazard,70,304,60,16)&&
                 stage.configure_hazard(4,100,0,0)&&game.load(stage,{})&&game.player().x>=130&&game.player().x<160);
        CHECK(34,frames(game,600)&&game.deaths()==0&&feet(game)==320&&game.health().current()==100);
    }
    {
        InteractiveStage stage; // a deep pit later on is not where a stage begins
        CHECK(37,piece(stage,1,ObjectKind::Static,0,320,400,40)&&piece(stage,2,ObjectKind::Static,450,900,600,40)&&
                 starts(game,stage,4,320));
    }
    // Generated stages, as the Qt editor plays them: from the left end, with a
    // clear way to the right.
    for(int preset=0;preset<3;++preset)for(unsigned seed=1;seed<=60;++seed){
        mtb::stage::StageGenerationRequest request;
        request.preset=static_cast<mtb::stage::GenerationPreset>(preset);request.seed=seed;request.segments=32;
        InteractiveStage stage;
        CHECK(38,mtb::stage::generate_stage(request,stage)&&game.load(stage,{})&&game.player().x==4);
        CHECK(39,frames(game,60)&&game.player().grounded&&game.deaths()==0);
        double last=3;
        for(int i=0;i<90;++i){
            PlayInput run;run.move=1;run.jump=game.player().grounded&&game.player().x<=last;
            last=game.player().x;
            CHECK(40,game.update(dt,run));
        }
        CHECK(41,game.player().x>104&&game.deaths()==0);
    }
    {
        InteractiveStage stage; // nowhere to stand
        CHECK(35,piece(stage,1,ObjectKind::Hazard,0,320,800,40)&&!game.load(stage,{})&&!game.load({},{}));
        CHECK(36,game.recover()&&frames(game,30)&&game.player().grounded);
    }
    std::puts("stage play start: ok");
    return 0;
}
