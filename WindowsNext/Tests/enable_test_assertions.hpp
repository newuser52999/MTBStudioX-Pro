#pragma once
// MSVC Release defines NDEBUG on the command line. Undo it before any
// test headers are processed, without passing contradictory compiler flags.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
