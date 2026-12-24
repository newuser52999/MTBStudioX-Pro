#include "../Source/Core/dx12_model.hpp"
#include <iostream>
#include <limits>

int main(){
 using namespace mtb::model;
 Renderer renderer;
 if(!renderer.start(true))return 1;
 const Surface red{1,0,0,0,.65f},green{0,1,0,0,.65f};
 // Draw the nearer triangle first. Painter order would give a green center.
 std::vector<Vertex> mesh={{-.5f,-.5f,.2f,red},{.5f,-.5f,.2f,red},{0,.5f,.2f,red},
                           {-.5f,-.5f,-.2f,green},{.5f,-.5f,-.2f,green},{0,.5f,-.2f,green}};
 Camera c;c.yaw=0;
 constexpr UINT w=301,h=240;
 constexpr size_t stride=w*4+8,center=(h/2)*stride+(w/2)*4;
 std::vector<unsigned char> pixels(h*stride,73);
 auto draw=[&]{return renderer.render(w,h,c,pixels.data(),stride);};
 if(draw()||renderer.upload({})||!renderer.upload(mesh)||!draw())return 2;
 if(pixels[center]<=pixels[center+1]||pixels[center+3]!=255||pixels[w*4]!=73)return 3;
 const auto first=pixels;
 c.shadow=false;
 if(!draw())return 4;
 int shadows=0;
 for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
  const size_t i=y*stride+x*4+3;
  if(first[i]>0&&first[i]<255&&pixels[i]==0)++shadows;
  if(first[i]==255&&pixels[i]!=255)return 5;
 }
 if(shadows<50)return 6;
 c.metal=true;
 if(!draw()||pixels[center+1]==first[center+1])return 7;
 c.metal=false;c.keyX=1.9f;
 if(!draw()||pixels[center]==first[center])return 8;
 mesh[0].x=std::numeric_limits<float>::quiet_NaN();
 if(renderer.upload(mesh)||renderer.render(w,h,c,pixels.data(),w*4-1))return 9;
 if(!renderer.render(128,128,c,pixels.data(),stride))return 10;
 std::cout<<"DX12 WARP model passed depth, material, light, "<<shadows
          <<" projected shadow pixels, resize, padded rows and invalid input\n";
}
