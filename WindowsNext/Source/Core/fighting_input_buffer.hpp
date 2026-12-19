#pragma once
// MTBStudioX Pro original standalone fighting input-command buffer.
// Independent C++17 implementation; Unreal Engine is not required.
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <deque>
#include <vector>
namespace mtb::fighting {
struct InputSample { std::uint64_t buttons=0; std::uint64_t frame=0; };
struct InputStep {
 std::uint64_t required=0;
 std::uint64_t forbidden=0;
 std::uint32_t min_hold=1;
 std::uint32_t max_hold=0; // 0 = unbounded
 bool exact=false;
};
struct InputCommand {
 std::vector<InputStep> steps;
 std::uint32_t max_age=20; // frames from first matched step to newest
 std::uint32_t max_gap=10; // unmatched frames between steps
};
inline bool valid_command(const InputCommand& c) {
 if(c.steps.empty()||c.steps.size()>32||!c.max_age||!c.max_gap)return false;
 for(const auto& s:c.steps)
  if(!s.required||(s.required&s.forbidden)||!s.min_hold||
    (s.max_hold&&s.min_hold>s.max_hold))return false;
 return true;
}
class InputBuffer {
 std::deque<InputSample> history_;
 std::size_t capacity_=120;
public:
 InputBuffer()=default; // the default capacity, so arrays of buffers value-initialize
 explicit InputBuffer(std::size_t capacity):capacity_(capacity?capacity:1){}
 bool push(std::uint64_t frame,std::uint64_t buttons) {
  if(!history_.empty()&&frame<=history_.back().frame)return false;
  history_.push_back({buttons,frame});
  while(history_.size()>capacity_)history_.pop_front();
  return true;
 }
 void clear(){history_.clear();}
 std::size_t size()const{return history_.size();}
 // final_start, when given, receives the frame the matched last step began:
 // a new press of the last step gives a newer frame, holding it does not.
 // first_start receives the frame the matched first step began.
 // The newest run of each step is tried first. When the older steps cannot
 // be fitted before it, older runs are tried too, so a command done inside
 // the window is not lost because its last button was pressed again (a
 // buffered special while mashing). max_gap counts the frames with no
 // matching input between one step's last frame and the next step's first.
 bool matches(const InputCommand& command,std::uint64_t* final_start=nullptr,
   std::uint64_t* first_start=nullptr)const{
  if(!valid_command(command)||history_.empty())return false;
  const auto n=history_.size();
  // failed[step*n+i]: the steps up to `step` cannot be fitted before the
  // run starting at history_[i]. Each (step, i) is searched at most once.
  std::vector<unsigned char> failed(command.steps.size()>1?(command.steps.size()-1)*n:0,0);
  std::uint64_t last=0,first=0;
  if(!find(command,command.steps.size()-1,n,last,first,failed))return false;
  if(final_start)*final_start=last;
  if(first_start)*first_start=first;
  return true;
 }
private:
 // Fits steps[0..step] into history_[0..limit). limit==size() for the last
 // step; otherwise history_[limit] starts the run matched to steps[step+1].
 bool find(const InputCommand& command,std::size_t step,std::size_t limit,
   std::uint64_t& last_start,std::uint64_t& first_start,
   std::vector<unsigned char>& failed)const{
  const auto& need=command.steps[step];
  const auto latest=history_.back().frame;
  const bool newest=limit==history_.size();
  const std::uint64_t newer_start=newest?0:history_[limit].frame;
  const auto accepts=[&](std::uint64_t buttons){
   return (buttons&need.required)==need.required &&
     (buttons&need.forbidden)==0 &&
     (!need.exact||(buttons&~need.required)==0);
  };
  for(std::size_t end=limit;end>0;--end){
   const auto& sample=history_[end-1];
   if(latest-sample.frame>command.max_age)break;
   // Indices below limit have frames below newer_start.
   if(!newest&&newer_start-sample.frame-1>command.max_gap)break;
   if(!accepts(sample.buttons))continue;
   std::size_t s=end-1;
   while(s>0&&accepts(history_[s-1].buttons)&&history_[s].frame-history_[s-1].frame==1)--s;
   const auto start=history_[s].frame;
   const auto hold=sample.frame-start+1;
   if(hold<need.min_hold||(need.max_hold&&hold>need.max_hold)||latest-start>command.max_age)continue;
   if(newest)last_start=start;
   if(step==0){first_start=start;return true;}
   auto& memo=failed[(step-1)*history_.size()+s];
   if(memo)continue;
   if(find(command,step-1,s,last_start,first_start,failed))return true;
   memo=1;
  }
  return false;
 }
};
}
