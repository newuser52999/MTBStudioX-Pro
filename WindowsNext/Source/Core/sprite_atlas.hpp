#pragma once
// Original MTBStudioX Pro sprite atlas metadata; no external runtime dependency.
#include <cstddef>
#include <cstdint>
#include <vector>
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
}
