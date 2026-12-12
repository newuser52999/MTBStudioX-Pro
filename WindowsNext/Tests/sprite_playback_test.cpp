#include "../Source/Core/sprite_playback.hpp"
#include <limits>
int main(){
 mtb::sprites::Playback p;
 p.play();if(!p.tick(50,100)||p.time_ms()!=50)return 1;
 p.pause();if(!p.tick(20,100)||p.time_ms()!=50)return 2;
 if(!p.set_speed(2)||!p.step(30,100)||p.time_ms()!=10)return 3;
 p.set_loop(false);p.play();if(!p.tick(100,100)||p.playing()||p.time_ms()!=100)return 4;
 if(p.looping()||p.speed()!=2||!p.seek(25,100)||p.time_ms()!=25)return 5;
 if(!p.seek(150,100)||p.time_ms()!=100||p.playing())return 6;
 p.set_loop(true);if(!p.seek(250,100)||p.time_ms()!=50)return 7;
 p.stop();if(p.time_ms()!=0||p.playing())return 8;
 p.set_speed(1.5);p.set_loop(false);p.seek(42.5,100);p.play();
 const auto saved=p.state();mtb::sprites::Playback restored;
 if(!restored.restore(saved)||restored.time_ms()!=42.5||restored.speed()!=1.5||!restored.playing()||restored.looping())return 10;
 auto invalid=saved;invalid.time_ms=-1;if(restored.restore(invalid)||restored.time_ms()!=42.5)return 11;
 invalid=saved;invalid.speed=17;if(restored.restore(invalid)||restored.speed()!=1.5)return 12;
 invalid=saved;invalid.time_ms=std::numeric_limits<double>::infinity();if(restored.restore(invalid)||restored.time_ms()!=42.5)return 13;
 if(p.set_speed(-1)||p.step(-1,100)||p.step(1,0)||p.set_speed(std::numeric_limits<double>::infinity()))return 9;
 return 0;
}
