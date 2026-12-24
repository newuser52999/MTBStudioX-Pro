// Every child control of the main window needs its own command id. Two
// controls with the same id send the same WM_COMMAND, so whichever handler
// comes first in main.cpp's window procedure wins and the other button does
// nothing (7cf3c28 fixed eight such pairs; ed12fb5 gave Play kept voice the
// Stage view button's 315). This reads main.cpp and fails on any id given to
// two controls of the main window (parent `w`).
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#ifndef MTB_MAIN_CPP
#define MTB_MAIN_CPP "../Source/AppShell/main.cpp"
#endif

// The ids in `,w,reinterpret_cast<HMENU>(N)`, with the line each sits on.
static std::multimap<long,int> control_ids(const std::string& source){
 static const std::string marker=",w,reinterpret_cast<HMENU>(";
 std::multimap<long,int> ids;
 std::size_t at=0;
 while((at=source.find(marker,at))!=std::string::npos){
  at+=marker.size();
  std::size_t end=at;
  while(end<source.size()&&source[end]>='0'&&source[end]<='9')++end;
  if(end==at||end>=source.size()||source[end]!=')')continue;   // not a literal id
  const int line=1+static_cast<int>(std::count(source.begin(),source.begin()+static_cast<std::ptrdiff_t>(at),'\n'));
  ids.emplace(std::stol(source.substr(at,end-at)),line);
 }
 return ids;
}
static std::vector<long> duplicates(const std::multimap<long,int>& ids,bool print){
 std::vector<long> out;
 for(auto it=ids.begin();it!=ids.end();it=ids.upper_bound(it->first)){
  if(ids.count(it->first)<2)continue;
  out.push_back(it->first);
  if(print){
   std::fprintf(stderr,"control id %ld is used on lines",it->first);
   const auto range=ids.equal_range(it->first);
   for(auto x=range.first;x!=range.second;++x)std::fprintf(stderr," %d",x->second);
   std::fprintf(stderr," of main.cpp\n");
  }
 }
 return out;
}

int main(int argc,char** argv){
 // The scanner itself: literal ids only, other parents ignored, lines counted.
 {
  const std::string sample=
   "CreateWindowW(L\"BUTTON\",L\"A\",0,0,0,1,1,w,reinterpret_cast<HMENU>(315),nullptr,nullptr);\n"
   "CreateWindowW(L\"BUTTON\",L\"B\",0,0,0,1,1,dialog,reinterpret_cast<HMENU>(315),nullptr,nullptr);\n"
   "CreateWindowW(L\"BUTTON\",L\"C\",0,0,0,1,1,w,reinterpret_cast<HMENU>(id),nullptr,nullptr);\n"
   "CreateWindowW(L\"BUTTON\",L\"D\",0,0,0,1,1,w,reinterpret_cast<HMENU>(317),nullptr,nullptr);\n";
  const auto ids=control_ids(sample);
  assert(ids.size()==2&&ids.count(315)==1&&ids.count(317)==1);
  assert(ids.find(317)->second==4);
  assert(duplicates(ids,false).empty());
  const auto clash=control_ids(sample+"CreateWindowW(L\"BUTTON\",L\"E\",0,0,0,1,1,w,reinterpret_cast<HMENU>(315),nullptr,nullptr);\r\n");
  assert(duplicates(clash,false)==std::vector<long>{315});
 }
 const char* path=argc>1?argv[1]:MTB_MAIN_CPP;
 std::ifstream in(path,std::ios::binary);
 if(!in){std::fprintf(stderr,"cannot read %s\n",path);return 1;}
 std::ostringstream text;text<<in.rdbuf();
 const auto ids=control_ids(text.str());
 // The main window has over a hundred controls; finding few means the pattern
 // no longer matches how main.cpp creates them.
 if(ids.size()<100){std::fprintf(stderr,"only %zu control ids found in %s\n",ids.size(),path);return 1;}
 if(!duplicates(ids,true).empty())return 1;
 std::printf("%zu main window control ids, all different\n",ids.size());
 return 0;
}
