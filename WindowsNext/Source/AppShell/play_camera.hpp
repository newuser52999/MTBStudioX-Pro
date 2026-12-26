#pragma once
// The play window's camera and screen shake: the parts worth testing without a
// window. The camera leads the player in the direction they face, follows them
// up and down tall stages, eases rather than jumps, and cuts straight to them
// after a respawn or anything else that moves them a long way at once.
#include "../Core/frame_countdown.hpp"
#include <algorithm>
#include <cmath>

namespace mtb::app::play_camera {

struct View { double width=640,height=360; };
struct World { double left=0,top=0,right=1280,bottom=360; };

struct Tuning {
 double look_ahead=70;      // pixels shown ahead of the player
 double follow_x=6;         // how quickly the camera catches up, per second
 double follow_y=4;
 double dead_zone_y=50;     // vertical room the player has before the camera moves
 double cut_distance=400;   // a jump this far is a cut, not a pan
};

class FollowCamera {
 double x_=0,y_=0,lead_=0,player_x_=0,player_y_=0;bool placed_=false;
 static double clamp_axis(double value,double low,double high,double span){
  if(high-low<=span)return low-(span-(high-low))*.5; // a small stage sits in the middle
  return std::clamp(value,low,high-span);
 }
 // The camera position nearest `cam` that shows [pos, pos+size] in a view of
 // `span`; a player larger than the view is kept centred.
 static double keep_in_view(double cam,double pos,double size,double span){
  if(!(size>=0)||!(span>0))return cam;
  if(size>span)return pos+size*.5-span*.5;
  return std::clamp(cam,pos+size-span,pos);
 }
public:
 double x()const{return x_;}
 double y()const{return y_;}
 bool placed()const{return placed_;}
 void reset(){placed_=false;lead_=0;player_x_=player_y_=0;}
 // Moves toward the player at (px, py) with the given size, facing +1 or -1.
 void update(double px,double py,double pw,double ph,int facing,double dt,
             const View& view,const World& world,const Tuning& t={}){
  if(!std::isfinite(px)||!std::isfinite(py)||!std::isfinite(pw)||!std::isfinite(ph)||!std::isfinite(dt))return;
  dt=std::clamp(dt,0.0,.25);
  const double cx=px+pw*.5,cy=py+ph*.5;
  // The lead eases across when the player turns, rather than swinging.
  const double lead_target=(facing<0?-1:1)*t.look_ahead;
  const double lead=!placed_?lead_target:lead_+(lead_target-lead_)*(1-std::exp(-3*dt));
  double want_x=cx+lead-view.width*.5;
  double want_y=y_;
  const double screen_y=cy-y_;
  const double middle=view.height*.55; // a little low: more sky than floor
  if(!placed_)want_y=cy-middle;
  else if(screen_y<middle-t.dead_zone_y)want_y=cy-(middle-t.dead_zone_y);
  else if(screen_y>middle+t.dead_zone_y)want_y=cy-(middle+t.dead_zone_y);
  want_x=clamp_axis(want_x,world.left,world.right,view.width);
  want_y=clamp_axis(want_y,world.top,world.bottom,view.height);
  // A bad view, stage size or tuning value leaves the camera where it was
  // rather than turning it into NaN for the rest of the level.
  if(!std::isfinite(want_x)||!std::isfinite(want_y)||!std::isfinite(lead))return;
  // A cut is judged on how far the player moved, not only the camera: on a
  // stage barely wider than the view, clamping can shrink an 880-pixel
  // teleport to a 320-pixel pan that leaves the player off screen meanwhile.
  const bool player_jumped=placed_&&(std::abs(cx-player_x_)>t.cut_distance||std::abs(cy-player_y_)>t.cut_distance);
  player_x_=cx;player_y_=cy;
  if(!placed_||player_jumped||std::abs(want_x-x_)>t.cut_distance||std::abs(want_y-y_)>t.cut_distance){
   lead_=player_jumped?lead_target:lead;
   x_=want_x;y_=want_y;placed_=true;return;
  }
  lead_=lead;
  double next_x=x_+(want_x-x_)*(1-std::exp(-t.follow_x*dt));
  double next_y=y_+(want_y-y_)*(1-std::exp(-t.follow_y*dt));
  // Easing lags behind a fast move, and near a stage edge the clamped target
  // is approached ever more slowly, so a player falling onto the bottom floor
  // or respawning just under the cut distance away could leave the screen
  // for a moment. The eased camera is pushed just far enough to keep the
  // whole player in view; this only acts at the screen's edges.
  next_x=keep_in_view(next_x,px,pw,view.width);
  next_y=keep_in_view(next_y,py,ph,view.height);
  // Easing toward a target inside the stage can still pass outside it when the
  // stage itself shrinks (a lift raising the top edge), so the eased position
  // is held inside the current bounds as well.
  next_x=clamp_axis(next_x,world.left,world.right,view.width);
  next_y=clamp_axis(next_y,world.top,world.bottom,view.height);
  if(std::isfinite(next_x))x_=next_x;
  if(std::isfinite(next_y))y_=next_y;
 }
};

// A short shake when the player is hurt. The offset is deterministic so it can
// be tested, and it dies away to nothing. It counts down with
// mtb::gameplay::count_down: a plain subtraction left about 1e-17 s after 15
// steps of 1/60, so a 0.25 s shake ran a 16th frame.
class Shake {
 double left_=0,length_=0,strength_=0,time_=0;
public:
 void start(double strength,double seconds){
  if(!(strength>0)||!(seconds>0)||!std::isfinite(strength)||!std::isfinite(seconds))return;
  if(strength>=strength_*(left_/(length_>0?length_:1))){strength_=strength;length_=seconds;left_=seconds;}
 }
 void advance(double dt){
  if(!std::isfinite(dt)||dt<0)return;
  time_+=dt;
  left_=mtb::gameplay::count_down(left_,dt);
  if(left_<=0)strength_=0;
 }
 void stop(){left_=0;length_=0;strength_=0;}
 bool active()const{return left_>0;}
 double amount()const{return length_>0?strength_*(left_/length_):0;}
 double offset_x()const{return amount()*std::sin(time_*71.0);}
 double offset_y()const{return amount()*std::cos(time_*53.0)*.6;}
};

// What the play window shows when the player is hurt: a shake and a red edge
// that fade over a quarter second. A drop in health of more than half a point
// since the last frame counts as a hurt. Restarting, recovering the stage or
// reopening the window calls reset(), so neither carries over to a fresh start
// and a respawn's full health is not compared with the health before it.
class HurtFeedback {
 Shake shake_;
 double flash_=0,last_health_=-1;
public:
 static constexpr double length=.25,strength=6;
 // dt is the frame's time (already clamped by the window), health the
 // player's health after the frame's update.
 void advance(double dt,double health){
  if(!std::isfinite(dt)||dt<0)return;
  shake_.advance(dt);
  flash_=mtb::gameplay::count_down(flash_,dt);
  if(!std::isfinite(health)){last_health_=-1;return;}
  if(last_health_>=0&&health<last_health_-.5){shake_.start(strength,length);flash_=length;}
  last_health_=(std::max)(0.0,health);
 }
 void reset(){shake_.stop();flash_=0;last_health_=-1;}
 const Shake& shake()const{return shake_;}
 double flash()const{return flash_;}            // seconds of red edge left
 double flash_amount()const{return flash_/length;} // 1 just hurt, 0 gone
};

// Pickups bob gently, each a little out of step with the next.
inline double bob(double seconds,unsigned long long id){
 return std::sin(seconds*3.2+double(id%7)*0.9)*3.0;
}
}
