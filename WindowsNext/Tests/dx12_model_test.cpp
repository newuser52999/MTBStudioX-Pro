#include "../Source/Core/dx12_model.hpp"
#include <iostream>
#include <string_view>
#include <limits>

// Probe the transition from a shallow skin fold to a deep shadow. Move
// the blocker along the light ray so its projected footprint stays fixed.
static int skinEdge(mtb::model::Renderer& renderer){
 using namespace mtb::model;
 Camera c;c.yaw=c.pitch=0;c.ao=false;c.skin=true;c.skinMaterial=3;
 Surface s{.7f,.32f,.23f,0,.48f};s.material=3;
 constexpr unsigned size=301;
 std::vector<unsigned char> image(size*size*4);
 std::vector<Vertex> mesh={{-.5f,-.5f,0,s},{.5f,-.5f,0,s},{0,.5f,0,s}};
 for(auto& v:mesh){v.ny=-.48f;v.nz=1;}
 auto read=[&]()->int{
  if(!renderer.upload(mesh)||!renderer.render(size,size,c,image.data(),size*4))return -1;
  return image[4*(size*size/2)];
 };
 const int bright=read();
 if(bright<1)return 47;
 int last=bright,steps=0,largest=0;
 for(int i=2;i<=14;++i){
  const float y=.01f*i,x=c.keyX*y,z=.48f*y;
  mesh.resize(3);
  mesh.insert(mesh.end(),{{x-.035f,y-.012f,z,{}},{x+.035f,y-.012f,z,{}},{x,y+.022f,z,{}}});
  const int red=read();
  if(red<0||red>last+1)return 48;
  largest=std::max(largest,last-red);
  if(red<last)++steps;
  last=red;
 }
 std::cout<<"DX12 skin shadow red="<<bright<<".."<<last<<" steps="<<steps<<" max_step="<<largest<<"\n";
 if(bright-last<6||steps<4||largest*2>bright-last)return 49;
 c.shadow=false;
 if(read()!=bright)return 50;
 return 0;
}

static int resolveAndCache(mtb::model::Renderer& renderer){
 using namespace mtb::model;
 constexpr unsigned w=512,h=384,pitch=w*2+16;
 Camera c;c.yaw=12;c.pitch=18;
 std::vector<Vertex> mesh={{-.5f,-.5f,0,{}},{.5f,-.5f,0,{}},{0,.5f,0,{}}};
 std::vector<unsigned char> full(w*h*4),resolvedPixels(pitch*(h/2),73);
 const DepthPasses all{true,true},nothing{},shadow{true,false},view{false,true};
 auto frame=[&](DepthPasses expected){
  return renderer.render(w,h,c,full.data(),w*4)&&renderer.depthPasses()==expected;
 };
 if(!renderer.upload(mesh)||!frame(all)||renderer.stagedCopies()!=2)return 51;
 c.skin=true;c.exposure=.5f;
 if(!frame(nothing)||renderer.stagedCopies())return 52;
 c.keyX=.55f;
 if(!frame(shadow))return 53;
 c.pitch-=7;
 if(!frame(view))return 54;
 c.yaw+=1;
 if(!frame(all))return 55;
 const auto bytes=renderer.readbackBytes();
 if(renderer.render(w-1,h,c,resolvedPixels.data(),pitch,true)||renderer.render(w,h,c,resolvedPixels.data(),w*2-1,true))return 56;
 auto resolve=[&]{return renderer.render(w,h,c,resolvedPixels.data(),pitch,true);};
 if(!resolve()||renderer.depthPasses()!=view||renderer.readbackBytes()*4!=bytes)return 57;
 int edges=0,ground=0;
 for(unsigned y=0;y<h/2;++y){
  if(resolvedPixels[y*pitch+2*w]!=73)return 58;
  for(unsigned x=0;x<w/2;++x){
   const unsigned at=y*pitch+4*x;
   unsigned accum[4]={};
   for(unsigned dy=0;dy<2;++dy)for(unsigned dx=0;dx<2;++dx){
    const auto i=4*((2*y+dy)*w+2*x+dx);
    for(unsigned k=0;k<3;++k)accum[k]+=full[i+k]*full[i+3];
    accum[3]+=255*full[i+3];
    if(full[i+3]>0&&full[i+3]<255)++ground;
   }
   for(unsigned k=0;k<4;++k){
    const int reference=int((accum[k]+510)/1020);
    if(std::abs(int(resolvedPixels[at+k])-reference)>1)return 59;
   }
   if(resolvedPixels[at+3]&&resolvedPixels[at+3]!=255)++edges;
  }
 }
 if(!ground||!edges||!resolve()||renderer.depthPasses()!=nothing)return 60;
 std::cout<<"DX12 resolve passed "<<w*h/4<<" pixels including "<<edges
          <<" translucent, readback bytes="<<bytes<<" -> "<<renderer.readbackBytes()<<"\n";
 return 0;
}

// Different depths and material IDs make leakage and incorrect focus observable.
static int cinematicChecks(mtb::model::Renderer& renderer){
 using namespace mtb::model;
 constexpr unsigned w=512,h=384;
 Camera c;c.yaw=c.pitch=0;c.distance=1.4f;c.shadow=c.ao=false;
 std::vector<Vertex> mesh;
 for(int side=0;side<2;++side)for(int i=0;i<32;++i){
  float x=(side?.05f:-.53f)+i*.015f,z=side?-.35f:.25f;
  float light=i%2?.85f:.015f;
  Surface s{light,light,light,0,.7f};s.material=7+side;
  Vertex a{x,-.45f,z,s},b{x+.015f,-.45f,z,s},d{x,.45f,z,s},e{x+.015f,.45f,z,s};
  mesh.insert(mesh.end(),{a,b,d,d,b,e});
 }
 std::vector<unsigned char> pixels(w*h*4);
 auto draw=[&]{return renderer.render(w,h,c,pixels.data(),w*4);};
 auto changed=[&](const auto& ref,int left,int right){
  int count=0;
  for(int y=150;y<230;++y)for(int x=left;x<right;++x){
   const unsigned k=4*(y*w+x);
   if(std::abs(int(ref[k])-pixels[k])>2)++count;
  }
  return count;
 };
 c.skin=true;c.skinMaterial=7;
 if(!renderer.upload(mesh)||!draw())return 66;
 const auto fast=pixels;
 c.scattering=.012f;
 if(!draw()||!renderer.depthPasses().camera)return 67;
 const auto diffused=pixels;
 const int skinCount=changed(fast,125,225);
 if(skinCount<1000||changed(fast,280,350))return 68;
 c.scattering=.002f;
 if(!draw()||changed(diffused,125,225)<500||renderer.depthPasses().camera)return 69;
 c.skin=false;
 if(!draw())return 70;
 const auto sharp=pixels;
 c.dof=true;c.focusOffset=-.25f;c.fStop=.7f;
 if(!draw()||changed(sharp,125,225)||changed(sharp,280,350)<1500)return 71;
 const auto wide=pixels;
 c.fStop=16;
 if(!draw()||changed(wide,280,350)<1500)return 72;
 c.fStop=.7f;c.focusOffset=.35f;
 if(!draw()||changed(sharp,280,350)||changed(sharp,125,225)<1500)return 73;
 c.skin=true;c.scattering=.008f;c.shadow=c.contact=true;
 std::vector<unsigned char> half(w*h);
 if(!renderer.render(w,h,c,half.data(),w*2,true))return 74;
 for(unsigned i=0;i<half.size();i+=4)
  if(std::max({half[i],half[i+1],half[i+2]})>half[i+3])return 75;
 c.fStop=0;
 if(draw())return 76;
 c.fStop=2;c.scattering=std::numeric_limits<float>::quiet_NaN();
 if(draw())return 77;
 c=Camera{};c.yaw=c.pitch=0;c.distance=1.4f;c.ao=false;
 // A short raised ledge near the light ray. Its projected light-space
 // shadow misses the center, but it occludes a short screen-space ray.
 mesh={{-.5f,-.5f,0,{}},{.5f,-.5f,0,{}},{0,.5f,0,{}},
       {-.07f,.02f,.036f,{}},{.03f,.02f,.036f,{}},{-.025f,.06f,.036f,{}}};
 if(!renderer.upload(mesh)||!draw())return 78;
 const unsigned center=4*(h/2*w+w/2);
 const int lit=pixels[center];
 c.contact=true;
 if(!draw()||!renderer.depthPasses().camera)return 79;
 const int contact=pixels[center];
 // The floor must show a graduated penumbra, not one constant alpha.
 unsigned floorPixels=0;
 int lowest=255,highest=0;
 for(size_t i=3;i<pixels.size();i+=4){
  if(pixels[i]==0||pixels[i]==255)continue;
  ++floorPixels;
  lowest=std::min(lowest,int(pixels[i]));
  highest=std::max(highest,int(pixels[i]));
 }
 std::cout<<"DX12 ground shadow pixels="<<floorPixels<<" opacity="<<lowest<<".."<<highest<<"\n";
 if(floorPixels<100||highest-lowest<30)return 86;
 if(contact+4>=lit)return 80;
 c.shadow=false;
 if(!draw()||pixels[center]!=lit)return 81;
 std::cout<<"DX12 cinematic checks skin_pixels="<<skinCount
          <<" isolated_material=yes near_far_focus=yes aperture=yes combined_resolve=yes contact_red="
          <<lit<<"->"<<contact<<"\n";
 return 0;
}

// A regular 256 x 256 grid exceeds the old 120,000 triangle cutoff.
// Report direct queue work separately from CPU overhead and display timing.
static int measure(mtb::model::Renderer& renderer,bool warp){
 using namespace mtb::model;
 std::vector<Vertex> grid;
 std::vector<unsigned> indices;
 constexpr unsigned side=256,w=640,h=480;
 for(unsigned y=0;y<=side;++y)for(unsigned x=0;x<=side;++x){
  const float u=float(x)/side,v=float(y)/side;
  const float z=.07f*std::sin(12*u)*std::cos(12*v);
  grid.push_back({u-.5f,v-.5f,z,{},u,v});
  if(x<side&&y<side){
   const auto a=y*(side+1)+x,b=a+side+1;
   indices.insert(indices.end(),{a,a+1,b,a+1,b+1,b});
  }
 }
 if(!renderer.upload(grid,{},indices))return 36;
 Camera camera;camera.profile=true;camera.distance=1.7f;
 std::vector<unsigned char> pixels(w*h*4);
 std::vector<double> samples;
 const int frames=warp?12:60;
 for(int i=-3;i<frames;++i){
  camera.yaw=8.f+.25f*i;
  if(!renderer.render(w,h,camera,pixels.data(),w*4)||pixels[4*((h/2)*w+w/2)+3]!=255)return 37;
  const auto ms=renderer.timings().milliseconds();
  if(i>=0&&ms>0)samples.push_back(ms);
 }
 if(int(samples.size())!=frames)return 38;
 std::sort(samples.begin(),samples.end());
 std::cout<<"DX12 model timing backend="<<(warp?"WARP":"hardware")
          <<" vertices="<<grid.size()<<" triangles="<<indices.size()/3
          <<" resolution=640x480 warmup=3 samples="<<samples.size()
          <<" queue_median_ms="<<.5*(samples[frames/2-1]+samples[frames/2])
          <<" queue_p95_ms="<<samples[(frames*95+99)/100-1]<<"\n";
 // Interleave two draws of precisely the same material edit on this queue.
 // Force both depth passes in the control, then check every byte for parity.
 std::vector<double> control,reused;
 std::vector<unsigned char> comparison(pixels.size());
 for(int i=-2;i<frames;++i){
  camera.exposure=(i%2)?.5f:0.f;
  camera.skin=i%3==0;
  for(int j=0;j<2;++j){
   const bool refresh=(i%2==0)==(j==0);
   if(refresh)renderer.invalidateDepth();
   if(!renderer.render(w,h,camera,(refresh?pixels:comparison).data(),w*4))return 61;
   if(renderer.depthPasses()!=DepthPasses{refresh,refresh}||renderer.stagedCopies())return 62;
   const auto ms=renderer.timings().milliseconds();
   if(ms<=0)return 63;
   if(i>=0)(refresh?control:reused).push_back(ms);
  }
  if(pixels!=comparison)return 64;
 }
 auto median=[&](std::vector<double>& values){
  std::sort(values.begin(),values.end());
  return .5*(values[frames/2-1]+values[frames/2]);
 };
 std::cout<<"DX12 material edit backend="<<(warp?"WARP":"hardware")<<" pairs="<<frames
          <<" forced_depth_median_ms="<<median(control)<<" reused_depth_median_ms="<<median(reused)
          <<" identical_pixels=yes\n";
 // Profile the complete chain at 720p on hardware. Keep software CI bounded.
 camera.skin=camera.contact=camera.dof=true;camera.scattering=.008f;
 const unsigned cw=warp?w:1280,ch=warp?h:720;
 pixels.resize(cw*ch*4);
 samples.clear();
 for(int i=-3;i<frames;++i){
  camera.yaw=8.f+.25f*i;
  if(!renderer.render(cw,ch,camera,pixels.data(),cw*4)||pixels[4*((ch/2)*cw+cw/2)+3]!=255)return 82;
  const auto ms=renderer.timings().milliseconds();
  if(ms<=0)return 83;
  if(i>=0)samples.push_back(ms);
 }
 const auto cinematicMedian=median(samples);
 std::cout<<"DX12 cinematic timing backend="<<(warp?"WARP":"hardware")
          <<" resolution="<<cw<<"x"<<ch<<" samples="<<samples.size()
          <<" queue_median_ms="<<cinematicMedian<<" queue_p95_ms="<<samples[(frames*95+99)/100-1]<<"\n";
 camera.profile=false;
 if(!renderer.render(w,h,camera,pixels.data(),w*4)||renderer.timings().milliseconds()!=0)return 39;
 return 0;
}

static int run(int argc,char** argv){
 using namespace mtb::model;
 Renderer renderer;
 const bool probe=argc==2&&std::string_view(argv[1])=="--probe-hardware";
 const bool hardware=probe||(argc==2&&std::string_view(argv[1])=="--hardware");
 if(argc!=1&&!hardware)return 40;
 if(hardware){
  mtb::Dx12Device adapter;
  if(!adapter.start()){
   std::cerr<<"No hardware DX12 adapter. Hardware measurement unavailable.\n";
   return probe?0:84;
  }
 }
 if(!renderer.start(!hardware)){
  std::cerr<<"Cannot initialize "<<(hardware?"hardware DX12":"WARP")<<" model renderer\n";
  return 1;
 }
 const Surface red{1,0,0,0,.65f},green{0,1,0,0,.65f};
 // Draw the nearer triangle first. Painter order would give a green center.
 std::vector<Vertex> mesh={{-.5f,-.5f,.2f,red},{.5f,-.5f,.2f,red},{0,.5f,.2f,red},
                           {-.5f,-.5f,-.2f,green},{.5f,-.5f,-.2f,green},{0,.5f,-.2f,green}};
 Camera c;c.yaw=0;
 constexpr UINT w=301,h=240;
 constexpr size_t stride=w*4+8,center=(h/2)*stride+(w/2)*4;
 std::vector<unsigned char> pixels(h*stride,73);
 auto draw=[&]{return renderer.render(w,h,c,pixels.data(),stride);};
 // Exercise the empty renderer before any fixture uploads its own geometry.
 if(draw()||renderer.upload({}))return 2;
 if(hardware){
  DXGI_ADAPTER_DESC1 info{};
  if(!renderer.adapterInfo(info)||(info.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))return 85;
  char name[512]{};
  WideCharToMultiByte(CP_UTF8,0,info.Description,-1,name,sizeof(name),nullptr,nullptr);
  std::cout<<"DX12 adapter="<<name<<" vendor="<<info.VendorId<<" device="<<info.DeviceId
           <<" dedicated_MiB="<<info.DedicatedVideoMemory/(1024*1024)<<"\n";
 }
 if(const int status=cinematicChecks(renderer))return status;
 if(const int status=skinEdge(renderer))return status;
 if(const int status=resolveAndCache(renderer))return status;
 if(hardware)return measure(renderer,false);
 if(!renderer.upload(mesh)||!draw())return 65;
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
 if(!draw()||pixels[center+2]<=pixels[center]+30||renderer.stagedCopies()!=1)return 26;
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
 // At extreme minification black/white checks should match their linear
 // average (sRGB 188), independently of the subpixel texture phase.
 for(auto& v:mesh){v.surface=white;v.surface.colorMap=1;v.u*=129;v.v*=129;}
 Texture checks{16,16,{}};
 for(unsigned i=0;i<256;++i){
  const auto b=static_cast<unsigned char>(((i/16+i)%2)*255);
  checks.rgba.insert(checks.rgba.end(),{b,b,b,255});
 }
 if(!renderer.upload(mesh,{checks})||!draw())return 41;
 const auto filtered=pixels;
 Texture gray{1,1,{188,188,188,255}};
 if(!renderer.upload(mesh,{gray})||!draw()||pixels!=filtered)return 42;
 // A steep receiver spans several depth units across the filter kernel.
 // No part of a single flat face should occlude itself.
 for(auto& v:mesh){v.surface=white;v.z=.25f*v.y;}
 c.ao=false;c.shadow=false;
 if(!renderer.upload(mesh)||!draw())return 43;
 const auto reference=pixels;
 c.shadow=true;
 if(!draw())return 44;
 int compared=0;
 for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
  const size_t i=y*stride+x*4;
  if(reference[i+3]!=255)continue;
  ++compared;
  if(pixels[i]+1<reference[i])return 45;
 }
 if(compared<1000)return 46;
 std::cout<<"DX12 model passed shadow receiver plane on "<<compared<<" pixels\n";
 std::cout<<"DX12 model passed linear-light texture minification\n";
 std::cout<<"DX12 model passed packed occlusion, roughness and metallic channels\n";
 std::cout<<"DX12 model passed HDR, smooth normals, exposure, skin and "<<darkened<<" AO pixels\n";
 std::cout<<"DX12 model passed UV color, tangent normal, roughness and self-shadow "
          <<occluded<<" vs "<<lit<<" (lit red channel)\n";
 std::cout<<"DX12 WARP model passed depth, material, light, "<<shadows
          <<" projected shadow pixels, resize, padded rows and invalid input\n";
 return measure(renderer,true);
}

int main(int argc,char** argv){
 const int status=run(argc,argv);
 if(status)std::cerr<<"DX12 model check failed with code "<<status<<"\n";
 return status;
}
