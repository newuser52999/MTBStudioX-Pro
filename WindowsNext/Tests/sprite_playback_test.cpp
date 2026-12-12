#include "../Source/Core/sprite_playback.hpp"
#include <limits>
int main(){
 mtb::sprites::Playback p;
 p.play();if(!p.tick(50,100)||p.time_ms()!=50)return 1;
 p.pause();if(!p.tick(20,100)||p.time_ms()!=50)return 2;
 if(!p.set_speed(2)||!p.step(30,100)||p.time_ms()!=10)return 3;
 p.set_loop(false);p.play();if(!p.tick(100,100)||p.playing()||p.time_ms()!=100)return 4;
 if(!p.looping()||p.speed()!=2||!p.seek(25,100)||p.time_ms()!=25)return 5;
 if(!p.seek(150,100)||p.time_ms()!=100||p.playing())return 6;
 p.set_loop(true);if(!p.seek(250,100)||p.time_ms()!=50)return 7;
 p.stop();if(p.time_ms()!=0||p.playing())return 8;
 if(p.set_speed(-1)||p.step(-1,100)||p.step(1,0)||p.set_speed(std::numeric_limits<double>::infinity()))return 6;
 return 0;
}
