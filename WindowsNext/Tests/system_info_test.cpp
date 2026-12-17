// Hardware detection: sane values on any machine, nothing assumed.
#if defined(_WIN32)
// Define the SDK's DXCore GUIDs in this file only, to compare with ours.
#include <initguid.h>
#endif
#include "../Source/Core/system_info.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace mtb::system;

int main(){
 // Formatting and capability mapping (pure functions).
 assert(format_bytes(0)=="0 B");
 assert(format_bytes(1536)=="1.5 KB");
 assert(format_bytes(8ull*1024*1024*1024)=="8.0 GB");
 assert(std::strcmp(vendor_name(0x1002),"AMD")==0&&std::strcmp(vendor_name(0x10DE),"NVIDIA")==0);
 {
  SystemInfo fake;
  fake.npu=Detection::NotDetected;
  GpuInfo warp;warp.software=true;warp.dx12=true;fake.gpus.push_back(warp);
  auto c=to_capabilities(fake);
  assert(c.cpu&&!c.gpu&&!c.dx12&&!c.npu);           // software adapters do not count as a GPU
  assert(software_dx12_only(fake));
  assert(is_basic_render_driver(0x1414,0x8c)&&!is_basic_render_driver(0x10DE,0x8c));
  fake.npu=Detection::Unknown;
  assert(!to_capabilities(fake).npu);              // unknown is never treated as present
  fake.npu=Detection::Detected;
  GpuInfo gpu;gpu.dx12=true;fake.gpus.push_back(gpu);
  c=to_capabilities(fake);
  assert(c.gpu&&c.dx12&&c.npu&&!software_dx12_only(fake));
 }
#if defined(_WIN32)&&defined(MTB_SYSTEM_INFO_HAS_DXCORE)
 // Our GUID constants must equal the Windows SDK's.
 assert(IsEqualGUID(detail::dxcore_generic_ml,DXCORE_ADAPTER_ATTRIBUTE_D3D12_GENERIC_ML));
 assert(IsEqualGUID(detail::dxcore_graphics,DXCORE_ADAPTER_ATTRIBUTE_D3D12_GRAPHICS));
#endif

 // Live detection on this machine.
 auto info=detect_system();
 for(const auto& g:info.gpus)if(is_basic_render_driver(g.vendor_id,g.device_id))assert(g.software);   // never counted as a GPU
 assert(info.logical_cores>=1);
 assert(info.total_ram>0&&info.available_ram<=info.total_ram);
 assert(info.physical_cores==0||info.physical_cores<=info.logical_cores);
 assert(info.npu==Detection::Detected?!info.npus.empty():info.npus.empty());
 assert(info.npu==Detection::Detected||!info.npu_note.empty());
 for(const auto& g:info.gpus){
  assert(!g.name.empty());
  assert(!g.vram_live||g.vram_usage<=g.vram_budget*4+ (1ull<<30));   // usage can exceed budget briefly, never absurdly
  if(g.dx12)assert(!g.feature_level.empty());
 }
#if defined(_WIN32)
 assert(!info.gpus.empty());   // Windows always lists at least the Basic Render Driver
#endif
 const auto before=info.available_ram;
 assert(refresh_usage(info));
 (void)before;

 std::printf("CPU: %s (%s), %u logical / %u physical cores, AVX2 %s, AVX-512 %s\n",
  info.cpu_name.empty()?"?":info.cpu_name.c_str(),info.cpu_vendor.c_str(),info.logical_cores,info.physical_cores,
  info.avx2?"yes":"no",info.avx512?"yes":"no");
 std::printf("RAM: %s available of %s\n",format_bytes(info.available_ram).c_str(),format_bytes(info.total_ram).c_str());
 for(const auto& g:info.gpus)
  std::printf("GPU: %s [%s%s] VRAM %s, DX12 %s %s, driver %s%s\n",g.name.c_str(),vendor_name(g.vendor_id),g.software?", software":"",
   format_bytes(g.dedicated_vram).c_str(),g.dx12?"yes":"no",g.feature_level.c_str(),g.driver_version.empty()?"?":g.driver_version.c_str(),
   g.vram_live?(", in use "+format_bytes(g.vram_usage)+" of "+format_bytes(g.vram_budget)).c_str():"");
 std::printf("NPU: %s%s%s\n",detection_name(info.npu),info.npu_note.empty()?"":" - ",info.npu_note.c_str());
 for(const auto& n:info.npus)std::printf("  %s (%s)\n",n.name.c_str(),format_bytes(n.dedicated_memory).c_str());
 return 0;
}
