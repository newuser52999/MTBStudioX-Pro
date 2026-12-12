#include "../Source/Core/upscale_runtime.hpp"
int main(){
 using namespace mtb;upscale::Request r;r.id="mtb-lsr-native";
 auto s=settings::select_upscaler(upscale::runtime_catalogue(),r,settings::Compute::Automatic,true);
 std::vector<std::uint8_t> src={10,20,30,255},dst;
 if(!upscale::execute_native(s,src,1,1,2,2,dst)||dst.size()!=16||dst[12]!=10)return 1;
 s.device=settings::Compute::NPU;
 if(upscale::execute_native(s,src,1,1,2,2,dst))return 2;
 return 0;
}
