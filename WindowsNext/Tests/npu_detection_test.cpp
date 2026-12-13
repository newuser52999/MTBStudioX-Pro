#include "../Source/Core/npu_detection.hpp"
int main(){
 using mtb::NpuStatus;
 const auto status=mtb::detect_npu();
 if(static_cast<unsigned>(status)>static_cast<unsigned>(NpuStatus::Detected))return 1;
 return 0;
}
