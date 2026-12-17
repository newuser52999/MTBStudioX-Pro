// Keeping only the newest crash reports (crash::crash_files_to_prune).
#include "../Source/AppShell/crash_report.hpp"
#include <algorithm>
#include <cassert>
#include <string>
#include <vector>
using mtb::app::crash::crash_files_to_prune;
static bool has(const std::vector<std::string>& v,const std::string& s){return std::find(v.begin(),v.end(),s)!=v.end();}
int main(){
 std::vector<std::string> names;
 for(int day=10;day<=14;++day){
  const std::string stem="crash-202612"+std::to_string(day)+"-010203-2026.12."+std::to_string(day)+".1";
  names.push_back(stem+".txt");names.push_back(stem+".dmp");
 }
 names.push_back("notes.txt");                       // not a crash file
 names.push_back("crash-garbage.txt");               // wrong shape
 names.push_back("crash-20261201-000000-x.log");     // wrong extension
 // Keep 3 of 5: the two oldest pairs go, both files of each.
 auto out=crash_files_to_prune(names,3);
 assert(out.size()==4);
 assert(has(out,"crash-20261210-010203-2026.12.10.1.txt")&&has(out,"crash-20261210-010203-2026.12.10.1.dmp"));
 assert(has(out,"crash-20261211-010203-2026.12.11.1.dmp"));
 assert(!has(out,"crash-20261212-010203-2026.12.12.1.txt")&&!has(out,"notes.txt")&&!has(out,"crash-garbage.txt"));
 // Few enough: nothing to delete. A lone report without its dump still counts.
 assert(crash_files_to_prune(names,5).empty()&&crash_files_to_prune(names,20).empty());
 assert(crash_files_to_prune({"crash-20261210-010203-a.txt","crash-20261211-010203-b.dmp"},1)==std::vector<std::string>{"crash-20261210-010203-a.txt"});
 assert(crash_files_to_prune({},0).empty());
 // Keep 0 removes every crash file, still nothing else.
 out=crash_files_to_prune(names,0);
 assert(out.size()==10&&!has(out,"notes.txt"));
 // Names written by file_stem() are recognised.
 mtb::app::crash::Facts f;f.year=2026;f.month=12;f.day=14;f.hour=3;f.minute=4;f.second=5;
 const auto stem=mtb::app::crash::file_stem(f,"2026.12.14.109");
 assert(crash_files_to_prune({stem+".txt",stem+".dmp"},0).size()==2);
 return 0;
}
