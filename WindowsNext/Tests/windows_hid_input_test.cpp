#include "../Source/Core/windows_hid_input.hpp"
int main(){
#ifdef _WIN32
 mtb::input::HardwareSession session;mtb::input::HardwareBridge bridge;
 std::array<mtb::input::AxisCalibration,4> calibration{};
 if(mtb::input::receive_custom_raw_input(nullptr,nullptr,session,bridge,calibration,0))return 1;
#endif
 return 0;
}
