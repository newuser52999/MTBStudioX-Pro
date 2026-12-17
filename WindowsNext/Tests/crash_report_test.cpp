// Crash report text and file names (Source/AppShell/crash_report.hpp).
#include "../Source/AppShell/crash_report.hpp"
#include <cassert>
#include <string>
using namespace mtb::app::crash;
static bool has(const std::string& s,const char* part){return s.find(part)!=std::string::npos;}
int main(){
 Facts f;
 f.code=0xC0000005u;f.module="MTBStudioX Pro.exe";f.module_base=0x7FF600000000ull;f.address=0x7FF600012A40ull;
 f.access_kind=1;f.access_address=0x10;f.thread_id=4242;
 f.year=2026;f.month=12;f.day=14;f.hour=1;f.minute=42;f.second=33;
 const auto text=report(f,"2026.12.14.99","08af33aefd8bf21fe56ef7bfd2d2964ea2b8c464");
 assert(has(text,"Version: 2026.12.14.99\n"));
 assert(has(text,"Commit: 08af33aefd8bf21fe56ef7bfd2d2964ea2b8c464\n"));
 assert(has(text,"Time: 2026-12-14 01:42:33 UTC\n"));
 assert(has(text,"Exception: 0xC0000005 (access violation)\n"));
 assert(has(text,"Location: MTBStudioX Pro.exe+0x12A40\n"));      // module + offset, not a raw address
 assert(has(text,"Access: writing 0x0000000000000010\n"));
 assert(has(text,"Thread: 4242\n"));
 // An address outside any module is shown raw and says so.
 Facts lost=f;lost.module_base=0;lost.module.clear();lost.code=0xC0000409u;
 const auto t2=report(lost,"1.2.3.4","abc");
 assert(has(t2,"(not inside a loaded module)")&&has(t2,"stack buffer overrun")&&!has(t2,"Access:"));
 // A base above the address is not used for an offset.
 Facts odd=f;odd.module_base=f.address+1;
 assert(has(report(odd),"(not inside a loaded module)"));
 assert(std::string(code_name(0xE06D7363u))=="unhandled C++ exception");
 assert(std::string(code_name(0x12345678u))=="unknown exception");
 // Defaults when the build did not set a version.
 assert(has(report(f),"Version: 0.0.0.0\n")&&has(report(f),"Commit: development\n"));
 // File names: sortable time, version, and nothing Windows refuses.
 assert(file_stem(f,"2026.12.14.99")=="crash-20261214-014233-2026.12.14.99");
 assert(file_stem(f,"a/b:c*?")=="crash-20261214-014233-a_b_c__");
 assert(file_stem(f,"")=="crash-20261214-014233-unknown");
 assert(file_stem(f,nullptr)=="crash-20261214-014233-unknown");
 return 0;
}
