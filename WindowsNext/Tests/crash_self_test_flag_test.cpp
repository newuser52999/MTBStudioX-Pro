// The --crash-self-test command-line flag (Source/AppShell/crash_report.hpp).
// main.cpp crashes on purpose when it is set, so a false positive would crash
// a tester's normal start: only the exact whole argument may count.
#include "../Source/AppShell/crash_report.hpp"
#include <cassert>
using mtb::app::crash::wants_self_test;
int main(){
 // Normal starts.
 assert(!wants_self_test(nullptr));
 assert(!wants_self_test(L""));
 assert(!wants_self_test(L"   \t "));
 assert(!wants_self_test(L"C:\\Projects\\demo.mtbproj"));
 // The flag alone, with spaces, among other arguments, quoted.
 assert(wants_self_test(L"--crash-self-test"));
 assert(wants_self_test(L"  --crash-self-test  "));
 assert(wants_self_test(L"--verbose --crash-self-test"));
 assert(wants_self_test(L"--crash-self-test --verbose"));
 assert(wants_self_test(L"\t--crash-self-test\r\n"));
 assert(wants_self_test(L"\"--crash-self-test\""));
 assert(wants_self_test(L"\"C:\\My Projects\\a.mtbproj\" --crash-self-test"));
 // Near misses never crash.
 assert(!wants_self_test(L"--crash-self-test2"));
 assert(!wants_self_test(L"x--crash-self-test"));
 assert(!wants_self_test(L"--crash-self"));
 assert(!wants_self_test(L"--CRASH-SELF-TEST"));
 assert(!wants_self_test(L"-crash-self-test"));
 assert(!wants_self_test(L"/crash-self-test"));
 assert(!wants_self_test(L"--crash-self-test=1"));
 // Inside a quoted path or a longer quoted argument it is just text.
 assert(!wants_self_test(L"\"C:\\x --crash-self-test\""));
 assert(!wants_self_test(L"\"a --crash-self-test b\""));
 assert(!wants_self_test(L"\"--crash-self-test \""));
 // An unclosed quote swallows the rest of the line as one argument.
 assert(!wants_self_test(L"\"C:\\x --crash-self-test"));
 // The flag name itself is what CI passes.
 assert(std::wstring(mtb::app::crash::self_test_flag)==L"--crash-self-test");
 return 0;
}
