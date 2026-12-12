#include "../Source/Core/dx12_upscale_provider.hpp"
#include <fstream>
#include <iterator>
#include <filesystem>
#include <iostream>
#include <cstdlib>
int main(int argc,char** argv){
 if(argc!=2)return 1;
 mtb::Dx12Device d;
 if(!d.start_warp()){std::cerr<<"WARP unavailable";return 2;}
 std::ifstream in(std::filesystem::path(argv[1]),std::ios::binary);
 std::vector<char> code((std::istreambuf_iterator<char>(in)),{});
 mtb::Dx12ResizePipeline p;
 if(!p.start(d.device(),code.data(),code.size()))return 3;
 std::vector<std::uint8_t> src{0,10,20,255,200,100,50,255,40,60,80,128,255,0,100,0},cpu,gpu;
 if(!mtb::upscale::resize_rgba(src,2,2,7,5,cpu))return 4;
 if(!mtb::execute_dx12_resize(d,p,src,2,2,7,5,gpu))return 5;
 if(cpu.size()!=gpu.size())return 6;
 for(std::size_t i=0;i<cpu.size();++i)if(std::abs(int(cpu[i])-int(gpu[i]))>1){std::cerr<<"Mismatch at "<<i;return 7;}
 return 0;
}
