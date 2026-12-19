#include "../Source/Core/clone_video_output_validator.hpp"
#include <array>
using namespace mtb::clone;
int main(){
 const std::array<std::byte,12> mp4{{std::byte{0},std::byte{0},std::byte{0},std::byte{12},std::byte{'f'},std::byte{'t'},std::byte{'y'},std::byte{'p'},std::byte{'i'},std::byte{'s'},std::byte{'o'},std::byte{'m'}}};
 if(CloneVideoOutputValidator::validate("out.mp4",mp4)!=VideoValidationError::None)return 1;
 auto bad=mp4;bad[4]=std::byte{'x'};
 if(CloneVideoOutputValidator::validate("out.mp4",bad)!=VideoValidationError::InvalidContainer)return 2;
 if(CloneVideoOutputValidator::validate("out.mp4",std::span<const std::byte>(mp4.data(),8))!=VideoValidationError::TruncatedHeader)return 3;
 const std::array<std::byte,12> avi{{std::byte{'R'},std::byte{'I'},std::byte{'F'},std::byte{'F'},std::byte{0},std::byte{0},std::byte{0},std::byte{0},std::byte{'A'},std::byte{'V'},std::byte{'I'},std::byte{' '}}};
 if(CloneVideoOutputValidator::validate("out.avi",avi)!=VideoValidationError::None)return 4;
 if(CloneVideoOutputValidator::validate("out.avi",mp4)!=VideoValidationError::InvalidContainer)return 5;
 return 0;
}