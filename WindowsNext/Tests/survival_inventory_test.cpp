#include "../Source/Core/survival_inventory.hpp"
int main(){
 using namespace mtb::survival;
 Inventory bag(3);
 if(!bag.add(1,5,10)||bag.count(1)!=5||bag.used_slots()!=1)return 1;
 if(!bag.add(2,1,1,true)||!bag.has_key(2))return 2;
 if(!bag.add(2,2,10,false)||bag.count(2)!=3)return 3;
 if(!bag.use_key(2,true)||bag.has_key(2)||bag.count(2)!=2)return 4;
 if(!bag.remove(1,3)||bag.count(1)!=2)return 5;
 if(bag.remove(1,3)||bag.add(3,100,1))return 6;
 if(!bag.add(4,1,1)||bag.used_slots()!=3)return 7;
 if(bag.add(5,1,1)||!bag.use_key(999,false))return 8;
 return 0;
}
