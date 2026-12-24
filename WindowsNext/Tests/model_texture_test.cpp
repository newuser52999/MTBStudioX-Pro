#include "../Source/Core/model_texture.hpp"
#include <iostream>

int main(){
 using namespace mtb::model;
 std::vector<unsigned> data;
 if(!pack_textures({},{},data)||data.size()!=7||data[data[4]/4]!=0xffffffffu)return 1;
 Vertex v{};
 v.surface.colorMap=1;
 v.surface.mrMap=1;
 Texture image{2,1,{255,255,255,255,0,0,0,255}};
 if(!pack_textures({v},{image},data))return 2;
 auto pixel=[&](unsigned level,unsigned view){
  return data.at(data.at(data.at(1)/4+3+2*level+view)/4);
 };
 if(pixel(0,0)!=0xffffffffu||pixel(0,1)!=pixel(0,0)||
    pixel(1,0)!=0xff808080u||pixel(1,1)!=0xffbcbcbcu)return 3;
 // The last texel in an odd-sized source must contribute to the average.
 image={3,1,{0,0,0,255,0,0,0,255,255,0,0,255}};
 if(!pack_textures({v},{image},data)||pixel(1,0)!=0xff000055u||pixel(1,1)!=0xff00009cu)return 4;
 for(unsigned w:{1,2,5,7,16,31,128,8192})for(unsigned h:{1,2,3,6,33}){
  image={w,h,std::vector<std::uint8_t>(w*h*4,89)};
  for(unsigned i=3;i<image.rgba.size();i+=4)image.rgba[i]=255;
  for(unsigned mode=1;mode<=3;++mode){
   v.surface.colorMap=mode>>1;v.surface.mrMap=mode&1;
   if(!pack_textures({v},{image},data))return 5;
   const auto last=data.at(data.at(1)/4+2);
   if((std::max(w,h)>>last)!=1||pixel(last,0)!=0xff595959u||pixel(last,1)!=pixel(last,0))return 6;
   if(data.size()>3*w*h+40)return 7;
  }
 }
 image.rgba.pop_back();
 if(pack_textures({v},{image},data)||pack_textures({v},{},data)||
    pack_textures({},{{8193,1,{}}},data)||pack_textures({},std::vector<Texture>(65),data))return 8;
 std::cout<<"Texture mip levels, odd dimensions, sRGB and shared data views passed\n";
}
