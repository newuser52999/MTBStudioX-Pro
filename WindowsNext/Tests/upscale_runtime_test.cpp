#include "../Source/Core/upscale_runtime.hpp"
#include "../Source/Core/relayvsr_job_plan.hpp"
#include <limits>
int main(){
 using namespace mtb;upscale::Request r;r.id="mtb-lsr-native";
 auto s=settings::select_upscaler(upscale::runtime_catalogue(),r,settings::Compute::Automatic,true);
 std::vector<std::uint8_t> src={10,20,30,255},dst;
 if(!upscale::execute_native(s,src,1,1,2,2,dst)||dst.size()!=16||dst[12]!=10)return 1;
 s.device=settings::Compute::NPU;
 if(upscale::execute_native(s,src,1,1,2,2,dst))return 2;
 auto old=dst;
 if(upscale::execute(s,{}, {},src,1,1,2,2,dst)||dst!=old)return 3;
 upscale::ResizeAdapter bad=[](const auto&,unsigned,unsigned,unsigned,unsigned,auto& out){out={1};return true;};
 if(upscale::execute(s,{},bad,src,1,1,2,2,dst)||dst!=old)return 4;
 upscale::ResizeAdapter mock=upscale::resize_rgba;
 if(!upscale::execute(s,{},mock,src,1,1,2,2,dst)||dst!=old)return 5;
 s.device=settings::Compute::GPU;
 if(!upscale::execute(s,mock,{},src,1,1,2,2,dst)||dst!=old)return 6;
 if(upscale::execute(s,mock,{},src,0,1,2,2,dst)||dst!=old)return 7;
 // Existing native scaler remains a separately selected fallback.
 r.id="relayvsr-x2";r.scale=2;r.external_enabled=false;
 auto models=upscale::runtime_catalogue();
 auto external=settings::select_upscaler(models,r,settings::Compute::CPU,true);
 if(external.result.status!=upscale::Status::Disabled||
    upscale::execute_native(external,src,1,1,2,2,dst)||dst!=old)return 8;
 r.external_enabled=true;
 external=settings::select_upscaler(models,r,settings::Compute::CPU,true);
 if(external.result.status!=upscale::Status::LicenseDenied||
    upscale::execute(external,mock,mock,src,1,1,2,2,dst)||dst!=old)return 9;
 r.id="mtb-lsr-native";r.external_enabled=false;
 auto native=settings::select_upscaler(models,r,settings::Compute::CPU,true);
 if(!upscale::execute_native(native,src,1,1,2,2,dst)||dst!=old)return 10;

 constexpr std::uint64_t G=1024ULL*1024*1024;
 const auto pair2=upscale::relayvsr_pair(2),pair4=upscale::relayvsr_pair(4);
 if(!pair2||!pair4||upscale::relayvsr_pair(3)||
    pair2->dit_sha256.size()!=64||pair2->vae_sha256.size()!=64||
    !pair4->dit_sha256.empty()||!pair4->vae_sha256.empty()||
    pair2->dit_path==pair4->dit_path||pair2->vae_path==pair4->vae_path)return 11;
 auto plan=upscale::plan_relayvsr_window(1280,720,2,1000,16,8*G);
 if(!plan||plan->output_width!=2560||plan->output_height!=1440||
    plan->window_size!=16||plan->peak_frames!=16)return 12;
 upscale::TemporalWindowCursor cursor(1000,plan->window_size);
 std::uint64_t emitted=0;
 while(auto window=cursor.next()) {
  if(window->count>plan->peak_frames)return 13;
  for(unsigned i=window->skip_output;i<window->count;++i)
   if(window->first+i!=emitted++)return 14;
 }
 if(emitted!=1000)return 15;

 // Exact existing image budget, with one additional input/output buffer pair set.
 const auto in=mtb::image_bytes(1280,720),out=mtb::image_bytes(2560,1440);
 const auto exact=256ULL*1024*1024+3*in+4*out+2*(in+out);
 plan=upscale::plan_relayvsr_window(1280,720,2,1000,16,exact);
 if(!plan||plan->window_size!=2||plan->peak_frames!=2||
    plan->retained_bytes!=2*(in+out))return 16;
 if(upscale::plan_relayvsr_window(1280,720,2,1000,16,exact-1))return 17;
 plan=upscale::plan_relayvsr_window(1280,720,2,1,16,exact-1);
 if(!plan||plan->window_size!=2||plan->peak_frames!=1||plan->retained_bytes)return 18;
 plan=upscale::plan_relayvsr_window(1920,1080,4,500,16,8*G);
 if(!plan||plan->peak_frames!=10||plan->window_size!=10)return 19;
 // 4x 4096-square permits one RGB output but not two within the tensor limit.
 if(upscale::plan_relayvsr_window(4096,4096,4,2,16,8*G))return 20;
 plan=upscale::plan_relayvsr_window(4096,4096,4,1,16,8*G);
 if(!plan||plan->peak_frames!=1||plan->output_width!=16384)return 21;
 for(unsigned invalid : {0u,1u,3u,5u,std::numeric_limits<unsigned>::max()})
  if(upscale::plan_relayvsr_window(1280,720,invalid,16,16,8*G))return 22;
 for(unsigned invalid : {0u,1u,17u,std::numeric_limits<unsigned>::max()})
  if(upscale::plan_relayvsr_window(1280,720,2,16,invalid,8*G))return 23;
 if(upscale::plan_relayvsr_window(0,720,2,16,16,8*G)||
    upscale::plan_relayvsr_window(1280,0,2,16,16,8*G)||
    upscale::plan_relayvsr_window(8193,720,2,16,16,8*G)||
    upscale::plan_relayvsr_window(1280,720,2,0,16,8*G)||
    upscale::plan_relayvsr_window(1280,720,2,16,16,0))return 24;
 plan=upscale::plan_relayvsr_window(1,1,2,std::numeric_limits<std::uint64_t>::max(),
                                  16,std::numeric_limits<std::uint64_t>::max());
 if(!plan||plan->peak_frames!=16)return 25;
 return 0;
}
