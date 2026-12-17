#pragma once
// Whether Media Foundation (mfplat.dll and mfreadwrite.dll) is installed.
// MTBStudioX Pro.exe delay-loads both DLLs, so the application still starts
// on Windows N editions without the Media Feature Pack; every Media
// Foundation entry point (MFStartup, the source reader) must be behind this
// check, or a missing DLL becomes a crash at first use instead of a refusal.
#include <windows.h>
#include <initializer_list>

namespace mtb::media {

inline bool media_foundation_available(){
 static const bool available=[]{
  for(const wchar_t* name:{L"mfplat.dll",L"mfreadwrite.dll"})
   if(!LoadLibraryExW(name,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32))return false; // kept loaded
  return true;
 }();
 return available;
}

} // namespace mtb::media
