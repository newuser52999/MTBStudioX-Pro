#pragma once
#include <algorithm>
#include <cstddef>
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
 // Takes ordinary items before keys of the same id, and part-full stacks
 // before full ones (smallest first), so each kind keeps at most one part-full
 // stack. Before, it took from the first stacks found: medkits 3/3 and 1/3,
 // use one, and the bag held 2/3 and 1/3, using two slots for three medkits
 // and turning down a pickup that fits.
 bool remove(std::uint64_t id,unsigned amount) {
  if(!id||!amount||count(id)<amount)return false;
  auto next=slots_;
  std::vector<std::size_t> order;
  for(std::size_t i=0;i<next.size();++i)if(next[i].item_id==id&&next[i].count)order.push_back(i);
  std::stable_sort(order.begin(),order.end(),[&next](std::size_t a,std::size_t b){
   const auto& x=next[a];const auto& y=next[b];
   const bool xf=x.count>=x.stack_limit,yf=y.count>=y.stack_limit;
   if(x.key!=y.key)return !x.key;
   if(xf!=yf)return !xf;
   return x.count<y.count;
  });
  unsigned remaining=amount;
  for(auto i:order){if(!remaining)break;const unsigned moved=(std::min)(remaining,next[i].count);next[i].count-=moved;remaining-=moved;}
  next.erase(std::remove_if(next.begin(),next.end(),[](const InventoryStack& s){return !s.count;}),next.end());
  slots_=std::move(next);return true;
 }
 // Uses one key, from the smallest key stack so key stacks stay packed too.
 bool use_key(std::uint64_t id,bool consume=true) {
  if(!has_key(id))return false;
  if(!consume)return true;
  auto next=slots_;auto best=next.end();
  for(auto i=next.begin();i!=next.end();++i)
   if(i->item_id==id&&i->key&&i->count&&(best==next.end()||i->count<best->count))best=i;
  if(best==next.end())return false;
  if(--best->count==0)next.erase(best);
  slots_=std::move(next);return true;
 }
};
} // namespace mtb::survival
