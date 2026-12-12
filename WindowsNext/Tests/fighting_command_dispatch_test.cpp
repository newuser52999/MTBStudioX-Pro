#include "../Source/Core/fighting_command_dispatch.hpp"
using namespace mtb::fighting;
int main(){
 CommandDispatch d;InputCommand c{{{1,0,1,0,true}},3,2};
 if(!d.add({1,0,c})||!d.add({2,10,c})||d.add({2,20,c}))return 1;
 std::uint64_t a=0;
 if(!d.tick(0,1,a)||a!=2)return 2;
 if(!d.tick(1,1,a)||a)return 3;
 if(!d.tick(2,0,a)||a)return 4;
 if(!d.tick(6,0,a)||a)return 5;
 if(!d.tick(7,1,a)||a!=2)return 6;
 d.clear();if(!d.tick(0,1,a)||a!=2)return 7;
 return 0;
}
