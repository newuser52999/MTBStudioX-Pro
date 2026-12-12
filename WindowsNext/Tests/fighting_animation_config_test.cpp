#include "../Source/Core/fighting_animation_config.hpp"
#include <sstream>
int main(){using namespace mtb::fighting;AnimationConfig a{},b{};a[1][3]={4,6};std::stringstream s;if(!save_animation_config(s,a)||!load_animation_config(s,b)||b[1][3].first!=4||b[1][3].count!=6)return 1;std::istringstream bad("MTB_FIGHTER_ANIM_1 0 0");if(load_animation_config(bad,b)||b[1][3].count!=6)return 2;return 0;}
