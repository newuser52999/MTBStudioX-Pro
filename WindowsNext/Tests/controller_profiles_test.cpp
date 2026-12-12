#include "../Source/Core/controller_profiles.hpp"
#include <sstream>
using namespace mtb::input;
int main(){
 ControllerProfiles a{},b{};a[2].provider=InputProvider::HardwareBridge;a[2].axes[0]={0,2048,4095,.1,true};a[2].mapping.attack=8;
 std::stringstream s;if(!save_profiles(s,a)||!load_profiles(s,b))return 1;
 if(b[2].provider!=a[2].provider||b[2].axes[0].center!=2048||!b[2].axes[0].inverted||b[2].mapping.attack!=8)return 2;
 std::stringstream bad("MTB_CONTROLLER_1 99");if(load_profiles(bad,b)||b[2].mapping.attack!=8)return 3;
 return 0;
}
