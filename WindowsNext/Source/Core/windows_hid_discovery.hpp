#pragma once
#ifdef _WIN32
#include <windows.h>
#include <vector>
#include <string>
namespace mtb::input {
struct HidDeviceInfo { std::wstring path; DWORD vendor=0,product=0,usage_page=0,usage=0; };
inline bool discover_hid_devices(std::vector<HidDeviceInfo>& output){
 UINT count=0;
 if(GetRawInputDeviceList(nullptr,&count,sizeof(RAWINPUTDEVICELIST))==UINT(-1)||count>65536)return false;
 std::vector<RAWINPUTDEVICELIST> list(count);
 if(count){UINT n=GetRawInputDeviceList(list.data(),&count,sizeof(RAWINPUTDEVICELIST));if(n==UINT(-1)||n>list.size())return false;list.resize(n);}
 std::vector<HidDeviceInfo> next;
 for(const auto& item:list){
  if(item.dwType!=RIM_TYPEHID)continue;
  RID_DEVICE_INFO info{};info.cbSize=sizeof(info);UINT bytes=sizeof(info);
  if(GetRawInputDeviceInfoW(item.hDevice,RIDI_DEVICEINFO,&info,&bytes)==UINT(-1))continue;
  UINT chars=0;if(GetRawInputDeviceInfoW(item.hDevice,RIDI_DEVICENAME,nullptr,&chars)==UINT(-1)||!chars||chars>32768)continue;
  std::wstring path(chars,L'\0');
  UINT got=GetRawInputDeviceInfoW(item.hDevice,RIDI_DEVICENAME,path.data(),&chars);
  if(got==UINT(-1)||got>path.size())continue;
  path.resize(got);while(!path.empty()&&path.back()==L'\0')path.pop_back();
  if(!path.empty())next.push_back({path,info.hid.dwVendorId,info.hid.dwProductId,info.hid.usUsagePage,info.hid.usUsage});
 }
 output.swap(next);return true;
}
}
#endif
