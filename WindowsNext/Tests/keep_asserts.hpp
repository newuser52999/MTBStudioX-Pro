// Force-included into every regression test (MSVC /FI) so assert() stays
// active in Release builds. Passing /UNDEBUG after CMake's /DNDEBUG did the
// same job but made MSVC print warning D9025 once per test. No include guard
// or #pragma once: this must run first in every translation unit.
#ifdef NDEBUG
#undef NDEBUG
#endif
