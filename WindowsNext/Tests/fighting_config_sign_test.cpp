// Fighter roster and animation settings refuse numbers with a sign. A plain
// `>> unsigned` read "-80" as a frame time of 4294967216 ms (the fighter froze
// on its first frame) and "-4294967295" as 1, so a hand-edited file loaded a
// different, valid-looking value instead of being refused.
#include "../Source/Core/fighting_roster_config.hpp"
#include "../Source/Core/fighting_animation_config.hpp"
#include <cstdio>
#include <random>
#include <sstream>
#include <string>

using namespace mtb::fighting;

static int failures=0;
static void check(bool ok,int id){if(!ok){std::fprintf(stderr,"fighting_config_sign_test: check %d failed\n",id);++failures;}}

static bool same(const RosterConfig& a,const RosterConfig& b){
 for(int t=0;t<2;++t)for(int s=0;s<6;++s){const auto& x=a[t][s];const auto& y=b[t][s];
  if(x.path!=y.path||x.columns!=y.columns||x.rows!=y.rows||x.duration!=y.duration||x.facings!=y.facings)return false;}
 return true;
}
static bool same(const AnimationConfig& a,const AnimationConfig& b){
 for(int t=0;t<2;++t)for(int s=0;s<4;++s)if(a[t][s].first!=b[t][s].first||a[t][s].count!=b[t][s].count)return false;
 return true;
}

static RosterConfig sample_roster(){
 RosterConfig r{};
 r[0][0]={L"C:\\Fighters\\one-two \"quoted\".png",4,8,80,8};
 r[1][3]={L"\\\\server\\share\\\u00e9t\u00e9.png",2,2,16,1};
 return r;
}
static std::wstring roster_text(const RosterConfig& r){std::wstringstream s;if(!save_roster(s,r))return {};return s.str();}

// Replaces the n-th occurrence of `from` (after the magic line) with `to`.
static std::wstring edit(std::wstring text,const std::wstring& from,const std::wstring& to){
 const auto at=text.find(from,text.find(L'\n'));if(at==std::wstring::npos)return {};
 text.replace(at,from.size(),to);return text;
}

static bool roster_refused(const std::wstring& text){
 const auto before=sample_roster();auto out=before;std::wistringstream in(text);
 return !load_roster(in,out)&&same(out,before);
}

static void roster_signs(){
 const auto base=sample_roster();const auto text=roster_text(base);
 check(!text.empty(),1);
 { RosterConfig out{};std::wistringstream in(text);check(load_roster(in,out)&&same(out,base),2); }
 check(roster_refused(edit(text,L" 80 ",L" -80 ")),3);            // frame time wrapped to 4294967216
 check(roster_refused(edit(text,L" 4 8 80",L" -4294967295 8 80")),4); // columns wrapped to 1
 check(roster_refused(edit(text,L" 4 8 80",L" +4 8 80")),5);
 check(roster_refused(edit(text,L" 2 2 16 1",L" 2 -4294967294 16 1")),6); // rows wrapped to 2
 check(roster_refused(edit(text,L" 2 2 16 1",L" 2 2 16 -4294967295")),7); // facings wrapped to 1
 check(roster_refused(edit(text,L" 80 ",L" 0x50 ")),8);
 check(roster_refused(edit(text,L" 80 ",L" 99999999999 ")),9);
 // A minus sign inside a path is still fine.
 { RosterConfig out{};std::wistringstream in(edit(text,L"one-two",L"one--two"));check(load_roster(in,out)&&out[0][0].path==L"C:\\Fighters\\one--two \"quoted\".png",10); }
 // Extra spaces and line breaks between numbers are still accepted.
 { RosterConfig out{};std::wistringstream in(edit(text,L" 4 8 80 8",L"\t4\n 8   80 8"));check(load_roster(in,out)&&same(out,base),11); }
}

static bool animation_refused(const std::string& text){
 AnimationConfig before{};before[1][3]={4,6};auto out=before;std::istringstream in(text);
 return !load_animation_config(in,out)&&same(out,before);
}

static void animation_signs(){
 AnimationConfig base{};base[0][1]={2,3};base[1][3]={4,6};
 std::stringstream s;check(save_animation_config(s,base),20);
 const std::string text=s.str();
 { AnimationConfig out{};std::istringstream in(text);check(load_animation_config(in,out)&&same(out,base),21); }
 auto swap=[&](const std::string& from,const std::string& to){auto t=text;const auto at=t.find(from);if(at==std::string::npos)return std::string();t.replace(at,from.size(),to);return t;};
 check(animation_refused(swap("\n2 3\n","\n-4294967294 3\n")),22); // first wrapped to 2
 check(animation_refused(swap("\n4 6\n","\n4 -4294967290\n")),23); // count wrapped to 6
 check(animation_refused(swap("\n2 3\n","\n+2 3\n")),24);
 check(animation_refused(swap("\n2 3\n","\n2 -0\n")),25);
}

// Random edits of a good file: a refused load leaves the settings as they were,
// and anything that loads saves and loads back to the same values.
static void roster_random_edits(){
 const auto base=sample_roster();const auto good=roster_text(base);
 const std::wstring alphabet=L"0123456789 -+\"\\\n\taZ.e";
 std::mt19937 rng(20261224);int loaded=0;
 for(int i=0;i<20000;++i){
  auto t=good;const int edits=1+int(rng()%3);
  for(int k=0;k<edits;++k){
   const std::size_t at=rng()%t.size();const wchar_t c=alphabet[rng()%alphabet.size()];
   switch(rng()%3){case 0:t[at]=c;break;case 1:t.insert(t.begin()+std::ptrdiff_t(at),c);break;default:t.erase(at,1);}
  }
  auto out=base;std::wistringstream in(t);
  if(!load_roster(in,out)){if(!same(out,base)){check(false,30);return;}continue;}
  ++loaded;
  RosterConfig back{};std::wistringstream again(roster_text(out));
  if(!load_roster(again,back)||!same(back,out)){check(false,31);return;}
  for(const auto& team:out)for(const auto& e:team)if(e.columns>16384||e.rows>16384||e.duration>999999999u){check(false,32);return;}
 }
 check(loaded>0,33);
}

int main(){
 roster_signs();
 animation_signs();
 roster_random_edits();
 if(failures)return 1;
 std::puts("fighting_config_sign_test passed");
 return 0;
}
