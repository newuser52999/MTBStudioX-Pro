// Survival Horror test level (SurvivalPlay): the stalker has to see the player
// before it hunts. Walls, furniture and the closed cellar door block its view;
// once it has seen the player it follows to where it last saw them.
#include "../Source/Core/survival_play.hpp"
#include <cmath>
#include <cstdio>
using mtb::survival::SurvivalInput;
using mtb::survival::SurvivalPlay;
using mtb::scene2d::Bounds;
static const double dt=1.0/60.0;
#define CHECK(n,cond) do{if(!(cond)){std::printf("stalker sight check %d failed: player %.2f,%.2f stalker %.2f,%.2f hp %.0f\n",n,game.player().x,game.player().y,game.stalker().x,game.stalker().y,game.health());return n;}}while(0)
static bool hold(SurvivalPlay& game,int frames,SurvivalInput input={}){
 for(int i=0;i<frames;++i)if(!game.update(dt,input))return false;
 return true;
}
static bool press(SurvivalPlay& game,SurvivalInput input){
 return game.update(dt,input)&&game.update(dt,SurvivalInput{});
}
static double gap(const SurvivalPlay& game){
 return std::hypot(game.player().x-game.stalker().x,game.player().y-game.stalker().y);
}
static bool at_home(const SurvivalPlay& game){return game.stalker().x==15.5&&game.stalker().y==8.5;}
int main(){
 SurvivalPlay game;
 const double sight=SurvivalPlay::Stalker{}.sight;

 // Through the solid wall between the study and the east wing: in range, but
 // out of sight, so it does not stir.
 game.teleport(12.2,8.8);
 CHECK(1,gap(game)<sight&&hold(game,300)&&at_home(game));

 // Beside the closed cellar door: still in range, still hidden.
 game.reset();game.teleport(12.4,4.6);
 CHECK(2,gap(game)<sight&&hold(game,300)&&at_home(game));

 // The same spot with the door open: now it sees the player and comes.
 game.reset();
 game.teleport(9.9,9.9);CHECK(3,hold(game,5)&&game.inventory().has_key(SurvivalPlay::key_id));
 game.teleport(12.4,4.6);
 CHECK(4,press(game,{0,0,false,true})&&game.door_open());
 const double before=gap(game);
 CHECK(5,hold(game,60)&&gap(game)<before-0.5);
 CHECK(6,hold(game,400)&&(game.health()<100||game.deaths()>0));   // it gets through the doorway

 // In the open it still hunts, but only within its range.
 game.reset();game.teleport(17.5,5.0);
 const double open=gap(game);
 CHECK(7,open<sight&&hold(game,60)&&gap(game)<open-0.5);
 game.reset();game.teleport(17.5,2.5);
 CHECK(8,gap(game)>sight&&hold(game,120)&&at_home(game));

 // Slipping out of sight: it walks to where it last saw the player, then
 // waits there. It neither freezes at once nor tracks them through the wall,
 // and the closed door keeps it in the east wing.
 game.reset();game.teleport(14.2,5.2);
 CHECK(9,hold(game,10)&&!at_home(game));
 const double noticed_y=game.stalker().y;
 game.teleport(12.2,8.8);
 CHECK(10,hold(game,60)&&game.stalker().y<noticed_y-0.5);
 CHECK(11,hold(game,600)&&std::hypot(game.stalker().x-14.2,game.stalker().y-5.2)<0.2);
 const double rest_x=game.stalker().x,rest_y=game.stalker().y;
 CHECK(12,hold(game,120)&&game.stalker().x==rest_x&&game.stalker().y==rest_y);
 CHECK(13,game.stalker().x>=13.5-1e-9&&game.health()==100);
 // Seen again, it hunts again.
 game.teleport(16.5,5.2);
 CHECK(14,hold(game,60)&&game.stalker().x>rest_x+0.5);

 // A restart forgets the chase.
 game.teleport(1.5,1.5);
 CHECK(15,game.reset()&&hold(game,120)&&at_home(game));

 // The view test itself.
 const Bounds wall{4,0,1,4},door{4,4,1,2};
 CHECK(16,SurvivalPlay::crosses(0,2,10,2,wall)&&SurvivalPlay::crosses(10,2,0,2,wall));
 CHECK(17,!SurvivalPlay::crosses(0,5,10,5,wall)&&!SurvivalPlay::crosses(0,2,3,2,wall));   // beside it, short of it
 CHECK(18,SurvivalPlay::crosses(4.5,-2,4.5,8,wall)&&!SurvivalPlay::crosses(3,-2,3,8,wall)); // straight up
 CHECK(19,SurvivalPlay::crosses(0,0,8,8,door)&&!SurvivalPlay::crosses(0,8,8,10,door));
 CHECK(20,SurvivalPlay::crosses(0,4,10,4,wall)&&SurvivalPlay::crosses(0,4,10,4,door));    // no gap where they meet
 CHECK(21,SurvivalPlay::crosses(4.5,1,4.5,1,wall)&&!SurvivalPlay::crosses(1,1,1,1,wall)); // a single point
 std::printf("survival stalker sight passed\n");
 return 0;
}
