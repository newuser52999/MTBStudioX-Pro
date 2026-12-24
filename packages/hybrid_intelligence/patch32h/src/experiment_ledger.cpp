#include "mtbx/hi/experiment_ledger.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif
namespace mtbx::hi::experiment {
namespace {
constexpr std::size_t kMaxFile=16u*1024u*1024u;
constexpr std::size_t kMaxString=4096u;
constexpr std::size_t kMaxEvidence=10000u;
constexpr char kMagic[]="MTBHIEX1";
template<class T,bool Floating=std::is_floating_point_v<T>> struct BitsType { using type=std::make_unsigned_t<T>; };
template<class T> struct BitsType<T,true> { using type=std::conditional_t<sizeof(T)==8u,std::uint64_t,std::uint32_t>; };
struct Writer {
 std::vector<unsigned char> data;
 template<class T> void number(T value) {
  using U=std::conditional_t<std::is_floating_point_v<T>,
    std::conditional_t<sizeof(T)==8u,std::uint64_t,std::uint32_t>,
    std::make_unsigned_t<T>>;
  U bits{};
  if constexpr(std::is_floating_point_v<T>) bits=std::bit_cast<U>(value);
  else bits=static_cast<U>(value);
  for(std::size_t i=0;i<sizeof(T);++i) data.push_back(static_cast<unsigned char>((bits>>(i*8u))&static_cast<U>(0xffu)));
 }
 bool string(const std::string& value) {
  if(value.size()>kMaxString) return false;
  number<std::uint32_t>(static_cast<std::uint32_t>(value.size()));
  data.insert(data.end(),value.begin(),value.end());return data.size()<=kMaxFile;
 }
};
struct Reader {
 const std::vector<unsigned char>& data;std::size_t pos{0};bool ok{true};
 template<class T> T number() {
  using U=std::conditional_t<std::is_floating_point_v<T>,
    std::conditional_t<sizeof(T)==8u,std::uint64_t,std::uint32_t>,
    std::make_unsigned_t<T>>;
  if(data.size()-pos<sizeof(T)){ok=false;return T{};}
  U bits=0;for(std::size_t i=0;i<sizeof(T);++i) bits|=static_cast<U>(data[pos++])<<(i*8u);
  if constexpr(std::is_floating_point_v<T>) return std::bit_cast<T>(bits);
  else return static_cast<T>(bits);
 }
 std::string string() {
  const auto n=number<std::uint32_t>();
  if(!ok||n>kMaxString||data.size()-pos<n){ok=false;return {};}
  std::string value(reinterpret_cast<const char*>(data.data()+pos),n);pos+=n;return value;
 }
};
std::uint64_t hash(const unsigned char* p,std::size_t n) {
 std::uint64_t h=14695981039346656037ull;
 for(std::size_t i=0;i<n;++i){h^=p[i];h*=1099511628211ull;}return h;
}
void write_plan(Writer& w,const ExperimentPlan& p) {
 (void)w.string(p.experiment_id);(void)w.string(p.baseline_id);(void)w.string(p.candidate_id);
 (void)w.string(p.workload_id);(void)w.string(p.metric_id);(void)w.string(p.metric_unit);
 (void)w.string(p.baseline_source_ref);(void)w.string(p.candidate_source_ref);
 (void)w.string(p.expected_correctness_test_ref);
 w.number(p.budget.max_wall_time_ms);w.number(p.budget.max_memory_bytes);
 w.number(p.budget.max_cpu_threads);w.number(p.budget.max_repetitions);
 w.number<std::uint8_t>(p.budget.network_allowed?1u:0u);w.number<std::uint8_t>(p.user_approved?1u:0u);
}
void read_plan(Reader& r,ExperimentPlan& p) {
 p.experiment_id=r.string();p.baseline_id=r.string();p.candidate_id=r.string();
 p.workload_id=r.string();p.metric_id=r.string();p.metric_unit=r.string();
 p.baseline_source_ref=r.string();p.candidate_source_ref=r.string();p.expected_correctness_test_ref=r.string();
 p.budget.max_wall_time_ms=r.number<std::uint64_t>();p.budget.max_memory_bytes=r.number<std::uint64_t>();
 p.budget.max_cpu_threads=r.number<std::uint32_t>();p.budget.max_repetitions=r.number<std::uint32_t>();
 const auto net=r.number<std::uint8_t>(),approved=r.number<std::uint8_t>();
 if(net>1u||approved>1u) { r.ok=false; }\n p.budget.network_allowed=net==1u;p.user_approved=approved==1u;
}
void write_evidence(Writer& w,const BenchmarkEvidence& e) {
 (void)w.string(e.algorithm_id);(void)w.string(e.workload_id);(void)w.string(e.metric_id);
 (void)w.string(e.metric_unit);(void)w.string(e.hardware_id);(void)w.string(e.compiler_id);
 (void)w.string(e.build_id);(void)w.string(e.evidence_ref);w.number(e.value);w.number(e.samples);
 w.number<std::uint8_t>(e.lower_is_better?1u:0u);w.number<std::uint8_t>(e.correctness_passed?1u:0u);
 w.number<std::uint8_t>(e.licence_approved?1u:0u);w.number<std::uint8_t>(e.isolated_run?1u:0u);
}
void read_evidence(Reader& r,BenchmarkEvidence& e) {
 e.algorithm_id=r.string();e.workload_id=r.string();e.metric_id=r.string();e.metric_unit=r.string();
 e.hardware_id=r.string();e.compiler_id=r.string();e.build_id=r.string();e.evidence_ref=r.string();
 e.value=r.number<double>();e.samples=r.number<std::uint64_t>();
 const auto a=r.number<std::uint8_t>(),b=r.number<std::uint8_t>(),c=r.number<std::uint8_t>(),d=r.number<std::uint8_t>();
 if(a>1u||b>1u||c>1u||d>1u) { r.ok=false; }
 e.lower_is_better=a==1u;e.correctness_passed=b==1u;e.licence_approved=c==1u;e.isolated_run=d==1u;
}
bool valid_record(const Record& r) {
 if(validate_plan(r.plan).status!=Status::Ok||r.evidence.size()>kMaxEvidence)return false;
 if(r.sandbox.executor_id.size()>kMaxString||r.sandbox.run_id.size()>kMaxString||\n    r.evaluation.explanation.size()>kMaxString||r.failure_reason.size()>kMaxString||\n    static_cast<unsigned>(r.state)>static_cast<unsigned>(State::Cancelled)||
    static_cast<unsigned>(r.evaluation.decision)>static_cast<unsigned>(Decision::RejectCandidate))return false;
 for(const auto& e:r.evidence) if(e.algorithm_id.empty()||e.algorithm_id.size()>kMaxString||
   e.workload_id.empty()||e.metric_id.empty()||e.metric_unit.empty()||e.hardware_id.empty()||
   e.compiler_id.empty()||e.build_id.empty()||e.evidence_ref.empty()||e.evidence_ref.size()>kMaxString||
   !std::isfinite(e.value)||e.value<0.0||e.samples==0u)return false;
 return true;
}
LedgerResult ret(LedgerStatus s,const char* m){return {s,m};}
}
LedgerResult save_ledger_atomic(const std::string& path,const Record& record) {
 if(path.empty()||path.size()>kMaxString||!valid_record(record))return ret(LedgerStatus::InvalidRecord,"record or path is invalid");
 Writer w;w.data.insert(w.data.end(),kMagic,kMagic+8);
 write_plan(w,record.plan);w.number<std::uint8_t>(static_cast<std::uint8_t>(record.state));
 (void)w.string(record.sandbox.executor_id);(void)w.string(record.sandbox.run_id);
 w.number<std::uint8_t>(record.sandbox.isolated_workspace?1u:0u);
 w.number<std::uint8_t>(record.sandbox.network_disabled?1u:0u);
 w.number<std::uint8_t>(record.sandbox.resource_limits_enforced?1u:0u);
 w.number<std::uint8_t>(record.sandbox.protected_paths_excluded?1u:0u);
 w.number<std::uint32_t>(static_cast<std::uint32_t>(record.evidence.size()));
 for(const auto& e:record.evidence) {\n  write_evidence(w,e);\n  if(w.data.size()>kMaxFile) return ret(LedgerStatus::LimitExceeded,"ledger exceeds 16 MiB");\n }
 w.number<std::uint8_t>(static_cast<std::uint8_t>(record.evaluation.decision));
 w.number(record.evaluation.baseline_mean);w.number(record.evaluation.candidate_mean);
 w.number(record.evaluation.relative_change);w.number(record.evaluation.baseline_samples);
 w.number(record.evaluation.candidate_samples);(void)w.string(record.evaluation.explanation);
 (void)w.string(record.failure_reason);
 if(w.data.size()+sizeof(std::uint64_t)>kMaxFile)return ret(LedgerStatus::LimitExceeded,"ledger exceeds 16 MiB");
 const auto digest=hash(w.data.data(),w.data.size());
 for(std::size_t i=0;i<8u;++i)w.data.push_back(static_cast<unsigned char>((digest>>(i*8u))&0xffu));
 std::filesystem::path target=std::filesystem::u8path(path);
#if defined(_WIN32)
 const auto suffix=std::to_string(GetCurrentProcessId());
#else
 const auto suffix=std::to_string(static_cast<unsigned long long>(getpid()));
#endif
 auto temp=target;temp+=std::string(".tmp.")+suffix;
 {
  std::ofstream out(temp,std::ios::binary|std::ios::trunc);
  if(!out)return ret(LedgerStatus::IoError,"cannot create temporary ledger");
  out.write(reinterpret_cast<const char*>(w.data.data()),static_cast<std::streamsize>(w.data.size()));
  out.flush();if(!out){out.close();std::error_code ec;std::filesystem::remove(temp,ec);return ret(LedgerStatus::IoError,"ledger write failed");}
 }
#if defined(_WIN32)
 if(!MoveFileExW(temp.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
  std::error_code ec;std::filesystem::remove(temp,ec);return ret(LedgerStatus::IoError,"atomic ledger replacement failed");
 }
#else
 std::error_code ec;std::filesystem::rename(temp,target,ec);
 if(ec){std::filesystem::remove(temp,ec);return ret(LedgerStatus::IoError,"atomic ledger rename failed");}
#endif
 return ret(LedgerStatus::Ok,"ledger saved atomically");
}
LedgerResult load_ledger(const std::string& path,Record& record) {
 if(path.empty()||path.size()>kMaxString)return ret(LedgerStatus::InvalidRecord,"ledger path is invalid");
 std::ifstream in(std::filesystem::u8path(path),std::ios::binary|std::ios::ate);
 if(!in)return ret(LedgerStatus::IoError,"cannot open ledger");
 const auto end=in.tellg();if(end<16||static_cast<std::uint64_t>(end)>kMaxFile)return ret(LedgerStatus::LimitExceeded,"ledger size is outside permitted bounds");
 std::vector<unsigned char> bytes(static_cast<std::size_t>(end));in.seekg(0);
 in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
 if(!in)return ret(LedgerStatus::IoError,"ledger read failed");
 if(!std::equal(bytes.begin(),bytes.begin()+8,kMagic))return ret(LedgerStatus::UnsupportedVersion,"ledger magic/version is unsupported");
 const std::size_t payload=bytes.size()-8u;
 std::uint64_t stored=0;for(std::size_t i=0;i<8u;++i)stored|=static_cast<std::uint64_t>(bytes[payload+i])<<(i*8u);
 if(hash(bytes.data(),payload)!=stored)return ret(LedgerStatus::Corrupt,"ledger checksum mismatch");
 std::vector<unsigned char> data(bytes.begin()+8,bytes.begin()+static_cast<std::ptrdiff_t>(payload));
 Reader r{data};Record tmp{};read_plan(r,tmp.plan);
 const auto state=r.number<std::uint8_t>();if(state>static_cast<std::uint8_t>(State::Cancelled))r.ok=false;tmp.state=static_cast<State>(state);
 tmp.sandbox.executor_id=r.string();tmp.sandbox.run_id=r.string();
 const auto a=r.number<std::uint8_t>(),b=r.number<std::uint8_t>(),c=r.number<std::uint8_t>(),d=r.number<std::uint8_t>();
 if(a>1u||b>1u||c>1u||d>1u)r.ok=false;
 tmp.sandbox.isolated_workspace=a==1u;tmp.sandbox.network_disabled=b==1u;
 tmp.sandbox.resource_limits_enforced=c==1u;tmp.sandbox.protected_paths_excluded=d==1u;
 const auto count=r.number<std::uint32_t>();if(count>kMaxEvidence)r.ok=false;
 if(r.ok)tmp.evidence.resize(count);
 for(auto& e:tmp.evidence)read_evidence(r,e);
 const auto decision=r.number<std::uint8_t>();if(decision>static_cast<std::uint8_t>(Decision::RejectCandidate))r.ok=false;
 tmp.evaluation.decision=static_cast<Decision>(decision);
 tmp.evaluation.baseline_mean=r.number<double>();tmp.evaluation.candidate_mean=r.number<double>();
 tmp.evaluation.relative_change=r.number<double>();tmp.evaluation.baseline_samples=r.number<std::uint64_t>();
 tmp.evaluation.candidate_samples=r.number<std::uint64_t>();tmp.evaluation.explanation=r.string();
 tmp.failure_reason=r.string();
 if(!r.ok||r.pos!=data.size()||!valid_record(tmp)||
    !std::isfinite(tmp.evaluation.baseline_mean)||!std::isfinite(tmp.evaluation.candidate_mean)||
    !std::isfinite(tmp.evaluation.relative_change))return ret(LedgerStatus::Corrupt,"ledger fields or record invariants are invalid");
 record=std::move(tmp);return ret(LedgerStatus::Ok,"ledger loaded and verified");
}
const char* ledger_status_name(LedgerStatus s) noexcept {
 switch(s){case LedgerStatus::Ok:return "Ok";case LedgerStatus::IoError:return "IoError";
 case LedgerStatus::Corrupt:return "Corrupt";case LedgerStatus::UnsupportedVersion:return "UnsupportedVersion";
 case LedgerStatus::LimitExceeded:return "LimitExceeded";case LedgerStatus::InvalidRecord:return "InvalidRecord";}return "InvalidRecord";
}
}
