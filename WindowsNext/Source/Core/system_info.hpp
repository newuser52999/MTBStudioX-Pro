#pragma once
// Capability-based hardware detection: CPU, memory, graphics adapters and
// ML accelerators (NPUs), as reported by the OS at run time. Nothing is
// assumed: an NPU is "Detected" only when Windows' DXCore lists a hardware
// adapter that supports D3D12 generic ML but not graphics. When DXCore is
// missing or fails, the answer is "Unknown", never "Detected".
//
// detect_system() does the slow part once (it creates a D3D12 device per
// adapter to read its feature level: call it off the UI thread);
// refresh_usage() re-reads RAM and per-adapter VRAM use cheaply.
#include "capabilities.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#include <dxgi1_4.h>
#include <d3d12.h>
#include <wrl/client.h>
#if __has_include(<dxcore.h>)
#include <dxcore.h>
#define MTB_SYSTEM_INFO_HAS_DXCORE 1
#endif
#endif
#if defined(_M_X64)||defined(_M_IX86)||defined(__x86_64__)||defined(__i386__)
#define MTB_SYSTEM_INFO_X86 1
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#endif
#if !defined(_WIN32)
#include <fstream>
#include <unistd.h>
#endif

namespace mtb::system {

enum class Detection { Unknown, NotDetected, Detected };

struct GpuInfo {
 std::string name;
 std::uint32_t vendor_id=0,device_id=0;
 std::uint64_t luid=0;                 // matches the adapter between refreshes
 std::uint64_t dedicated_vram=0,shared_memory=0;
 std::string driver_version;           // "a.b.c.d" when Windows reports it
 bool software=false;                  // e.g. Microsoft Basic Render Driver (WARP)
 bool dx12=false;
 std::string feature_level;            // highest D3D12 feature level, e.g. "12_1"
 std::uint64_t vram_budget=0,vram_usage=0;   // local segment, live
 bool vram_live=false;
};

struct AcceleratorInfo {
 std::string name;
 std::uint64_t dedicated_memory=0;
};

struct SystemInfo {
 std::string cpu_name,cpu_vendor;
 unsigned logical_cores=0,physical_cores=0;   // 0 = not reported
 bool avx2=false,avx512=false;               // CPU and OS both support it
 std::uint64_t total_ram=0,available_ram=0;
 std::vector<GpuInfo> gpus;
 Detection npu=Detection::Unknown;
 std::vector<AcceleratorInfo> npus;
 std::string npu_note;                        // why Unknown / NotDetected
};

inline const char* vendor_name(std::uint32_t id){
 switch(id){
  case 0x1002:case 0x1022:return "AMD";
  case 0x10DE:return "NVIDIA";
  case 0x8086:return "Intel";
  case 0x1414:return "Microsoft";
  case 0x5143:return "Qualcomm";
  default:return "Other";
 }
}
inline const char* detection_name(Detection d){
 return d==Detection::Detected?"Detected":d==Detection::NotDetected?"Not detected":"Unknown";
}

inline std::string format_bytes(std::uint64_t bytes){
 static const char* units[]={"B","KB","MB","GB","TB"};
 double v=double(bytes);int u=0;
 while(v>=1024.0&&u<4){v/=1024.0;++u;}
 char buffer[32];
 std::snprintf(buffer,sizeof buffer,u?"%.1f %s":"%.0f %s",v,units[u]);
 return buffer;
}

// Microsoft Basic Render Driver (WARP): Windows can list it without the
// software flag (seen on GitHub runners), so identify it by its documented IDs.
inline bool is_basic_render_driver(std::uint32_t vendor,std::uint32_t device){return vendor==0x1414&&device==0x8c;}
// True when DX12 can run only through a software adapter.
inline bool software_dx12_only(const SystemInfo& info){
 bool soft=false;
 for(const auto& g:info.gpus){if(g.dx12&&!g.software)return false;if(g.dx12&&g.software)soft=true;}
 return soft;
}
// Capabilities for backend selection: only what was actually detected.
inline settings::Capabilities to_capabilities(const SystemInfo& info){
 settings::Capabilities c;
 c.cpu=true;
 for(const auto& g:info.gpus)if(!g.software){c.gpu=true;if(g.dx12)c.dx12=true;}
 c.npu=info.npu==Detection::Detected;
 return c;
}

namespace detail {
#if defined(MTB_SYSTEM_INFO_X86)
inline void cpuid(unsigned leaf,unsigned sub,unsigned r[4]){
#if defined(_MSC_VER)
 int v[4];__cpuidex(v,int(leaf),int(sub));for(int i=0;i<4;++i)r[i]=unsigned(v[i]);
#else
 __cpuid_count(leaf,sub,r[0],r[1],r[2],r[3]);
#endif
}
inline unsigned long long xgetbv0(){
#if defined(_MSC_VER)
 return _xgetbv(0);
#else
 unsigned lo=0,hi=0;__asm__ volatile("xgetbv":"=a"(lo),"=d"(hi):"c"(0));return (unsigned long long)hi<<32|lo;
#endif
}
#endif

inline void detect_cpu(SystemInfo& info){
 info.logical_cores=std::thread::hardware_concurrency();
#if defined(MTB_SYSTEM_INFO_X86)
 unsigned r[4]{};
 detail::cpuid(0,0,r);
 const unsigned max_leaf=r[0];
 char vendor[13]{};
 std::copy_n(reinterpret_cast<const char*>(&r[1]),4,vendor);
 std::copy_n(reinterpret_cast<const char*>(&r[3]),4,vendor+4);
 std::copy_n(reinterpret_cast<const char*>(&r[2]),4,vendor+8);
 info.cpu_vendor=vendor;
 detail::cpuid(0x80000000u,0,r);
 if(r[0]>=0x80000004u){
  char brand[49]{};
  for(unsigned i=0;i<3;++i){detail::cpuid(0x80000002u+i,0,r);std::copy_n(reinterpret_cast<const char*>(r),16,brand+16*i);}
  std::string name(brand);
  const auto first=name.find_first_not_of(' ');
  info.cpu_name=first==std::string::npos?std::string():name.substr(first,name.find_last_not_of(' ')-first+1);
 }
 // AVX2 / AVX-512F need the CPU flag *and* the OS saving the registers.
 if(max_leaf>=7){
  detail::cpuid(1,0,r);
  const bool osxsave=(r[2]>>27)&1u,avx=(r[2]>>28)&1u;
  const unsigned long long xcr0=osxsave?xgetbv0():0;
  detail::cpuid(7,0,r);
  info.avx2=avx&&((r[1]>>5)&1u)&&(xcr0&0x6u)==0x6u;
  info.avx512=((r[1]>>16)&1u)&&(xcr0&0xE6u)==0xE6u;
 }
#endif
}
}

#if defined(_WIN32)
namespace detail {
using Microsoft::WRL::ComPtr;
inline std::string narrow(const wchar_t* w){
 if(!w||!*w)return {};
 const int n=WideCharToMultiByte(CP_UTF8,0,w,-1,nullptr,0,nullptr,nullptr);
 if(n<=1)return {};
 std::string s(std::size_t(n),'\0');
 WideCharToMultiByte(CP_UTF8,0,w,-1,s.data(),n,nullptr,nullptr);
 s.pop_back();return s;
}
inline std::uint64_t luid_value(LUID l){return (std::uint64_t(std::uint32_t(l.HighPart))<<32)|l.LowPart;}

inline void detect_memory(SystemInfo& info){
 MEMORYSTATUSEX m{};m.dwLength=sizeof m;
 if(GlobalMemoryStatusEx(&m)){info.total_ram=m.ullTotalPhys;info.available_ram=m.ullAvailPhys;}
}

inline void detect_physical_cores(SystemInfo& info){
 DWORD length=0;
 GetLogicalProcessorInformationEx(RelationProcessorCore,nullptr,&length);
 if(GetLastError()!=ERROR_INSUFFICIENT_BUFFER||!length)return;
 std::vector<unsigned char> buffer(length);
 auto* p=reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data());
 if(!GetLogicalProcessorInformationEx(RelationProcessorCore,p,&length))return;
 unsigned cores=0;
 for(DWORD offset=0;offset<length;){
  auto* item=reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data()+offset);
  if(item->Relationship==RelationProcessorCore)++cores;
  if(!item->Size)break;
  offset+=item->Size;
 }
 info.physical_cores=cores;
 const DWORD active=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
 if(active)info.logical_cores=active;
}

inline std::string feature_level_name(D3D_FEATURE_LEVEL level){
 const unsigned v=unsigned(level);
 char text[16];std::snprintf(text,sizeof text,"%u_%u",(v>>12)&0xF,(v>>8)&0xF);
 return text;
}

inline void detect_gpus(SystemInfo& info){
 ComPtr<IDXGIFactory1> factory;
 if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))return;
 for(UINT i=0;;++i){
  ComPtr<IDXGIAdapter1> adapter;
  if(factory->EnumAdapters1(i,&adapter)==DXGI_ERROR_NOT_FOUND)break;
  if(!adapter)continue;
  DXGI_ADAPTER_DESC1 desc{};
  if(FAILED(adapter->GetDesc1(&desc)))continue;
  GpuInfo g;
  g.name=narrow(desc.Description);
  g.vendor_id=desc.VendorId;g.device_id=desc.DeviceId;g.luid=luid_value(desc.AdapterLuid);
  g.dedicated_vram=desc.DedicatedVideoMemory;g.shared_memory=desc.SharedSystemMemory;
  g.software=(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)!=0||is_basic_render_driver(desc.VendorId,desc.DeviceId);
  LARGE_INTEGER umd{};
  if(SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice),&umd))){
   char text[48];
   std::snprintf(text,sizeof text,"%u.%u.%u.%u",unsigned(HIWORD(umd.HighPart)),unsigned(LOWORD(umd.HighPart)),
                 unsigned(HIWORD(umd.LowPart)),unsigned(LOWORD(umd.LowPart)));
   g.driver_version=text;
  }
  ComPtr<ID3D12Device> device;
  if(SUCCEEDED(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)))){
   g.dx12=true;
   // Highest first; 12_2 (0xc200) by value so older SDK headers still build.
   const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL(0xc200),D3D_FEATURE_LEVEL_12_1,D3D_FEATURE_LEVEL_12_0,D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};
   D3D12_FEATURE_DATA_FEATURE_LEVELS query{};
   query.NumFeatureLevels=UINT(std::size(levels));query.pFeatureLevelsRequested=levels;
   if(SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS,&query,sizeof query)))
    g.feature_level=feature_level_name(query.MaxSupportedFeatureLevel);
  }
  info.gpus.push_back(std::move(g));
 }
}

inline void refresh_vram(SystemInfo& info){
 ComPtr<IDXGIFactory1> factory;
 if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))return;
 for(UINT i=0;;++i){
  ComPtr<IDXGIAdapter1> adapter;
  if(factory->EnumAdapters1(i,&adapter)==DXGI_ERROR_NOT_FOUND)break;
  if(!adapter)continue;
  DXGI_ADAPTER_DESC1 desc{};
  ComPtr<IDXGIAdapter3> adapter3;
  if(FAILED(adapter->GetDesc1(&desc))||FAILED(adapter.As(&adapter3)))continue;
  DXGI_QUERY_VIDEO_MEMORY_INFO local{};
  if(FAILED(adapter3->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&local)))continue;
  for(auto& g:info.gpus)if(g.luid==luid_value(desc.AdapterLuid)){
   g.vram_budget=local.Budget;g.vram_usage=local.CurrentUsage;g.vram_live=true;
  }
 }
}

#if defined(MTB_SYSTEM_INFO_HAS_DXCORE)
// Values from dxcore_interface.h (checked against the SDK in system_info_test).
inline constexpr GUID dxcore_generic_ml={0xb71b0d41,0x1088,0x422f,{0xa2,0x7c,0x02,0x50,0xb7,0xd3,0xa9,0x88}};
inline constexpr GUID dxcore_graphics={0x0c9ece4d,0x2f6e,0x4f01,{0x8c,0x96,0xe8,0x9e,0x33,0x1b,0x47,0xb1}};
#endif

// DXCore is loaded at run time (Windows 10 2004 and later), so the program
// still starts where it does not exist; NPU detection is then Unknown.
inline void detect_npus(SystemInfo& info){
#if defined(MTB_SYSTEM_INFO_HAS_DXCORE)
 HMODULE module=LoadLibraryExW(L"dxcore.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!module){info.npu=Detection::Unknown;info.npu_note="DXCore is not available on this Windows version.";return;}
 using CreateFactory=HRESULT(WINAPI*)(REFIID,void**);
 auto create=reinterpret_cast<CreateFactory>(reinterpret_cast<void*>(GetProcAddress(module,"DXCoreCreateAdapterFactory")));
 info.npu=Detection::Unknown;
 if(!create){info.npu_note="DXCore has no adapter factory.";FreeLibrary(module);return;}
 {
  ComPtr<IDXCoreAdapterFactory> factory;
  ComPtr<IDXCoreAdapterList> list;
  if(FAILED(create(__uuidof(IDXCoreAdapterFactory),reinterpret_cast<void**>(factory.GetAddressOf())))||
     FAILED(factory->CreateAdapterList(1,&dxcore_generic_ml,IID_PPV_ARGS(&list)))){
   info.npu_note="DXCore could not list ML adapters.";
  }else{
   bool any_failed=false;
   for(uint32_t i=0;i<list->GetAdapterCount();++i){
    ComPtr<IDXCoreAdapter> adapter;
    if(FAILED(list->GetAdapter(i,IID_PPV_ARGS(&adapter)))){any_failed=true;continue;}
    bool hardware=false;
    if(FAILED(adapter->GetProperty(DXCoreAdapterProperty::IsHardware,&hardware))){any_failed=true;continue;}
    if(!hardware||adapter->IsAttributeSupported(dxcore_graphics))continue;   // GPUs also do ML; only compute-only counts
    AcceleratorInfo a;
    std::size_t size=0;
    if(adapter->IsPropertySupported(DXCoreAdapterProperty::DriverDescription)&&
       SUCCEEDED(adapter->GetPropertySize(DXCoreAdapterProperty::DriverDescription,&size))&&size>1&&size<4096){
     std::string text(size,'\0');
     if(SUCCEEDED(adapter->GetProperty(DXCoreAdapterProperty::DriverDescription,size,text.data())))a.name=text.c_str();
    }
    std::uint64_t memory=0;
    if(SUCCEEDED(adapter->GetProperty(DXCoreAdapterProperty::DedicatedAdapterMemory,&memory)))a.dedicated_memory=memory;
    if(a.name.empty())a.name="ML accelerator";
    info.npus.push_back(std::move(a));
   }
   if(!info.npus.empty()){info.npu=Detection::Detected;info.npu_note.clear();}
   else if(any_failed)info.npu_note="Some DXCore adapters could not be read.";
   else{info.npu=Detection::NotDetected;info.npu_note="Windows reports no compute-only ML accelerator (GPUs may still run ML).";}
  }
 }
 FreeLibrary(module);   // all DXCore objects are released above
#else
 info.npu=Detection::Unknown;info.npu_note="Built without DXCore headers.";
#endif
}
}

inline bool refresh_usage(SystemInfo& info){
 detail::detect_memory(info);
 detail::refresh_vram(info);
 return info.total_ram>0;
}

// NPU only (cheap: no GPU or CPU scan). Detected only when Windows lists a
// hardware ML adapter without graphics; never assumed.
inline Detection detect_npu(std::string* note=nullptr){
 SystemInfo info;detail::detect_npus(info);
 if(note)*note=info.npu_note;
 return info.npu;
}
inline SystemInfo detect_system(){
 SystemInfo info;
 detail::detect_cpu(info);
 detail::detect_physical_cores(info);
 detail::detect_memory(info);
 detail::detect_gpus(info);
 detail::refresh_vram(info);
 detail::detect_npus(info);
 return info;
}
#else
namespace detail {
inline void detect_memory(SystemInfo& info){
 const long pages=sysconf(_SC_PHYS_PAGES),available=sysconf(_SC_AVPHYS_PAGES),size=sysconf(_SC_PAGE_SIZE);
 if(pages>0&&size>0)info.total_ram=std::uint64_t(pages)*std::uint64_t(size);
 if(available>0&&size>0)info.available_ram=std::uint64_t(available)*std::uint64_t(size);
}
}
inline bool refresh_usage(SystemInfo& info){detail::detect_memory(info);return info.total_ram>0;}
inline Detection detect_npu(std::string* note=nullptr){if(note)*note="NPU detection uses DXCore and is Windows-only.";return Detection::Unknown;}
inline SystemInfo detect_system(){
 SystemInfo info;
 detail::detect_cpu(info);
 detail::detect_memory(info);
 info.npu=Detection::Unknown;info.npu_note="NPU detection uses DXCore and is Windows-only.";
 return info;
}
#endif
}
