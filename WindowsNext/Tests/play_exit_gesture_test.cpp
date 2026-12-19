// Closing a play window from the keyboard or pad: Esc on its press, the pad's
// Back button only after a half-second hold.
#include "../Source/Core/play_input_map.hpp"
#include <cassert>
#include <cstdint>

using namespace mtb::play_input;
using mtb::input::GamepadState;

static GamepadState pad_with(std::uint32_t buttons,bool connected=true){
 GamepadState p;p.buttons=buttons;p.connected=connected;return p;
}
int main(){
 bool esc=false;
 auto keys=[&](int code){return code==vk::escape&&esc;};
 const GamepadState idle=pad_with(0);
 {
  ExitGesture exit;
  // Nothing held: never closes.
  for(std::uint64_t t=0;t<2000;t+=15)assert(!exit.update(keys,idle,t));
  // Esc closes on the press, once.
  esc=true;
  assert(exit.update(keys,idle,2000));
  assert(!exit.update(keys,idle,2015)); // still held: not again
  esc=false;assert(!exit.update(keys,idle,2030));
  esc=true;assert(exit.update(keys,idle,2045));
  esc=false;
 }
 {
  ExitGesture exit;
  // A quick tap of Back does nothing.
  assert(!exit.update(keys,pad_with(pad_button::back),0));
  assert(!exit.update(keys,pad_with(pad_button::back),200));
  assert(!exit.update(keys,idle,215));
  // Holding it half a second closes, once per hold.
  bool closed=false;int times=0;
  for(std::uint64_t t=1000;t<=2500;t+=15){
   const bool c=exit.update(keys,pad_with(pad_button::back),t);
   if(c){++times;closed=true;assert(t>=1500&&t<1515);}
  }
  assert(closed&&times==1);
  // Start held (restart) and other buttons never close.
  ExitGesture other;
  for(std::uint64_t t=0;t<=3000;t+=15)
   assert(!other.update(keys,pad_with(pad_button::start|pad_button::a|pad_button::b),t));
  // Back plus other buttons still counts.
  ExitGesture combo;bool any=false;
  for(std::uint64_t t=0;t<=600;t+=15)any=combo.update(keys,pad_with(pad_button::back|pad_button::a),t)||any;
  assert(any);
 }
 {
  // A disconnected pad's stale bits are ignored, and unplugging mid-hold resets it.
  ExitGesture exit;
  for(std::uint64_t t=0;t<=2000;t+=15)assert(!exit.update(keys,pad_with(pad_button::back,false),t));
  ExitGesture half;
  for(std::uint64_t t=0;t<=300;t+=15)assert(!half.update(keys,pad_with(pad_button::back),t));
  assert(!half.update(keys,pad_with(pad_button::back,false),315));
  for(std::uint64_t t=330;t<=700;t+=15)assert(!half.update(keys,pad_with(pad_button::back),t)); // hold restarted at 330
  bool later=false;
  for(std::uint64_t t=715;t<=900;t+=15)later=half.update(keys,pad_with(pad_button::back),t)||later;
  assert(later);
 }
 {
  // Reopened while Esc is still down: it must be released and pressed again.
  ExitGesture exit;
  exit.reset();
  esc=true;
  assert(!exit.update(keys,idle,0));
  assert(!exit.update(keys,idle,15));
  esc=false;assert(!exit.update(keys,idle,30));
  esc=true;assert(exit.update(keys,idle,45));
  esc=false;
  // A window in the background passes nothing held: no close, and a Back hold
  // started in the background does not count.
  ExitGesture bg;
  for(std::uint64_t t=0;t<=2000;t+=15)assert(!bg.update([](int){return false;},GamepadState{},t));
 }
 return 0;
}
