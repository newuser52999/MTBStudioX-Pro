// Guards the regression suite itself: every *_test.cpp relies on assert(),
// and CI builds them in Release where CMake adds NDEBUG. If the build ever
// stops undefining it (keep_asserts.hpp on MSVC, -UNDEBUG elsewhere), every
// assert would silently compile out and every test would pass. This test
// fails in that case instead.
#include <cassert>
#include <cstdio>

namespace {
int evaluations=0;
[[maybe_unused]] bool count_evaluation(){ ++evaluations; return true; }
}

int main(){
#ifdef NDEBUG
 std::fprintf(stderr,"NDEBUG is defined: assert() is compiled out of the regression tests\n");
 return 1;
#else
 assert(count_evaluation());
 assert(count_evaluation() && evaluations==2);
 if(evaluations!=2){
  std::fprintf(stderr,"assert() did not evaluate its condition (%d of 2 calls)\n",evaluations);
  return 1;
 }
 std::puts("assert_enabled_test passed");
 return 0;
#endif
}
