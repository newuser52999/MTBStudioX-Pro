// Randomised Survival Horror inventory (survival_inventory.hpp).
// survival_inventory_test pins single cases; this runs thousands of bags of
// random capacity through random add, remove, use_key, count and has_key
// calls (ids shared between keys and ordinary items, several stack limits
// for one id, amounts at and over the limits, zero ids and amounts) and
// checks every call against a small model that only knows totals:
//  - a refused call leaves every slot exactly as it was;
//  - totals: add puts in exactly `amount`; remove takes exactly `amount`,
//    ordinary items before keys of the same id; use_key takes one key;
//  - no empty stack, no stack over its limit, no zero id;
//  - stacks stay packed: for each (id, key, limit) the bag uses exactly
//    ceil(total / limit) slots, so at most one stack of a kind is part full.
//    Before, remove() took from the first stacks it found: medkits 3/3 and
//    1/3, use one, and the bag held 2/3 and 1/3 (two slots for three) and
//    turned down a pickup that fits once packed;
//  - add succeeds exactly when the packed result fits the capacity;
//  - count saturates instead of wrapping; has_key matches the model.
#include "../Source/Core/survival_inventory.hpp"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>
#include <random>
#include <tuple>
#include <vector>

using mtb::survival::Inventory;
using mtb::survival::InventoryStack;

namespace {

[[noreturn]] void fail(const char* what,std::uint32_t seed,int step){
 std::fprintf(stderr,"survival_inventory_fuzz: %s (seed %u, step %d)\n",what,seed,step);
 std::abort();
}

using Kind=std::tuple<std::uint64_t,bool,unsigned>; // id, key, stack limit

std::map<Kind,std::uint64_t> totals(const Inventory& bag){
 std::map<Kind,std::uint64_t> out;
 for(const auto& s:bag.slots())out[{s.item_id,s.key,s.stack_limit}]+=s.count;
 return out;
}

std::uint64_t packed_slots(const std::map<Kind,std::uint64_t>& t){
 std::uint64_t n=0;
 for(const auto& [kind,total]:t)n+=(total+std::get<2>(kind)-1)/std::get<2>(kind);
 return n;
}

std::uint64_t total_of(const Inventory& bag,std::uint64_t id,int key /*-1 any, 0 no, 1 yes*/){
 std::uint64_t n=0;
 for(const auto& s:bag.slots())
  if(s.item_id==id&&(key<0||s.key==(key==1)))n+=s.count;
 return n;
}

bool same(const std::vector<InventoryStack>& a,const std::vector<InventoryStack>& b){
 if(a.size()!=b.size())return false;
 for(std::size_t i=0;i<a.size();++i)
  if(a[i].item_id!=b[i].item_id||a[i].count!=b[i].count||
     a[i].stack_limit!=b[i].stack_limit||a[i].key!=b[i].key)return false;
 return true;
}

void check_shape(const Inventory& bag,std::uint32_t seed,int step){
 if(bag.used_slots()>bag.capacity())fail("more stacks than capacity",seed,step);
 for(const auto& s:bag.slots()){
  if(!s.item_id)fail("stack with id 0",seed,step);
  if(!s.count)fail("empty stack left in the bag",seed,step);
  if(!s.stack_limit||s.count>s.stack_limit)fail("stack over its limit",seed,step);
 }
 if(packed_slots(totals(bag))!=bag.used_slots())
  fail("stacks not packed (two part-full stacks of one kind)",seed,step);
}

void run_bag(std::uint32_t seed){
 std::mt19937 rng(seed);
 const unsigned capacity=std::uniform_int_distribution<unsigned>(0,9)(rng);
 Inventory bag(capacity);
 const std::uint64_t ids[]={1,2,3,(std::numeric_limits<std::uint64_t>::max)()};
 const unsigned limits[]={1,2,3,5,99};
 auto pick_id=[&]{return rng()%25==0?std::uint64_t{0}:ids[rng()%4];};
 auto pick_amount=[&]()->unsigned{
  switch(rng()%12){
   case 0:return 0;
   case 1:return 1000000;
   case 2:return 1000001;
   case 3:return (std::numeric_limits<unsigned>::max)();
   case 4:return std::uniform_int_distribution<unsigned>(6,40)(rng);
   default:return std::uniform_int_distribution<unsigned>(1,5)(rng);
  }
 };
 const int steps=std::uniform_int_distribution<int>(20,160)(rng);
 for(int step=0;step<steps;++step){
  const auto before=bag.slots();
  const auto before_totals=totals(bag);
  const int op=static_cast<int>(rng()%10);
  if(op<4){
   const std::uint64_t id=pick_id();
   const unsigned amount=pick_amount();
   const unsigned limit=rng()%30==0?0u:limits[rng()%5];
   const bool key=rng()%3==0;
   auto expect=before_totals;
   bool fits=id&&amount&&limit&&amount<=1000000;
   if(fits){expect[{id,key,limit}]+=amount;fits=packed_slots(expect)<=capacity;}
   const bool ok=bag.add(id,amount,limit,key);
   if(ok!=fits)fail(ok?"add accepted what does not fit":"add refused what fits once packed",seed,step);
   if(ok){if(totals(bag)!=expect)fail("add changed the wrong totals",seed,step);}
   else if(!same(before,bag.slots()))fail("refused add changed the bag",seed,step);
  }else if(op<7){
   const std::uint64_t id=pick_id();
   const unsigned amount=rng()%2?pick_amount():std::uniform_int_distribution<unsigned>(1,8)(rng);
   const std::uint64_t plain=total_of(bag,id,0),keys=total_of(bag,id,1);
   const bool can=id&&amount&&plain+keys>=amount;
   const bool ok=bag.remove(id,amount);
   if(ok!=can)fail(ok?"remove took more than the bag holds":"remove refused what the bag holds",seed,step);
   if(ok){
    const std::uint64_t from_plain=amount<plain?amount:plain;
    if(total_of(bag,id,0)!=plain-from_plain)fail("remove did not take ordinary items first",seed,step);
    if(total_of(bag,id,1)!=keys-(amount-from_plain))fail("remove took the wrong number of keys",seed,step);
    for(const auto& [kind,total]:totals(bag))
     if(std::get<0>(kind)!=id&&before_totals.count(kind)&&before_totals.at(kind)!=total)
      fail("remove touched another item",seed,step);
   }else if(!same(before,bag.slots()))fail("refused remove changed the bag",seed,step);
  }else if(op<9){
   const std::uint64_t id=pick_id();
   const bool consume=rng()%4!=0;
   const std::uint64_t keys=total_of(bag,id,1),plain=total_of(bag,id,0);
   if(bag.has_key(id)!=(id&&keys>0))fail("has_key does not match the keys held",seed,step);
   const bool ok=bag.use_key(id,consume);
   if(ok!=(id&&keys>0))fail("use_key result does not match the keys held",seed,step);
   if(ok&&consume){
    if(total_of(bag,id,1)!=keys-1)fail("use_key did not take exactly one key",seed,step);
    if(total_of(bag,id,0)!=plain)fail("use_key took an ordinary item",seed,step);
   }else if(!same(before,bag.slots()))fail("use_key without consuming changed the bag",seed,step);
  }else{
   const std::uint64_t id=pick_id();
   const std::uint64_t all=total_of(bag,id,-1);
   const unsigned max=(std::numeric_limits<unsigned>::max)();
   const unsigned want=all>max?max:static_cast<unsigned>(all);
   if(bag.count(id)!=want)fail("count does not match the stacks",seed,step);
   if(!same(before,bag.slots()))fail("count changed the bag",seed,step);
  }
  check_shape(bag,seed,step);
 }
}

// The case from the Survival Horror level: six slots, medkits stack by three.
int medkit_case(){
 Inventory bag(2);
 if(!bag.add(7,3,3)||!bag.add(7,1,3))return 1;   // 3/3 and 1/3
 if(!bag.remove(7,1))return 2;                     // three medkits left
 if(bag.used_slots()!=1||bag.count(7)!=3)return 3; // before: 2/3 and 1/3
 if(!bag.add(9,1,1,true))return 4;                 // the key now fits
 // A key with the same id as ordinary items is kept when those are used up.
 Inventory shared(4);
 if(!shared.add(2,1,1,true)||!shared.add(2,2,10))return 5;
 if(!shared.remove(2,2)||!shared.has_key(2)||shared.count(2)!=1)return 6;
 return 0;
}

} // namespace

int main(){
 if(const int r=medkit_case()){std::fprintf(stderr,"survival_inventory_fuzz: medkit case %d\n",r);return r;}
 for(std::uint32_t seed=1;seed<=20000;++seed)run_bag(seed);
 // A bag stacked past the top of unsigned: count saturates, nothing wraps.
 Inventory big(8);
 for(int i=0;i<4400;++i)if(!big.add(5,1000000,1000000000)){break;}
 if(big.count(5)!=(std::numeric_limits<unsigned>::max)()){
  std::fprintf(stderr,"survival_inventory_fuzz: count did not saturate\n");return 20;
 }
 std::puts("survival_inventory_fuzz_test passed");
 return 0;
}
