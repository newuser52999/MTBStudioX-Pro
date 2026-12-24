#include "mtbx/hi/development_coordinator_store.hpp"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif
namespace mtbx::hi::coordinator {
namespace {
constexpr std::size_t kMaxFile=1024u*1024u,kMaxString=4096u;
constexpr char kMagic[]="MTBHCOR1";
struct Writer {
 std::vector<unsigned char> d;
 void u8(std::uint8_t v){d.push_back(v);}
 void u32(std::uint32_t v){for(unsigned i=0;i<4u;++i)u8(static_cast<std::uint8_t>((v>>(i*8u))&0xffu));}
 bool str(const std::string& v){if(v.size()>kMaxString)return false;u32(static_cast<std::uint32_t>(v.size()));for(char raw:v)d.push_back(static_cast<unsigned char>(raw));return d.size()<=kMaxFile;}
};
struct Reader {
 const std::vector<unsigned char>& d;std::size_t p{0};bool good{true};
 std::uint8_t u8(){if(p>=d.size()){good=false;return 0;}return d[p++];}
 std::uint32_t u32(){std::uint32_t v=0;for(unsigned i=0;i<4u;++i)v|=static_cast<std::uint32_t>(u8())<<(i*8u);return v;}
 std::string str(){const auto n=u32();if(!good||n>kMaxString||n>d.size()-p){good=false;return {};}std::string v(reinterpret_cast<const char*>(d.data()+p),n);p+=n;return v;}
};
std::uint64_t sum(const unsigned char* p,std::size_t n){std::uint64_t h=14695981039346656037ull;for(std::size_t i=0;i<n;++i){h^=p[i];h*=1099511628211ull;}return h;}
bool boolean(Reader& r,bool& b){const auto v=r.u8();if(v>1u){r.good=false;return false;}b=v==1u;return r.good;}
bool stage_valid(const Run& r){
 if(validate(r).status!=Status::Ok)return false;
 const auto& e=r.evidence;
 switch(r.stage){
 case Stage::Draft:return e.research_ref.empty();
 case Stage::ResearchReady:return !e.research_ref.empty();
 case Stage::CandidateReady:return !e.research_ref.empty()&&!e.source_commit.empty()&&!e.licence_ref.empty()&&e.licence_approved;
 case Stage::BuildPassed:return !e.build_ref.empty()&&e.licence_approved;
 case Stage::TestsPassed:return !e.build_ref.empty()&&e.correctness_passed&&!e.correctness_ref.empty();
 case Stage::Benchmarked:return e.correctness_passed&&!e.benchmark_ref.empty()&&e.benchmark_comparable;
 case Stage::LearningRecorded:case Stage::AwaitingIntegrationApproval:case Stage::ApprovedForIntegration:
  return e.licence_approved&&e.correctness_passed&&e.benchmark_comparable&&!e.learning_ref.empty()&&!e.benchmark_ref.empty();
 case Stage::Rejected:case Stage::Failed:return !r.decision_reason.empty();
 case Stage::Cancelled:return true;
 }return false;
}
StoreResult res(StoreStatus s,const char* m){return {s,m};}
}
StoreResult save_run_atomic(const std::string& path,const Run& r){
 if(path.empty()||path.size()>kMaxString||!stage_valid(r))return res(StoreStatus::InvalidRun,"run/path invalid or stage evidence incomplete");
 Writer w;w.d.insert(w.d.end(),kMagic,kMagic+8);w.u32(1u);
 const auto& e=r.evidence;
 if(!w.str(r.run_id)||!w.str(r.baseline_id)||!w.str(r.candidate_id)||!w.str(r.workload_id))return res(StoreStatus::LimitExceeded,"string limit exceeded");
 const bool flags[]={r.policy.internet_enabled,r.policy.external_ai_enabled,r.policy.paid_services_enabled,r.policy.production_write_enabled};
 for(bool v:flags)w.u8(v?1u:0u);
 const std::string* fields[]={&e.research_ref,&e.licence_ref,&e.source_commit,&e.build_ref,&e.correctness_ref,&e.benchmark_ref,&e.learning_ref,&e.failure_lesson_ref};
 for(const auto* v:fields)if(!w.str(*v))return res(StoreStatus::LimitExceeded,"string limit exceeded");
 w.u8(e.licence_approved?1u:0u);w.u8(e.correctness_passed?1u:0u);w.u8(e.benchmark_comparable?1u:0u);
 w.u8(static_cast<std::uint8_t>(r.stage));w.u8(r.research_used_network?1u:0u);w.u8(r.integration_approved?1u:0u);
 if(!w.str(r.decision_reason)||w.d.size()+8u>kMaxFile)return res(StoreStatus::LimitExceeded,"record exceeds one MiB");
 const auto digest=sum(w.d.data(),w.d.size());for(unsigned i=0;i<8u;++i)w.u8(static_cast<std::uint8_t>((digest>>(i*8u))&0xffu));
 auto target=std::filesystem::u8path(path);
#if defined(_WIN32)
 auto suffix=std::to_string(GetCurrentProcessId());
#else
 auto suffix=std::to_string(static_cast<unsigned long long>(getpid()));
#endif
 auto temp=target;temp+=std::string(".tmp.")+suffix;
 {std::ofstream out(temp,std::ios::binary|std::ios::trunc);if(!out)return res(StoreStatus::IoError,"cannot create temp file");out.write(reinterpret_cast<const char*>(w.d.data()),static_cast<std::streamsize>(w.d.size()));out.flush();if(!out){out.close();std::error_code ec;std::filesystem::remove(temp,ec);return res(StoreStatus::IoError,"write failed");}}
#if defined(_WIN32)
 if(!MoveFileExW(temp.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){std::error_code ec;std::filesystem::remove(temp,ec);return res(StoreStatus::IoError,"atomic replace failed");}
#else
 std::error_code ec;std::filesystem::rename(temp,target,ec);if(ec){std::filesystem::remove(temp,ec);return res(StoreStatus::IoError,"atomic rename failed");}
#endif
 return res(StoreStatus::Ok,"coordinator run persisted");
}
StoreResult load_run(const std::string& path,Run& out){
 if(path.empty()||path.size()>kMaxString)return res(StoreStatus::InvalidRun,"path invalid");
 std::ifstream in(std::filesystem::u8path(path),std::ios::binary|std::ios::ate);if(!in)return res(StoreStatus::IoError,"cannot open record");
 const auto end=in.tellg();if(end<16||static_cast<std::uint64_t>(end)>kMaxFile)return res(StoreStatus::LimitExceeded,"file size invalid");
 std::vector<unsigned char> bytes(static_cast<std::size_t>(end));in.seekg(0);in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));if(!in)return res(StoreStatus::IoError,"read failed");
 if(!std::equal(bytes.begin(),bytes.begin()+8,kMagic))return res(StoreStatus::UnsupportedVersion,"unknown format");
 const auto n=bytes.size()-8u;std::uint64_t expected=0;for(unsigned i=0;i<8u;++i)expected|=static_cast<std::uint64_t>(bytes[n+i])<<(i*8u);
 if(sum(bytes.data(),n)!=expected)return res(StoreStatus::Corrupt,"checksum mismatch");
 std::vector<unsigned char> body(bytes.begin()+8,bytes.begin()+static_cast<std::ptrdiff_t>(n));Reader rd{body};Run r{};
 if(rd.u32()!=1u)return res(StoreStatus::UnsupportedVersion,"unsupported schema version");
 r.run_id=rd.str();r.baseline_id=rd.str();r.candidate_id=rd.str();r.workload_id=rd.str();
 if(!boolean(rd,r.policy.internet_enabled)||!boolean(rd,r.policy.external_ai_enabled)||!boolean(rd,r.policy.paid_services_enabled)||!boolean(rd,r.policy.production_write_enabled))return res(StoreStatus::Corrupt,"invalid policy flags");
 auto& e=r.evidence;std::string* fields[]={&e.research_ref,&e.licence_ref,&e.source_commit,&e.build_ref,&e.correctness_ref,&e.benchmark_ref,&e.learning_ref,&e.failure_lesson_ref};
 for(auto* v:fields)*v=rd.str();
 if(!boolean(rd,e.licence_approved)||!boolean(rd,e.correctness_passed)||!boolean(rd,e.benchmark_comparable))return res(StoreStatus::Corrupt,"invalid evidence flags");
 const auto stage=rd.u8();if(stage>static_cast<std::uint8_t>(Stage::Cancelled))return res(StoreStatus::Corrupt,"invalid stage");r.stage=static_cast<Stage>(stage);
 if(!boolean(rd,r.research_used_network)||!boolean(rd,r.integration_approved))return res(StoreStatus::Corrupt,"invalid run flags");
 r.decision_reason=rd.str();
 if(!rd.good||rd.p!=rd.d.size()||!stage_valid(r))return res(StoreStatus::Corrupt,"record invariants invalid");
 out=std::move(r);return res(StoreStatus::Ok,"coordinator run loaded");
}
const char* store_status_name(StoreStatus s) noexcept {switch(s){case StoreStatus::Ok:return "Ok";case StoreStatus::IoError:return "IoError";case StoreStatus::Corrupt:return "Corrupt";case StoreStatus::UnsupportedVersion:return "UnsupportedVersion";case StoreStatus::LimitExceeded:return "LimitExceeded";case StoreStatus::InvalidRun:return "InvalidRun";}return "InvalidRun";}
}
