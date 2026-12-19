#include "../Source/Core/npu_detection.hpp"
#include <cassert>
#include <cstdio>
// The shell's NPU status must agree with the full detection and never claim
// an NPU that Windows did not report.
int main(){
 using mtb::NpuStatus;
 const auto status=mtb::detect_npu();
 std::string note;
 const auto full=mtb::system::detect_npu(&note);
 assert(static_cast<unsigned>(status)==static_cast<unsigned>(full));
 if(status!=NpuStatus::Detected)assert(!note.empty());   // always explains why
 const auto caps=mtb::system::to_capabilities(mtb::system::detect_system());
 assert(caps.npu==(status==NpuStatus::Detected));
 std::printf("NPU: %s %s\n",mtb::system::detection_name(full),note.c_str());
 return 0;
}
