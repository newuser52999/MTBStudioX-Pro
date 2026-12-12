#pragma once
#include "fighting_input_buffer.hpp"
#include <algorithm>
namespace mtb::fighting {
struct CommandAction { std::uint64_t id=0; int priority=0; InputCommand command; };
class CommandDispatch {
 InputBuffer buffer_;
 std::vector<CommandAction> actions_;
 std::vector<bool> latched_;
public:
 bool add(CommandAction action){
  if(!action.id||!valid_command(action.command)||actions_.size()>=256)return false;
  for(const auto& a:actions_)if(a.id==action.id)return false;
  actions_.push_back(std::move(action));latched_.push_back(false);return true;
 }
 void clear(){buffer_.clear();std::fill(latched_.begin(),latched_.end(),false);}
 bool tick(std::uint64_t frame,std::uint64_t buttons,std::uint64_t& action){
  action=0;if(!buffer_.push(frame,buttons))return false;
  std::size_t best=actions_.size();
  for(std::size_t i=0;i<actions_.size();++i){
   const bool match=buffer_.matches(actions_[i].command);
   if(match&&!latched_[i]&&(best==actions_.size()||actions_[i].priority>actions_[best].priority))best=i;
   latched_[i]=match;
  }
  if(best!=actions_.size())action=actions_[best].id;
  return true;
 }
};
}
