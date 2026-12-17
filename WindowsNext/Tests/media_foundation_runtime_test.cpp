// media_foundation_available() (Source/Core/media_foundation_runtime.hpp).
// Windows only: the CI runner has Media Foundation (the video tests use it),
// so the check must say so, keep the DLLs loaded and give the same answer twice.
#ifdef _WIN32
#include "../Source/Core/media_foundation_runtime.hpp"
#include <cassert>
int main(){
 assert(mtb::media::media_foundation_available());
 assert(GetModuleHandleW(L"mfplat.dll")!=nullptr);
 assert(GetModuleHandleW(L"mfreadwrite.dll")!=nullptr);
 assert(mtb::media::media_foundation_available());
 return 0;
}
#else
int main(){return 0;}
#endif
