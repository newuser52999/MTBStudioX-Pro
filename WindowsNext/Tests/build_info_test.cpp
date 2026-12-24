// Version label and main window title (Source/AppShell/build_info.hpp).
#include "../Source/AppShell/build_info.hpp"
#include <cassert>
using namespace mtb::app::build_info;
int main(){
 assert(version_label("2026.12.14.100")==L"2026.12.14.100");
 assert(version_label("0.0.0.0")==L"development build");
 assert(version_label("")==L"development build"&&version_label(nullptr)==L"development build");
 assert(window_title(L"Hybrid Engine - Fighting","2026.12.14.100")==L"MTBStudioX Pro 2026.12.14.100 - Hybrid Engine - Fighting");
 assert(window_title(L"Configuration Prototype","0.0.0.0")==L"MTBStudioX Pro development build - Configuration Prototype");
 assert(window_title(L"","1.2.3.4")==L"MTBStudioX Pro 1.2.3.4");
 // Defaults without CMake's definitions: a development build.
 assert(window_title(L"X")==L"MTBStudioX Pro development build - X");
 assert(std::string(version())=="0.0.0.0"&&std::string(commit())=="development");
 // Bytes outside ASCII never become stray characters in the title.
 assert(version_label("1.\xC3\xA9")==L"1.??");
 return 0;
}
