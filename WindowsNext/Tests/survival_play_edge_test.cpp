// Edge cases for the Survival Horror test level (SurvivalPlay): bad pad
// readings, frame-time limits, healing at a locked door, the door holding the
// stalker back, progress kept after being caught, and a finished level.
#include "../Source/Core/survival_play.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
using namespace mtb::survival;
static const double dt=1.0/60.0;
#define CHECK(n,cond) do{if(!(cond)){std::printf("survival edge check %d failed at x=%.2f y=%.2f hp=%.0f\n",n,game.player().x,game.player().y,game.health());return n;}}while(0)
static bool hold(SurvivalPlay& game,int frames,SurvivalInput input){
 for(int i=0;i<frames;++i)if(!game.update(dt,input))return false;
 return true;
}
static bool press(SurvivalPlay& game,SurvivalInput input){
 return game.update(dt,input)&&game.update(dt,SurvivalInput{});
}
static bool said(const SurvivalPlay& game,const char* text){
 return std::string(game.message()).find(text)!=std::string::npos;
}
// Lets the stalker catch the player once, then moves them back to the hall.
static bool get_hurt(SurvivalPlay& game){
 const double before=game.health();
 game.teleport(game.stalker().x,game.stalker().y-0.3);
 for(int i=0;i<120&&game.health()>=before;++i)if(!game.update(dt,{}))return false;
 game.teleport(3,3);
 return game.health()<before&&hold(game,2,{});
}
int main(){
 const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
 SurvivalPlay game;

 // A glitching pad reading counts as a centred stick instead of failing the
 // update (the window restarts the level when update fails).
 CHECK(1,press(game,{0,0,false,false,true})&&game.style()==ControlStyle::Modern);
 const double x0=game.player().x,y0=game.player().y;
 CHECK(2,hold(game,30,{nan,0})&&hold(game,30,{0,inf})&&hold(game,30,{-inf,nan}));
 CHECK(3,game.player().x==x0&&game.player().y==y0&&std::isfinite(game.player().heading));
 // The good axis still works when only the other one is bad.
 CHECK(4,hold(game,30,{1,nan})&&game.player().x>x0+0.5&&game.player().y==y0);
 // Bad frame times are refused without moving anything.
 const double x1=game.player().x;
 CHECK(5,!game.update(nan,{1,0})&&!game.update(-dt,{1,0})&&!game.update(inf,{1,0}));
 CHECK(6,game.player().x==x1);
 // A long stall is capped at 0.1 s of play, not a jump across the house.
 CHECK(7,game.update(5.0,{1,0})&&game.player().x-x1<0.5);

 // Holding use acts once; it has to be let go and pressed again.
 game.reset();
 game.teleport(12,4.7);
 CHECK(8,game.update(dt,{0,0,false,true})&&said(game,"Locked"));
 for(int i=0;i<300;++i)CHECK(9,game.update(dt,{0,0,false,true}));
 CHECK(10,std::string(game.message()).empty());                    // no repeat while held

 // The closed door keeps the stalker in the east wing however long the
 // player stands beside it.
 for(int i=0;i<600;++i)CHECK(11,game.update(dt,{}));
 CHECK(12,game.stalker().x>=13.5-1e-9&&game.health()==100);

 // Without the key, a hurt player at the locked door can still heal.
 game.reset();
 game.teleport(3,8.9);
 CHECK(13,hold(game,5,{})&&game.inventory().count(SurvivalPlay::medkit_id)==1);
 CHECK(14,get_hurt(game)&&game.health()<100);
 const double hurt=game.health();
 game.teleport(12,4.7);
 CHECK(15,press(game,{0,0,false,true})&&said(game,"patch"));
 CHECK(16,game.health()==(std::min)(100.0,hurt+50)&&game.inventory().count(SurvivalPlay::medkit_id)==0);
 CHECK(17,press(game,{0,0,false,true})&&said(game,"Locked")&&!game.door_open());
 // With the key the door opens first and the medkit is not spent.
 game.reset();
 game.teleport(3,8.9);CHECK(18,hold(game,5,{}));
 game.teleport(9.9,9.9);CHECK(19,hold(game,5,{})&&game.inventory().has_key(SurvivalPlay::key_id));
 CHECK(20,get_hurt(game));
 game.teleport(12,4.7);
 CHECK(21,press(game,{0,0,false,true})&&game.door_open()&&game.inventory().count(SurvivalPlay::medkit_id)==1);

 // Being caught sends the player back but keeps the open door and the kit,
 // and the stalker starts over in its corner.
 for(int i=0;i<1200&&game.deaths()==0;++i){
  game.teleport(game.stalker().x,game.stalker().y-0.3);
  CHECK(22,game.update(dt,{}));
 }
 CHECK(23,game.deaths()==1&&game.health()==100&&game.player().x<2);
 CHECK(24,game.door_open()&&game.inventory().count(SurvivalPlay::medkit_id)==1);
 CHECK(25,game.stalker().x==15.5&&game.stalker().y==8.5);
 CHECK(26,said(game,"caught"));

 // Once out, movement and the stalker stop; reset starts a fresh level.
 game.teleport(18,1.5);
 CHECK(27,press(game,{0,0,false,false,true})&&hold(game,40,{1,0})&&game.won());
 const double wx=game.player().x;
 CHECK(28,hold(game,60,{-1,0})&&game.player().x==wx&&game.won());
 CHECK(29,game.reset()&&!game.won()&&!game.door_open()&&game.deaths()==0);
 CHECK(30,game.inventory().count(SurvivalPlay::medkit_id)==0&&!game.inventory().has_key(SurvivalPlay::key_id));
 CHECK(31,!game.items()[0].taken&&!game.items()[1].taken&&game.style()==ControlStyle::ClassicTank);
 std::printf("survival play edge cases passed\n");
 return 0;
}
