#pragma once
// The build version and commit CMake stamped in (MTB_BUILD_VERSION and
// MTB_BUILD_COMMIT), and the main window title that shows them, so testers
// can see and report which build they are running. Free of <windows.h>.
#include <string>

#ifndef MTB_BUILD_VERSION_TEXT
#define MTB_BUILD_VERSION_TEXT "0.0.0.0"
#endif
#ifndef MTB_BUILD_COMMIT_TEXT
#define MTB_BUILD_COMMIT_TEXT "development"
#endif

namespace mtb::app::build_info {

inline const char* version(){return MTB_BUILD_VERSION_TEXT;}
inline const char* commit(){return MTB_BUILD_COMMIT_TEXT;}

// "2026.12.14.100", or "development build" for a local 0.0.0.0 build.
inline std::wstring version_label(const char* text=MTB_BUILD_VERSION_TEXT){
 const std::string v=text?text:"";
 if(v.empty()||v=="0.0.0.0")return L"development build";
 std::wstring out;
 for(char c:v)out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)<128?c:'?'));
 return out;
}

// "MTBStudioX Pro 2026.12.14.100 - Hybrid Engine - Fighting".
inline std::wstring window_title(const std::wstring& part,const char* text=MTB_BUILD_VERSION_TEXT){
 std::wstring title=L"MTBStudioX Pro "+version_label(text);
 if(!part.empty())title+=L" - "+part;
 return title;
}

} // namespace mtb::app::build_info
