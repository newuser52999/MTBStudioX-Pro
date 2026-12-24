#include "../Source/Core/dx12_viewport.hpp"
#include "../Source/Core/dx12_sprite_cache.hpp"
#include <chrono>
#include <iostream>
#include <string_view>

using namespace mtb::sprites;

static bool check_capacity(ID3D12Device* device){
 Dx12SpriteBuffer buffer;
 VertexBatch batch;
 batch.vertices.push_back({1,2,0,1});
 if(!upload_vertices(device,batch,buffer)||!buffer.view.BufferLocation)return false;
 auto first=buffer.resource;
 batch.vertices.resize(4096);
 if(!upload_vertices(device,batch,buffer)||buffer.resource.Get()!=first.Get())return false;
 batch.vertices.resize(4097);
 if(!upload_vertices(device,batch,buffer)||buffer.resource.Get()==first.Get())return false;
 auto grown=buffer.resource;
 batch.vertices.resize(3);
 if(!upload_vertices(device,batch,buffer)||buffer.resource.Get()!=grown.Get())return false;
 if(upload_vertices(nullptr,batch,buffer)||upload_vertices(device,{},buffer))return false;
 return buffer.resource.Get()==grown.Get()&&buffer.view.BufferLocation==grown->GetGPUVirtualAddress()
     &&buffer.view.SizeInBytes==3*sizeof(Vertex)&&buffer.view.StrideInBytes==sizeof(Vertex);
}

// A grid of 1024 sprites moves between the left and right halves each frame.
// Checking both sides catches stale writes even if the buffer identity is stable.
static VertexBatch grid(float offset){
 VertexBatch batch;
 for(int y=0;y<32;++y)for(int x=0;x<32;++x){
  const float l=offset+x/32.f,r=l+1/32.f,t=1-y/16.f,b=t-1/16.f;
  batch.vertices.insert(batch.vertices.end(),{{l,t,0,0},{r,t,1,0},{r,b,1,1},{l,t,0,0},{r,b,1,1},{l,b,0,1}});
 }
 batch.ranges.push_back({1,0,UINT(batch.vertices.size())});
 return batch;
}

static int run(mtb::Dx12Device& device,HWND window,bool hardware){
 if(!check_capacity(device.device()))return 1;
 mtb::Dx12Viewport view;
 UINT width=640,height=360;
 if(!view.start(device,window,width,height)||!view.begin_capture(device,width,height))return 2;
 Dx12SpritePipeline pipeline;
 Dx12SpriteCache cache;
 if(!pipeline.start(device.device(),DXGI_FORMAT_R8G8B8A8_UNORM)||!cache.start(device.device(),1))return 3;
 if(!view.clear_frame(device,false,[&](auto* list){
  return cache.add(device.device(),list,1,mtb::RgbaImage{1,1,{255,0,0,255}});
 }))return 4;
 cache.release_staging_after_fence();
 const VertexBatch batches[]={grid(-1),grid(0)};
 Dx12SpriteBuffer buffer;
 std::vector<unsigned char> pixels;
 std::vector<double> cpu_us,fresh_us,queue_ms;
 const int samples=hardware?120:30;
 constexpr int warmup=6;
 for(int i=0;i<warmup+samples;++i){
  const auto& batch=batches[i%2];
  // Time the same upload with a fresh resource for a CPU-side control.
  Dx12SpriteBuffer fresh;
  const auto start=std::chrono::steady_clock::now();
  if(!upload_vertices(device.device(),batch,fresh))return 14;
  const auto allocation=std::chrono::steady_clock::now()-start;
  auto* previous=buffer.resource.Get();
  const auto before=std::chrono::steady_clock::now();
  if(!upload_vertices(device.device(),batch,buffer))return 5;
  const auto elapsed=std::chrono::steady_clock::now()-before;
  if(i&&previous!=buffer.resource.Get())return 6;
  if(!view.clear_frame(device,true,[&](auto* list){
   return record_sprites(list,pipeline,buffer,batch,cache.textures(),cache.slots());
  })||!view.copy_frame(pixels))return 7;
  for(UINT side=0;side<2;++side){
   const auto p=4*((height/2)*width+width/4+side*(width/2));
   if(side==UINT(i%2)){
    if(pixels[p]!=255||pixels[p+1]!=0||pixels[p+2]!=0||pixels[p+3]!=255)return 8;
   }else if(pixels[p]>20||pixels[p+2]<25)return 9;
  }
  if(i>=warmup){
   fresh_us.push_back(std::chrono::duration<double,std::micro>(allocation).count());
   cpu_us.push_back(std::chrono::duration<double,std::micro>(elapsed).count());
   if(view.gpu_ms()>0)queue_ms.push_back(view.gpu_ms());
  }
 }
 std::sort(fresh_us.begin(),fresh_us.end());
 std::sort(cpu_us.begin(),cpu_us.end());
 std::sort(queue_ms.begin(),queue_ms.end());
 std::cout<<"Backend="<<(hardware?"hardware":"WARP software")<<" sprites=1024 resolution=640x360"
          <<" frames="<<samples<<" warmup="<<warmup<<" render_buffer_allocations=1"
          <<" fresh_upload_median_us="<<fresh_us[samples/2]<<" reused_upload_median_us="<<cpu_us[samples/2]<<" timestamp_samples="<<queue_ms.size();
 if(queue_ms.size()==cpu_us.size()){
  std::cout<<" queue_median_ms="<<queue_ms[samples/2]<<" queue_p95_ms="<<queue_ms[(samples*95+99)/100-1];
 }else std::cout<<" incomplete timestamps";
 std::cout<<std::endl;
 return hardware&&queue_ms.size()!=cpu_us.size()?10:0;
}

int main(int argc,char** argv){
 const bool probe=argc==2&&std::string_view(argv[1])=="--probe-hardware";
 const bool hardware=probe||(argc==2&&std::string_view(argv[1])=="--hardware");
 if(argc!=1&&!hardware)return 11;
 mtb::Dx12Device device;
 if(!(hardware?device.start():device.start_warp())){
  std::cerr<<(hardware?"No hardware DX12 device":"WARP unavailable")<<std::endl;
  return probe?0:(hardware?12:77);
 }
 if(device.software()==hardware)return 17;
 // Confirm the actual D3D12 device identity, including unflagged WARP.
 Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
 Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
 DXGI_ADAPTER_DESC1 desc{};
 if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())))||
    FAILED(factory->EnumAdapterByLuid(device.device()->GetAdapterLuid(),IID_PPV_ARGS(adapter.GetAddressOf())))||
    FAILED(adapter->GetDesc1(&desc)))return 15;
 std::cout<<"DXGI vendor=0x"<<std::hex<<desc.VendorId<<" device=0x"<<desc.DeviceId
          <<" flags=0x"<<desc.Flags<<std::dec<<std::endl;
 if(hardware&&((desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)||
               mtb::system::is_basic_render_driver(desc.VendorId,desc.DeviceId)))return 16;
 HWND window=CreateWindowExW(0,L"STATIC",L"DX12 sprite check",WS_POPUP,0,0,640,360,
                             nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 if(!window)return 13;
 const int result=run(device,window,hardware);
 DestroyWindow(window);
 if(result)std::cerr<<"DX12 check failed at step "<<result<<std::endl;
 return result;
}
