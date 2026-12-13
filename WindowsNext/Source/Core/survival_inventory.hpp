#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>
#include <utility>
#include <limits>

namespace mtb::survival {
struct InventoryStack { std::uint64_t item_id=0; unsigned count=0,stack_limit=1; bool key=false; };
class Inventory {
 std::vector<InventoryStack> slots_;
 unsigned capacity_=8;
public:
 explicit Inventory(unsigned capacity=8):capacity_(capacity){}
 unsigned capacity()const{return capacity_;}
 unsigned used_slots()const{return static_cast<unsigned>(slots_.size());}
 const std::vector<InventoryStack>& slots()const{return slots_;}
 unsigned count(std::uint64_t id)const {unsigned total=0;for(const auto& s:slots_)if(s.item_id==id){if(s.count>(std::numeric_limits<unsigned>::max)()-total)return (std::numeric_limits<unsigned>::max)();total+=s.count;}return total;}
 bool has_key(std::uint64_t id)const {for(const auto& s:slots_)if(s.item_id==id&&s.key&&s.count)return true;return false;}
 bool add(std::uint64_t id,unsigned amount,unsigned stack_limit=1,bool key=false) {
  if(!id||!amount||!stack_limit||amount>1000000)return false;
  auto next=slots_;unsigned remaining=amount;
  for(auto& stack:next)if(stack.item_id==id&&stack.key==key&&stack.stack_limit==stack_limit&&stack.count<stack_limit){
   const unsigned moved=(std::min)(remaining,stack_limit-stack.count);stack.count+=moved;remaining-=moved;if(!remaining){slots_=std::move(next);return true;}
  }
  while(remaining){if(next.size()>=capacity_)return false;const unsigned moved=(std::min)(remaining,stack_limit);next.push_back({id,moved,stack_limit,key});remaining-=moved;}
  slots_=std::move(next);return true;
 }
 bool remove(std::uint64_t id,unsigned amount) {
  if(!id||!amount||count(id)<amount)return false;
  auto next=slots_;unsigned remaining=amount;
  for(auto i=next.begin();i!=next.end()&&remaining;){if(i->item_id!=id){++i;continue;}const unsigned moved=(std::min)(remaining,i->count);i->count-=moved;remaining-=moved;if(!i->count)i=next.erase(i);else ++i;}
  slots_=std::move(next);return true;
 }
 bool use_key(std::uint64_t id,bool consume=true) {
  if(!has_key(id))return false;
  if(!consume)return true;
  auto next=slots_;
  for(auto i=next.begin();i!=next.end();++i)if(i->item_id==id&&i->key&&i->count){
   if(--i->count==0)next.erase(i);
   slots_=std::move(next);return true;
  }
  return false;
 }
};
} // namespace mtb::survival
