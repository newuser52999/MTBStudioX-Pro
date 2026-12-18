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
 bool matches(const InputCommand& command,std::uint64_t* final_start=nullptr,
   std::uint64_t* first_start=nullptr)const{
  if(!valid_command(command)||history_.empty())return false;
  std::uint64_t last_step_start=0;
  const auto latest=history_.back().frame;
  std::size_t search_end=history_.size();
  std::uint64_t newer_start=0;
  bool have_newer=false;
  // Match newest sequence step first; allow a partial window before the latest sample.
  for(std::size_t step=command.steps.size();step>0;--step){
   const auto& need=command.steps[step-1];
   bool found=false;
   for(std::size_t end=search_end;end>0;--end){
    const auto last=end-1;
    const auto& sample=history_[last];
    if(latest-sample.frame>command.max_age)break;
    if(have_newer&&newer_start>sample.frame&&newer_start-sample.frame>command.max_gap)break;
    const auto allowed=need.required;
    const auto accepts=[&](std::uint64_t buttons){
     return (buttons&need.required)==need.required &&
       (buttons&need.forbidden)==0 &&
       (!need.exact||(buttons&~allowed)==0);
    };
    if(!accepts(sample.buttons))continue;
    if(have_newer&&newer_start<=sample.frame)continue;
    std::uint64_t start=sample.frame;
    for(std::size_t first=last+1;first>0;--first){
     const auto& prior=history_[first-1];
     if(!accepts(prior.buttons)||sample.frame-prior.frame!=last-(first-1))break;
     start=prior.frame;
    }
    const auto hold=sample.frame-start+1;
    if(hold<need.min_hold||(need.max_hold&&hold>need.max_hold)||latest-start>command.max_age)continue;
    if(!have_newer)last_step_start=start;
    newer_start=start;have_newer=true;
    search_end=last+1;
    found=true;break;
   }
   if(!found)return false;
  }
  if(final_start)*final_start=last_step_start;
  if(first_start)*first_start=newer_start;
  return true;
 }
};
}
