#include "../Source/Core/survival_play.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace mtb::survival;
static const double dt=1.0/60.0;
#define CHECK(n,cond) do{if(!(cond)){std::printf("survival play check %d failed at x=%.2f y=%.2f\n",n,game.player().x,game.player().y);return n;}}while(0)
static bool hold(SurvivalPlay& game,int frames,SurvivalInput input){
 for(int i=0;i<frames;++i)if(!game.update(dt,input))return false;
 return true;
}
static bool press(SurvivalPlay& game,SurvivalInput input){
 return game.update(dt,input)&&game.update(dt,SurvivalInput{});
}
int main(){
 SurvivalPlay game;
 CHECK(1,game.style()==ControlStyle::ClassicTank&&game.health()==100);

 // Tank controls: up walks the way the character faces, sideways turns in place.
 const double start_y=game.player().y;
 CHECK(2,hold(game,30,{0,1})&&game.player().y>start_y+1);
 const double facing=game.player().heading;
 CHECK(3,hold(game,15,{1,0})&&game.player().heading!=facing);

 // Walls stop the player.
 game.reset();
 CHECK(4,hold(game,300,{0,-1})&&game.player().y>=0.5-1e-9);   // walking back into the south wall
 // Swapping to modern controls moves along the stick directly.
 CHECK(5,press(game,{0,0,false,false,true})&&game.style()==ControlStyle::Modern);
 const double before_x=game.player().x;
 CHECK(6,hold(game,30,{1,0})&&game.player().x>before_x+1);

 // The cellar door is locked until the key is found.
 game.reset();
 CHECK(7,press(game,{0,0,false,false,true}));                    // modern controls for the route
 game.teleport(12,4.7);
 CHECK(8,press(game,{0,0,false,true})&&!game.door_open());
 CHECK(9,std::string(game.message()).find("Locked")!=std::string::npos);
 CHECK(10,hold(game,120,{1,0})&&game.player().x<13);              // the door blocks the way east
 // Fetch the key from beside the bookcase.
 game.teleport(9.9,9.9);
 CHECK(11,hold(game,10,{0,0})&&game.inventory().has_key(SurvivalPlay::key_id));
 game.teleport(12,4.7);
 CHECK(12,press(game,{0,0,false,true})&&game.door_open()&&!game.inventory().has_key(SurvivalPlay::key_id));
 CHECK(13,hold(game,120,{1,0})&&game.player().x>13.5);

 // The stalker hunts the player once it sees them, and catching them hurts.
 const double first=std::hypot(game.stalker().x-game.player().x,game.stalker().y-game.player().y);
 CHECK(14,first<SurvivalPlay::Stalker{}.sight+0.5);
 CHECK(15,hold(game,60,{0,0})&&std::hypot(game.stalker().x-game.player().x,game.stalker().y-game.player().y)<first);
 CHECK(16,hold(game,300,{0,0})&&(game.health()<100||game.deaths()>0));

 // A medkit heals; three catches send the player back to the hall.
 game.reset();
 game.teleport(3,8.9);
 CHECK(17,hold(game,5,{0,0})&&game.inventory().count(SurvivalPlay::medkit_id)==1);
 CHECK(18,press(game,{0,0,false,true})&&game.inventory().count(SurvivalPlay::medkit_id)==1); // full health: kept
 game.teleport(15.5,8.0);                                           // straight into its arms
 for(int i=0;i<600&&game.deaths()==0;++i)CHECK(19,game.update(dt,{}));
 CHECK(20,game.deaths()==1&&game.player().x<2&&game.health()==100);

 // Reaching the far door ends the level.
 game.reset();
 game.teleport(18,1.5);
 CHECK(21,press(game,{0,0,false,false,true})&&hold(game,40,{1,0})&&game.won());
 CHECK(22,std::string(game.message()).find("escaped")!=std::string::npos);
 return 0;
}
