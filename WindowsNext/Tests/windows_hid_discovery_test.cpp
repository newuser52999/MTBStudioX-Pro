#include "../Source/Core/windows_hid_discovery.hpp"
int main(){
#ifdef _WIN32
 std::vector<mtb::input::HidDeviceInfo> devices;
 if(!mtb::input::discover_hid_devices(devices))return 1;
 for(const auto& d:devices)if(d.path.empty())return 2;
#endif
 return 0;
}
