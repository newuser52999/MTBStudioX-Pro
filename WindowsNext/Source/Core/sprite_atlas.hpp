#pragma once
// Original MTBStudioX Pro sprite atlas metadata; no external runtime dependency.
#include <cstddef>
#include <cstdint>
#include <vector>
#include <utility>
namespace mtb::sprites {
struct Frame {
 std::uint32_t x=0,y=0,width=0,height=0;
 std::uint32_t duration_ms=0;
 unsigned facing=0;
};
struct Atlas {
 std::uint32_t width=0,height=0;
 unsigned facings=1;
 std::vector<Frame> frames;
 bool valid()const{
  if(!width||!height||width>16384||height>16384)return false;
  if(facings!=1&&facings!=4&&facings!=8)return false;
  if(frames.empty()||frames.size()>16384)return false;
  for(const auto& f:frames){
   if(!f.width||!f.height||!f.duration_ms||f.facing>=facings||
      f.x>=width||f.y>=height||f.width>width-f.x||f.height>height-f.y)return false;
  }
  return true;
 }
 std::size_t frame_for(unsigned facing,std::uint64_t time_ms)const{
  if(!valid()||facing>=facings)return frames.size();
  std::uint64_t cycle=0;
  for(const auto& f:frames)if(f.facing==facing)cycle+=f.duration_ms;
  if(!cycle)return frames.size();
  const auto t=time_ms%cycle;
  std::uint64_t elapsed=0;
  for(std::size_t i=0;i<frames.size();++i)if(frames[i].facing==facing){
   elapsed+=frames[i].duration_ms;
   if(t<elapsed)return i;
  }
  return frames.size();
 }
};
// Uniform sprite sheet, row-major frames, single facing.
inline bool grid_atlas(std::uint32_t width,std::uint32_t height,unsigned columns,unsigned rows,std::uint32_t duration,Atlas& output){
 if(!width||!height||width>16384||height>16384||!columns||!rows||columns>width||rows>height||width%columns||height%rows||!duration||std::uint64_t(columns)*rows>16384)return false;
 Atlas next{width,height,1,{}};const auto w=width/columns,h=height/rows;
 for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<columns;++x)next.frames.push_back({x*w,y*h,w,h,duration,0});
 if(!next.valid())return false;
 output=std::move(next);
 return true;
}
// Each facing occupies an equal contiguous block of rows.
inline bool directional_grid_atlas(std::uint32_t width,std::uint32_t height,unsigned columns,unsigned rows,std::uint32_t duration,unsigned facings,Atlas& output){
 if((facings!=1&&facings!=4&&facings!=8)||!rows||rows%facings)return false;
 Atlas next;if(!grid_atlas(width,height,columns,rows,duration,next))return false;
 next.facings=facings;const auto per=next.frames.size()/facings;
 for(std::size_t i=0;i<next.frames.size();++i)next.frames[i].facing=static_cast<unsigned>(i/per);
 if(!next.valid())return false;
 output=std::move(next);
 return true;
}
}
