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
 if(renderer.upload(mesh,{}, {0,1,6})||renderer.upload(mesh,{}, {0,1}))return 35;
 // Reorder vertex storage, preserve the original draw order via indices.
 std::swap(mesh[0],mesh[4]);
 if(!renderer.upload(mesh,{}, {4,1,2,3,0,5})||!draw()||pixels!=first)return 36;
 std::swap(mesh[0],mesh[4]);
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
 // A separate triangle lies between the key light and the receiver,
 // above the central camera ray. Only a light-space test can darken this pixel.
 c=Camera{};c.yaw=0;c.pitch=0;
 const Surface white{1,1,1,0,.45f};
 mesh={{-.5f,-.5f,0,white,0,1},{.5f,-.5f,0,white,1,1},{0,.5f,0,white,.5f,0},
       {-.30f,.20f,.144f,red},{-.03f,.20f,.144f,red},{-.165f,.45f,.144f,red}};
 if(!renderer.upload(mesh)||!draw())return 11;
 const int occluded=pixels[center];
 c.shadow=false;
 if(!draw()||pixels[center]<=occluded+8)return 12;
 const int lit=pixels[center];
 mesh.resize(3);
 Texture color{2,1,{255,0,0,255,0,255,0,255}},normal{1,1,{220,128,220,255}};
 for(auto& v:mesh)v.surface.colorMap=1;
 if(renderer.upload(mesh)||renderer.upload(mesh,{{2,2,{0}}}))return 13;
 if(!renderer.upload(mesh,{color})||!draw())return 14;
 if(pixels[center-80]<=pixels[center-79]||pixels[center+80]>=pixels[center+81])return 15;
 const auto flat=pixels[center];
 for(auto& v:mesh)v.surface.normalMap=2;
 if(!renderer.upload(mesh,{color,normal})||!draw()||pixels[center]==flat)return 16;
 for(auto& v:mesh)v.surface.normalScale=0;
 if(!renderer.upload(mesh,{color,normal})||!draw()||pixels[center]!=flat)return 17;
 for(auto& v:mesh)v.surface={.6f,.6f,.6f,1,.1f};
 if(!renderer.upload(mesh)||!draw())return 18;
 const auto polished=pixels[center];
 for(auto& v:mesh)v.surface.roughness=.95f;
 if(!renderer.upload(mesh)||!draw()||pixels[center]==polished)return 19;
 // Isolate the ambient contribution with a narrow raised strip on the receiver.
 c=Camera{};c.yaw=c.pitch=0;c.shadow=false;
 for(auto& v:mesh)v.surface=white;
 mesh.insert(mesh.end(),{{.01f,-.25f,.04f,white},{.12f,-.25f,.04f,white},{.01f,.25f,.04f,white}});
 if(!renderer.upload(mesh)||!draw())return 20;
 auto shaded=pixels;
 c.ao=false;
 if(!draw())return 21;
 int darkened=0;
 for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
  const size_t i=y*stride+x*4;
  if(pixels[i+3]==255&&pixels[i]>shaded[i]+2)++darkened;
 }
 if(darkened<10)return 22;
 const auto plain=pixels[center];
 c.skin=true;
 if(!draw()||pixels[center]<=pixels[center+2])return 23;
 c.skinMaterial=7;
 if(!draw()||pixels[center]!=plain)return 33;
 for(auto& v:mesh)v.surface.material=7;
 if(!renderer.upload(mesh)||!draw()||pixels[center]<=pixels[center+2])return 34;
 c.skin=false;c.exposure=1;
 if(!draw()||pixels[center]<=plain)return 24;
 c.exposure=0;
 Environment env;
 if(renderer.environment(&env)||!env.load(std::string("#?RGBE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n")+
     std::string("\010\050\200\203",4))||!renderer.environment(&env))return 25;
 if(!draw()||pixels[center+2]<=pixels[center]+30)return 26;
 if(!renderer.environment(nullptr)||!draw()||pixels[center]!=plain)return 27;
 for(auto& v:mesh){v.nx=-.5f;v.ny=.65f;v.nz=.5f;}
 if(!renderer.upload(mesh)||!draw()||pixels[center]==plain)return 28;
 // Same image used by both samplers. Red controls indirect lighting,
 // green multiplies roughness and blue multiplies metallic.
 c=Camera{};c.yaw=c.pitch=0;c.shadow=false;
 mesh.resize(3);
 for(auto& v:mesh){
  v.nx=v.ny=v.nz=0;
  v.surface={.5f,.5f,.5f,1,1};
  v.surface.aoMap=v.surface.mrMap=1;
 }
 Texture orm{1,1,{0,255,0,255}};
 if(renderer.upload(mesh)||!renderer.upload(mesh,{orm})||!draw())return 29;
 const auto baked=pixels[center];
 for(auto& v:mesh)v.surface.aoStrength=0;
 if(!renderer.upload(mesh,{orm})||!draw()||pixels[center]<=baked)return 30;
 const auto dielectric=pixels[center];
 orm.rgba[2]=255;
 if(!renderer.upload(mesh,{orm})||!draw()||pixels[center]==dielectric)return 31;
 const auto dull=pixels[center];
 orm.rgba[1]=32;
 if(!renderer.upload(mesh,{orm})||!draw()||pixels[center]==dull)return 32;
 std::cout<<"DX12 model passed packed occlusion, roughness and metallic channels\n";
 std::cout<<"DX12 model passed HDR, smooth normals, exposure, skin and "<<darkened<<" AO pixels\n";
 std::cout<<"DX12 model passed UV color, tangent normal, roughness and self-shadow "
          <<occluded<<" vs "<<lit<<" (lit red channel)\n";
 std::cout<<"DX12 WARP model passed depth, material, light, "<<shadows
          <<" projected shadow pixels, resize, padded rows and invalid input\n";
}
