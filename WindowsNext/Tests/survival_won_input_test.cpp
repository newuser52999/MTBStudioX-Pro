// Survival Horror after the escape (SurvivalPlay): once the player is out, E or
// the A button must not open the cellar door, spend a medkit or replace
// "You escaped." with another message. Before the fix, pressing use after
// winning healed a hurt player with a medkit (or opened the door when standing
// next to it) and showed "Nothing to use here." over the win.
#include "../Source/Core/survival_play.hpp"
#include <cstdio>
#include <string>
using namespace mtb::survival;
static const double dt=1.0/60.0;
#define CHECK(n,cond) do{if(!(cond)){std::printf("survival won input check %d failed at x=%.2f y=%.2f hp=%.0f msg=\"%s\"\n",n,game.player().x,game.player().y,game.health(),game.message());return n;}}while(0)
static bool hold(SurvivalPlay& game,int frames,SurvivalInput input){
 for(int i=0;i<frames;++i)if(!game.update(dt,input))return false;
 return true;
}
static bool press_use(SurvivalPlay& game){
 return game.update(dt,{0,0,false,true})&&game.update(dt,SurvivalInput{});
}
static bool said(const SurvivalPlay& game,const char* text){
 return std::string(game.message()).find(text)!=std::string::npos;
}
// Picks up the medkit and the key by standing on them.
static bool collect(SurvivalPlay& game){
 game.teleport(3,9);
 if(!hold(game,2,{}))return false;
 game.teleport(10,10);
 return hold(game,2,{});
}
// Lets the stalker catch the player once, then moves them back to the hall.
static bool get_hurt(SurvivalPlay& game){
 const double before=game.health();
 for(int i=0;i<120&&game.health()>=before;++i){
  game.teleport(game.stalker().x,game.stalker().y-0.3);
  if(!game.update(dt,{}))return false;
 }
 game.teleport(3,3);
 return game.health()<before&&game.deaths()==0&&hold(game,2,{});
}
int main(){
 SurvivalPlay game;

 // Before winning, use still works: at the door with the key it opens it.
 CHECK(1,collect(game)&&game.inventory().has_key(SurvivalPlay::key_id)&&
         game.inventory().count(SurvivalPlay::medkit_id)==1);
 game.teleport(12,4.7);
 CHECK(2,press_use(game)&&game.door_open()&&said(game,"opens"));

 // Hurt, then out through the exit.
 CHECK(3,get_hurt(game));
 const double hurt=game.health();
 CHECK(4,hurt<100);
 game.teleport(18.6,1.5);
 CHECK(5,hold(game,2,{})&&game.won()&&said(game,"escaped"));

 // Pressing use after the escape spends nothing and keeps the win message.
 CHECK(6,press_use(game)&&game.won());
 CHECK(7,game.health()==hurt&&game.inventory().count(SurvivalPlay::medkit_id)==1);
 CHECK(8,said(game,"escaped"));
 // Held use, repeated presses: still nothing.
 CHECK(9,hold(game,30,{0,0,false,true})&&press_use(game)&&press_use(game));
 CHECK(10,game.health()==hurt&&game.inventory().count(SurvivalPlay::medkit_id)==1&&said(game,"escaped"));

 // A fresh level: the key is in hand, the door is shut, and the player wins
 // without passing it (moved straight to the exit). Standing by the door
 // afterwards and pressing use must leave it shut and the key unspent.
 CHECK(11,game.reset()&&!game.won()&&collect(game));
 game.teleport(18.6,1.5);
 CHECK(12,hold(game,2,{})&&game.won()&&!game.door_open());
 game.teleport(12,4.7);
 CHECK(13,press_use(game)&&!game.door_open()&&game.inventory().has_key(SurvivalPlay::key_id));
 CHECK(14,said(game,"escaped"));

 // Reset clears the win, so use works again.
 CHECK(15,game.reset()&&!game.won()&&collect(game));
 CHECK(16,get_hurt(game));
 const double before=game.health();
 CHECK(17,press_use(game)&&game.health()>before&&game.inventory().count(SurvivalPlay::medkit_id)==0&&said(game,"patch"));

 std::printf("survival won input checks passed\n");
 return 0;
}
