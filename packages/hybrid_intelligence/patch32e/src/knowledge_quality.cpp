#include "mtbx/hi/knowledge_quality.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string_view>
#include <utility>
namespace mtbx::hi::knowledge {
namespace {
constexpr std::array<std::uint32_t,64> k{
 0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
 0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
 0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
 0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
 0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
 0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
 0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
 0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u};
constexpr std::uint32_t rotr(std::uint32_t x,unsigned n) noexcept { return (x>>n)|(x<<(32u-n)); }
std::string normalized(const Entry& e) {
 std::string s=e.title; s.push_back('\n'); s+=e.summary; s.push_back('\n'); s+=e.content;
 for(char& c:s) {
  const auto u=static_cast<unsigned char>(c);
  if(u>='A'&&u<='Z') c=static_cast<char>(u+('a'-'A'));
  else if(!((u>='a'&&u<='z')||(u>='0'&&u<='9'))) c=' ';
 }
 return s;
}
std::set<std::string> tokens(const std::string& text,const DedupLimits& l) {
 std::set<std::string> out; std::size_t p=0;
 while(p<text.size()&&out.size()<l.maximum_tokens) {
  while(p<text.size()&&text[p]==' ') ++p;
  const auto start=p;
  while(p<text.size()&&text[p]!=' ') ++p;
  if(p>start&&p-start<=l.maximum_token_bytes) out.insert(text.substr(start,p-start));
 }
 return out;
}
double jaccard(const std::set<std::string>& a,const std::set<std::string>& b) {
 if(a.empty()&&b.empty()) return 1.0;
 std::size_t intersection=0;
 for(const auto& t:a) if(b.contains(t)) ++intersection;
 const std::size_t uni=a.size()+b.size()-intersection;
 return uni==0?0.0:static_cast<double>(intersection)/static_cast<double>(uni);
}
bool finite_observation(const BenchmarkObservation& o) {
 return !o.algorithm_id.empty()&&!o.workload_id.empty()&&!o.metric_id.empty()&&
  std::isfinite(o.value)&&o.sample_count>0u&&!o.evidence_ref.empty();
}
}
std::string sha256_hex(const std::string& input) {
 std::vector<std::uint8_t> data;\n data.reserve(input.size()+72u);\n for(char raw:input) data.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(raw)));
 const std::uint64_t bits=static_cast<std::uint64_t>(data.size())*8u;
 data.push_back(0x80u);
 while((data.size()%64u)!=56u) data.push_back(0u);
 for(int shift=56;shift>=0;shift-=8) data.push_back(static_cast<std::uint8_t>((bits>>static_cast<unsigned>(shift))&0xffu));
 std::array<std::uint32_t,8> h{0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u};
 for(std::size_t block=0;block<data.size();block+=64u) {
  std::array<std::uint32_t,64> w{};
  for(std::size_t i=0;i<16u;++i) {
   const auto p=block+i*4u;
   w[i]=(static_cast<std::uint32_t>(data[p])<<24u)|(static_cast<std::uint32_t>(data[p+1u])<<16u)|
    (static_cast<std::uint32_t>(data[p+2u])<<8u)|static_cast<std::uint32_t>(data[p+3u]);
  }
  for(std::size_t i=16u;i<64u;++i) {
   const auto x=w[i-15u],y=w[i-2u];
   const auto s0=rotr(x,7u)^rotr(x,18u)^(x>>3u);
   const auto s1=rotr(y,17u)^rotr(y,19u)^(y>>10u);
   w[i]=w[i-16u]+s0+w[i-7u]+s1;
  }
  auto a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
  for(std::size_t i=0;i<64u;++i) {
   const auto s1=rotr(e,6u)^rotr(e,11u)^rotr(e,25u);
   const auto ch=(e&f)^((~e)&g);
   const auto t1=hh+s1+ch+k[i]+w[i];
   const auto s0=rotr(a,2u)^rotr(a,13u)^rotr(a,22u);
   const auto maj=(a&b)^(a&c)^(b&c);
   const auto t2=s0+maj;
   hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
  }
  h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
 }
 std::ostringstream out; out<<std::hex<<std::setfill('0');
 for(auto v:h) out<<std::setw(8)<<v;
 return out.str();
}
DedupResult find_duplicates(const std::vector<Entry>& entries,const Entry& candidate,DedupLimits limits) {
 DedupResult out{};
 if(!valid(candidate)||entries.size()>limits.maximum_entries||limits.maximum_tokens==0u||
    limits.maximum_token_bytes==0u||!std::isfinite(limits.near_duplicate_threshold)||
    limits.near_duplicate_threshold<0.0||limits.near_duplicate_threshold>1.0) {
  out.message="invalid candidate or deduplication limits"; return out;
 }
 const auto candidate_text=normalized(candidate);
 out.candidate_sha256=sha256_hex(candidate_text);
 const auto candidate_tokens=tokens(candidate_text,limits);
 for(std::size_t i=0;i<entries.size();++i) {
  const auto& e=entries[i]; if(!valid(e)) continue;
  const auto text=normalized(e); const auto digest=sha256_hex(text);
  const bool exact=digest==out.candidate_sha256;
  const double score=exact?1.0:jaccard(candidate_tokens,tokens(text,limits));
  if(exact||score>=limits.near_duplicate_threshold)
   out.matches.push_back(DuplicateMatch{i,e.id,digest,score,exact});
 }
 std::sort(out.matches.begin(),out.matches.end(),[](const auto& a,const auto& b) {
  if(a.exact!=b.exact) return a.exact>b.exact;
  if(a.similarity!=b.similarity) return a.similarity>b.similarity;
  return a.entry_id<b.entry_id;
 });
 out.valid_input=true; out.message="matches are review suggestions; no entry was merged, deleted or replaced";
 return out;
}
std::vector<AlgorithmComparison> compare_algorithms(const std::vector<BenchmarkObservation>& obs,
 const std::string& a,const std::string& b,ComparisonLimits limits) {
 std::vector<AlgorithmComparison> out;
 if(a.empty()||b.empty()||a==b||obs.size()>limits.maximum_observations||limits.minimum_samples==0u) return out;
 struct Aggregate { long double weighted_sum{0}; std::uint64_t samples{0}; bool direction{false}; bool direction_set{false}; bool eligible{true}; };
 std::map<std::pair<std::string,std::string>,std::array<Aggregate,2>> groups;
 for(const auto& o:obs) {
  if((o.algorithm_id!=a&&o.algorithm_id!=b)||!finite_observation(o)) continue;
  auto& g=groups[{o.workload_id,o.metric_id}];
  const std::size_t idx=o.algorithm_id==a?0u:1u;
  auto& x=g[idx];
  if(x.direction_set&&x.direction!=o.higher_is_better) x.eligible=false;
  x.direction=o.higher_is_better; x.direction_set=true;
  if(o.sample_count>std::numeric_limits<std::uint64_t>::max()-x.samples) { x.eligible=false; continue; }
  x.weighted_sum+=static_cast<long double>(o.value)*static_cast<long double>(o.sample_count);
  x.samples+=o.sample_count;
  x.eligible=x.eligible&&o.correctness_passed&&o.licence_approved;
 }
 for(const auto& [key,g]:groups) {
  const auto& x=g[0]; const auto& y=g[1];
  AlgorithmComparison c{}; c.algorithm_a=a;c.algorithm_b=b;c.workload_id=key.first;c.metric_id=key.second;
  c.samples_a=x.samples;c.samples_b=y.samples;
  if(x.samples) c.mean_a=static_cast<double>(x.weighted_sum/static_cast<long double>(x.samples));
  if(y.samples) c.mean_b=static_cast<double>(y.weighted_sum/static_cast<long double>(y.samples));
  const bool common=x.direction_set&&y.direction_set&&x.direction==y.direction;
  c.evidence_eligible=common&&x.eligible&&y.eligible&&x.samples>=limits.minimum_samples&&y.samples>=limits.minimum_samples;
  if(!c.evidence_eligible) { c.outcome="insufficient_or_unapproved_evidence"; c.explanation="requires matching workload/metric/direction, approved licence, correctness pass and minimum samples for both algorithms"; }
  else if(c.mean_a==c.mean_b) { c.outcome="no_measured_difference"; c.explanation="weighted means are equal for this workload and metric"; }
  else {
   const bool a_wins=x.direction?(c.mean_a>c.mean_b):(c.mean_a<c.mean_b);
   c.outcome=a_wins?"A_better_on_this_workload":"B_better_on_this_workload";
   c.explanation="weighted mean comparison only; not a universal ranking or statistical significance claim";
  }
  out.push_back(std::move(c));
 }
 return out;
}
}
