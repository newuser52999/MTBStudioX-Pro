#pragma once
#include "gamepad_mapping.hpp"
#ifdef _WIN32
#include <windows.h>
#include <xinput.h>
namespace mtb::input {
class XInputDevices {
 HMODULE library_=nullptr;
 using Poll=DWORD(WINAPI*)(DWORD,XINPUT_STATE*);
 Poll poll_=nullptr;
public:
 XInputDevices(){library_=LoadLibraryW(L"xinput1_4.dll");if(library_)poll_=reinterpret_cast<Poll>(GetProcAddress(library_,"XInputGetState"));}
 ~XInputDevices(){if(library_)FreeLibrary(library_);}
 XInputDevices(const XInputDevices&)=delete;
 XInputDevices& operator=(const XInputDevices&)=delete;
 bool available()const{return poll_!=nullptr;}
 GamepadState read(unsigned slot)const{
  if(!poll_||slot>=4)return {};
  XINPUT_STATE s{};if(poll_(slot,&s)!=ERROR_SUCCESS)return {};
  const auto& g=s.Gamepad;
  auto axis=[](SHORT v){return v<0?double(v)/32768.0:double(v)/32767.0;};
  return {axis(g.sThumbLX),axis(g.sThumbLY),axis(g.sThumbRX),axis(g.sThumbRY),double(g.bLeftTrigger)/255,double(g.bRightTrigger)/255,g.wButtons,true};
 }
 std::array<GamepadState,4> read_all()const{return {read(0),read(1),read(2),read(3)};}
};
}
#endif
