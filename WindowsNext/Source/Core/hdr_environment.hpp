#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string_view>
#include <vector>

namespace mtb::model {
// Compact linear RGB panorama for the preview. Level 0 is 256x128,
// followed by seven progressively rougher levels, down to 2x1.
struct Environment {
 static constexpr int width=256,height=128,levels=8;
 static constexpr int floats=131070;
 std::vector<float> rgb;
 // Nine real spherical harmonic terms for the cosine-weighted hemisphere
 // integral divided by pi. Coefficients are packed as RGB triples.
 std::array<float,27> diffuse{};
 static std::array<float,27> integrate(const std::vector<float>& image){
  constexpr double pi=3.141592653589793;
  std::array<double,27> sums{};
  double total=0;
  for(int y=0;y<height;++y){
   const double theta=pi*(y+.5)/height;
   const double weight=std::sin(theta),ny=std::cos(theta);
   for(int x=0;x<width;++x){
    const double angle=2*pi*((x+.5)/width-.5);
    const double nx=weight*std::sin(angle),nz=weight*std::cos(angle);
    // Orthogonal polynomial normalization times Lambert band weights 1, 2/3, 1/4.
    const double basis[]={1,2*nx,2*ny,2*nz,3.75*nx*ny,3.75*ny*nz,3.75*nx*nz,
                          .9375*(nx*nx-ny*ny),.3125*(3*nz*nz-1)};
    const int pixel=3*(y*width+x);
    for(int i=0;i<9;++i)for(int k=0;k<3;++k)
     sums[3*i+k]+=basis[i]*weight*image[pixel+k];
    total+=weight;
   }
  }
  std::array<float,27> result{};
  for(size_t i=0;i<result.size();++i)result[i]=float(sums[i]/total);
  return result;
 }
 bool valid()const{return rgb.size()==floats;}

 // Radiance RGBE, modern channel RLE or flat pixels, standard orientation.
 // Accumulate one row at a time to bound memory even for an 8K source.
 bool load(std::string_view data){
  if(data.size()>128u*1024*1024)return false;
  auto line=[&](){
   auto end=data.find('\n');
   if(end==data.npos||end>1024){data={};return std::string_view{};}
   auto s=data.substr(0,end);data.remove_prefix(end+1);
   if(!s.empty()&&s.back()=='\r')s.remove_suffix(1);
   return s;
  };
  auto magic=line();
  if(magic!="#?RADIANCE"&&magic!="#?RGBE")return false;
  bool format=false;
  for(int i=0;;++i){
   if(i>=128)return false;
   auto tag=line();
   if(tag.empty())break;
   if(tag=="FORMAT=32-bit_rle_rgbe")format=true;
  }
  std::istringstream dimensions{std::string(line())};
  std::string yAxis,xAxis,extra;
  int h=0,w=0;
  if(!format||!(dimensions>>yAxis>>h>>xAxis>>w)||dimensions>>extra||
     yAxis!="-Y"||xAxis!="+X"||h<1||h>4096||w<1||w>8192)return false;
  std::vector<unsigned char> row(4*w);
  std::vector<float> result(width*height*3);
  std::vector<int> counts(width*height);
  result.reserve(floats);
  for(int y=0;y<h;++y){
   if(data.size()<4)return false;
   if(w>=8&&data[0]==2&&data[1]==2&&!(std::uint8_t(data[2])&128)){
    if((std::uint8_t(data[2])*256+std::uint8_t(data[3]))!=w)return false;
    data.remove_prefix(4);
    for(int channel=0;channel<4;++channel){
     for(int x=0;x<w;){
      if(data.empty())return false;
      int code=std::uint8_t(data.front());data.remove_prefix(1);
      int n=code>128?code-128:code;
      size_t payload=code>128?1:n;
      if(!n||n>w-x||payload>data.size())return false;
      for(int i=0;i<n;++i)row[4*(x+i)+channel]=std::uint8_t(data[code>128?0:i]);
      data.remove_prefix(payload);x+=n;
     }
    }
   }else{
    if(data.size()<size_t(4*w))return false;
    std::copy_n(data.begin(),4*w,row.begin());data.remove_prefix(4*w);
   }
   for(int x=0;x<w;++x){
    const auto* p=row.data()+4*x;
    const float unit=p[3]?std::ldexp(1.f,int(p[3])-136):0.f;
    // Replicate small inputs, area-average larger ones.
    for(int j=y*height/h;j<std::max(y*height/h+1,(y+1)*height/h);++j)
     for(int i=x*width/w;i<std::max(x*width/w+1,(x+1)*width/w);++i){
      int at=j*width+i;
      ++counts[at];
      for(int k=0;k<3;++k)result[3*at+k]+=std::min(65504.f,p[k]*unit);
     }
   }
  }
  for(size_t i=0;i<result.size();++i)result[i]/=counts[i/3];
  int offset=0;
  for(int cols=width;cols>2;cols/=2){
   int rows=cols/2;
   for(int y=0;y<rows;y+=2){
    // Weight by solid angle to avoid over-emphasizing the poles.
    const double a=std::sin((y+.5)*3.141592653589793/rows);
    const double b=std::sin((y+1.5)*3.141592653589793/rows);
    for(int x=0;x<cols;x+=2)for(int k=0;k<3;++k){
     int top=offset+3*(y*cols+x)+k,bottom=top+3*cols;
     result.push_back(float((a*(result[top]+result[top+3])+b*(result[bottom]+result[bottom+3]))/(2*(a+b))));
    }
   }
   offset+=3*cols*rows;
  }
  if(result.size()!=floats)return false;
  diffuse=integrate(result);
  rgb=std::move(result);
  return true;
 }
};
}
