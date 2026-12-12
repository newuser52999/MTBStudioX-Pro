#pragma once
#include "gamepad_mapping.hpp"
#include "sdl_mapping_loader.hpp"
#include <array>
#include <algorithm>
#ifdef MTB_ENABLE_SDL3
#include <SDL3/SDL.h>
namespace mtb::input {
class SdlGamepads {
 bool ready_=false;
 std::array<SDL_Gamepad*,4> pads_{};
public:
 SdlGamepads()=default;
 SdlGamepads(const SdlGamepads&)=delete;
 SdlGamepads& operator=(const SdlGamepads&)=delete;
 ~SdlGamepads(){stop();}
 bool start(){if(!ready_){
  // XInput is owned by the native Windows provider. Avoid SDL's XInput driver.
  SDL_SetHint(SDL_HINT_XINPUT_ENABLED,"0");
  ready_=SDL_InitSubSystem(SDL_INIT_GAMEPAD);
 }return ready_;}
 void stop(){for(auto& p:pads_){if(p)SDL_CloseGamepad(p);p=nullptr;}if(ready_)SDL_QuitSubSystem(SDL_INIT_GAMEPAD);ready_=false;}
 bool available()const{return ready_;}
 MappingLoadResult load_mappings(std::istream& input){if(!ready_)return {};return load_sdl_mappings(input,[](const char* mapping){return SDL_AddGamepadMapping(mapping);});}
 std::array<GamepadState,4> read_all(){
  std::array<GamepadState,4> result{};if(!ready_)return result;
  SDL_UpdateGamepads();
  for(auto& p:pads_)if(p&&!SDL_GamepadConnected(p)){SDL_CloseGamepad(p);p=nullptr;}
  int count=0;auto ids=SDL_GetGamepads(&count);
  if(ids){for(int i=0;i<count;++i){
   bool found=false;for(auto p:pads_)if(p&&SDL_GetGamepadID(p)==ids[i])found=true;
   if(found)continue;
   for(auto& p:pads_)if(!p){p=SDL_OpenGamepad(ids[i]);break;}
  }SDL_free(ids);}
  for(unsigned i=0;i<4;++i)if(auto p=pads_[i]){
   auto axis=[&](SDL_GamepadAxis a){auto v=SDL_GetGamepadAxis(p,a);return v<0?double(v)/32768:double(v)/32767;};
   std::uint32_t buttons=0;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_SOUTH))buttons|=0x1000;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_EAST))buttons|=0x2000;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_WEST))buttons|=0x4000;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_NORTH))buttons|=0x8000;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_DPAD_UP))buttons|=0x0001;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_DPAD_DOWN))buttons|=0x0002;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_DPAD_LEFT))buttons|=0x0004;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_DPAD_RIGHT))buttons|=0x0008;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_START))buttons|=0x0010;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_BACK))buttons|=0x0020;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_LEFT_STICK))buttons|=0x0040;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_RIGHT_STICK))buttons|=0x0080;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER))buttons|=0x0100;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER))buttons|=0x0200;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_GUIDE))buttons|=0x0400;
   if(SDL_GetGamepadButton(p,SDL_GAMEPAD_BUTTON_MISC1))buttons|=0x10000;
   result[i]={axis(SDL_GAMEPAD_AXIS_LEFTX),-axis(SDL_GAMEPAD_AXIS_LEFTY),axis(SDL_GAMEPAD_AXIS_RIGHTX),-axis(SDL_GAMEPAD_AXIS_RIGHTY),std::clamp(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER),0.0,1.0),std::clamp(axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER),0.0,1.0),buttons,true};
  }return result;
 }
};
}
#endif
