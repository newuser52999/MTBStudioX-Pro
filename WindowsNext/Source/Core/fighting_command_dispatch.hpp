#pragma once
#include "fighting_input_buffer.hpp"
#include <algorithm>
namespace mtb::fighting {
struct CommandAction { std::uint64_t id=0; int priority=0; InputCommand command; };
class CommandDispatch {
 InputBuffer buffer_;
 std::vector<CommandAction> actions_;
 // Per action: the start frame of the last step that already fired (or was
 // passed over for a higher priority action). The action fires again only
 // for a sequence whose first step began after that, so holding a button
 // fires once, every fresh press fires again even while the earlier press is
 // still inside the command's max_age window, and a motion command needs the
 // whole motion again rather than only its last button.
 std::vector<std::uint64_t> fired_start_;
 std::vector<bool> fired_;
public:
 bool add(CommandAction action){
  if(!action.id||!valid_command(action.command)||actions_.size()>=256)return false;
  for(const auto& a:actions_)if(a.id==action.id)return false;
  actions_.push_back(std::move(action));fired_start_.push_back(0);fired_.push_back(false);return true;
 }
 void clear(){buffer_.clear();std::fill(fired_.begin(),fired_.end(),false);}
 bool tick(std::uint64_t frame,std::uint64_t buttons,std::uint64_t& action){
  action=0;if(!buffer_.push(frame,buttons))return false;
  std::size_t best=actions_.size();
  for(std::size_t i=0;i<actions_.size();++i){
   std::uint64_t start=0,first=0;
   if(!buffer_.matches(actions_[i].command,&start,&first))continue;
   if(fired_[i]&&first<=fired_start_[i])continue;
   if(best==actions_.size()||actions_[i].priority>actions_[best].priority)best=i;
   fired_[i]=true;fired_start_[i]=start;
  }
  if(best!=actions_.size())action=actions_[best].id;
  return true;
 }
};
}
