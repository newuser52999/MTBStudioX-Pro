#pragma once
// What MTBStudioX Pro writes when it crashes, kept free of <windows.h> so it
// can be tested anywhere. main.cpp's exception filter gathers the facts (code,
// faulting module and its load address) and writes this text beside a
// minidump in %LOCALAPPDATA%\MTBStudioX Pro\crashes.
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <algorithm>
#include <string>
#include <vector>

#ifndef MTB_BUILD_VERSION_TEXT
#define MTB_BUILD_VERSION_TEXT "0.0.0.0"
#endif
#ifndef MTB_BUILD_COMMIT_TEXT
#define MTB_BUILD_COMMIT_TEXT "development"
#endif

namespace mtb::app::crash {

struct Facts {
 std::uint32_t code=0;                 // EXCEPTION_RECORD::ExceptionCode
 std::uint64_t address=0;              // where it happened
 std::uint64_t module_base=0;          // 0 when the address is in no module
 std::string module;                   // file name only, e.g. "MTBStudioX Pro.exe"
 std::uint64_t access_address=0;       // for access violations: the address touched
 int access_kind=-1;                   // 0 read, 1 write, 8 execute, -1 unknown
 std::uint32_t thread_id=0;
 // UTC time
 int year=0,month=0,day=0,hour=0,minute=0,second=0;
};

inline const char* code_name(std::uint32_t code){
 switch(code){
  case 0xC0000005u:return "access violation";
  case 0xC00000FDu:return "stack overflow";
  case 0xC0000094u:return "integer divide by zero";
  case 0xC000008Eu:return "floating-point divide by zero";
  case 0xC000001Du:return "illegal instruction";
  case 0xC0000409u:return "stack buffer overrun (fast fail)";
  case 0xC0000374u:return "heap corruption";
  case 0xE06D7363u:return "unhandled C++ exception";
  case 0x80000003u:return "breakpoint";
  default:return "unknown exception";
 }
}

inline std::string hex(std::uint64_t value,int digits=0){
 char text[32];
 if(digits>0)std::snprintf(text,sizeof text,"0x%0*llX",digits,static_cast<unsigned long long>(value));
 else std::snprintf(text,sizeof text,"0x%llX",static_cast<unsigned long long>(value));
 return text;
}

// File name stem shared by the report and the dump, e.g.
// "crash-20261214-014233-2026.12.14.99". Only characters safe in Windows
// file names; anything else in the version becomes '_'.
inline std::string file_stem(const Facts& f,const char* version=MTB_BUILD_VERSION_TEXT){
 char time[32];
 std::snprintf(time,sizeof time,"%04d%02d%02d-%02d%02d%02d",f.year,f.month,f.day,f.hour,f.minute,f.second);
 std::string v=version?version:"";
 for(char& c:v)if(!((c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z')||c=='.'||c=='-'))c='_';
 if(v.empty())v="unknown";
 return "crash-"+std::string(time)+"-"+v;
}

// The text report. "module+offset" is what a developer looks up against the
// PDB of the same build version.
inline std::string report(const Facts& f,const char* version=MTB_BUILD_VERSION_TEXT,
                          const char* commit=MTB_BUILD_COMMIT_TEXT){
 std::string out="MTBStudioX Pro crash report\n";
 out+="Version: "+std::string(version?version:"unknown")+"\n";
 out+="Commit: "+std::string(commit?commit:"unknown")+"\n";
 char time[48];
 std::snprintf(time,sizeof time,"%04d-%02d-%02d %02d:%02d:%02d UTC",f.year,f.month,f.day,f.hour,f.minute,f.second);
 out+="Time: "+std::string(time)+"\n";
 out+="Exception: "+hex(f.code,8)+" ("+code_name(f.code)+")\n";
 if(f.module_base&&f.address>=f.module_base&&!f.module.empty())
  out+="Location: "+f.module+"+"+hex(f.address-f.module_base)+"\n";
 else
  out+="Location: "+hex(f.address,16)+" (not inside a loaded module)\n";
 if(f.code==0xC0000005u&&f.access_kind>=0){
  const char* kind=f.access_kind==0?"reading":f.access_kind==1?"writing":f.access_kind==8?"executing":"touching";
  out+="Access: "+std::string(kind)+" "+hex(f.access_address,16)+"\n";
 }
 if(f.thread_id)out+="Thread: "+std::to_string(f.thread_id)+"\n";
 out+="\nPlease send this file and the .dmp file with the same name to the\n";
 out+="MTBStudioX Pro developers, with what you were doing when it closed.\n";
 return out;
}

// "--crash-self-test" on the command line makes the app crash on purpose,
// right after the crash handler is installed and before any window opens, so
// CI (and a tester) can check that the report and the minidump really appear.
// The flag must be a whole argument: "--crash-self-test2", "x--crash-self-test"
// or the text inside a longer quoted argument do not count. Quotes around the
// argument itself are allowed. A null or empty command line is a normal start.
inline constexpr const wchar_t* self_test_flag=L"--crash-self-test";

// True when `flag` is one whole argument of the command line (see above).
inline bool has_flag(const wchar_t* command_line,const wchar_t* flag_text){
 if(!command_line||!flag_text||!*flag_text)return false;
 const std::wstring flag=flag_text;
 const wchar_t* p=command_line;
 for(;;){
  while(*p==L' '||*p==L'\t'||*p==L'\r'||*p==L'\n')++p;
  if(!*p)return false;
  std::wstring argument;
  bool quoted=false;
  for(;*p;++p){
   if(*p==L'"'){quoted=!quoted;continue;}
   if(!quoted&&(*p==L' '||*p==L'\t'||*p==L'\r'||*p==L'\n'))break;
   argument+=*p;
  }
  if(argument==flag)return true;
 }
}
inline bool wants_self_test(const wchar_t* command_line){return has_flag(command_line,self_test_flag);}

// Which crash files to delete so only the newest `keep` crashes remain.
// `names` are file names in the crashes folder; only "crash-<14 digits>-..."
// .txt/.dmp files count, grouped by stem (report and dump go together), and
// the time in the name orders them, so the folder's other files are left
// alone. Returns the names to delete.
inline std::vector<std::string> crash_files_to_prune(const std::vector<std::string>& names,std::size_t keep){
 auto stem_of=[](const std::string& n)->std::string{
  if(n.size()<6+15+4||n.compare(0,6,"crash-")!=0)return {};
  for(std::size_t i=6;i<6+15;++i){
   const char c=n[i];
   if(i==6+8){if(c!='-')return {};}
   else if(c<'0'||c>'9')return {};
  }
  const auto dot=n.rfind('.');
  if(dot==std::string::npos)return {};
  const std::string ext=n.substr(dot);
  if(ext!=".txt"&&ext!=".dmp")return {};
  return n.substr(0,dot);
 };
 std::vector<std::string> stems;
 for(const auto& n:names){const auto s=stem_of(n);if(!s.empty())stems.push_back(s);}
 std::sort(stems.begin(),stems.end());
 stems.erase(std::unique(stems.begin(),stems.end()),stems.end());
 std::vector<std::string> out;
 if(stems.size()<=keep)return out;
 const std::size_t drop=stems.size()-keep;   // oldest first, by the time in the name
 for(const auto& n:names){
  const auto s=stem_of(n);
  if(s.empty())continue;
  if(std::lower_bound(stems.begin(),stems.begin()+drop,s)!=stems.begin()+drop&&
     *std::lower_bound(stems.begin(),stems.begin()+drop,s)==s)out.push_back(n);
 }
 return out;
}

} // namespace mtb::app::crash
