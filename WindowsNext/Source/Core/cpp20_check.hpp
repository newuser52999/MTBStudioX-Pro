#pragma once
// Fails the build if this translation unit is not compiled as C++20 or
// newer (MSVC reports the real standard in _MSVC_LANG, not __cplusplus).
#if defined(_MSVC_LANG)
static_assert(_MSVC_LANG>=202002L,"MTBStudioX must be compiled as C++20 (see WindowsNext/docs/CPP20.md)");
#else
static_assert(__cplusplus>=202002L,"MTBStudioX must be compiled as C++20 (see WindowsNext/docs/CPP20.md)");
#endif
