#pragma once
#include "hardware_session.hpp"
#ifdef _WIN32
#include <windows.h>
#include <cstddef>
#include <cstring>
namespace mtb::input {
// Caller registers the intended HID usage and dispatches WM_INPUT.
inline bool receive_custom_raw_input(HRAWINPUT handle,HANDLE expected,HardwareSession& session,HardwareBridge& bridge,const std::array<AxisCalibration,4>& calibration,std::uint64_t now){
 UINT size=0;
 if(!expected||GetRawInputData(handle,RID_INPUT,nullptr,&size,sizeof(RAWINPUTHEADER))!=0||size<sizeof(RAWINPUTHEADER)||size>65536)return false;
 std::vector<std::uint8_t> data(size);
 if(GetRawInputData(handle,RID_INPUT,data.data(),&size,sizeof(RAWINPUTHEADER))!=data.size())return false;
 RAWINPUTHEADER header{};std::memcpy(&header,data.data(),sizeof(header));
 if(header.dwType!=RIM_TYPEHID||header.hDevice!=expected)return false;
 constexpr auto offset=offsetof(RAWINPUT,data)+offsetof(RAWHID,bRawData);
 if(data.size()<offset)return false;
 DWORD length=0,count=0;
 std::memcpy(&length,data.data()+offsetof(RAWINPUT,data)+offsetof(RAWHID,dwSizeHid),sizeof(length));
 std::memcpy(&count,data.data()+offsetof(RAWINPUT,data)+offsetof(RAWHID,dwCount),sizeof(count));
 if(length!=14||!count||count>(data.size()-offset)/length)return false;
 for(DWORD i=0;i<count;++i){
 auto start=data.begin()+offset+i*length;
 if(!session.receive(bridge,std::vector<std::uint8_t>(start,start+length),calibration,now))return false;
 }
 return true;
}
}
#endif
