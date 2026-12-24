#include "mtbx/hi/learning_repository.hpp"
#include <cmath>
#include <fstream>
#include <locale>
#include <sstream>
#include <utility>
namespace mtbx::hi::patch12 { namespace {
constexpr char kHex[]="0123456789ABCDEF";
std::string escape_field(const std::string& in) { std::string out; out.reserve(in.size()); for(char raw:in) { const auto c=static_cast<unsigned char>(raw); if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c=='/') out.push_back(static_cast<char>(c)); else { out.push_back('%'); out.push_back(kHex[c>>4u]); out.push_back(kHex[c&0x0fu]); } } return out; }
int hex_value(char c) { if(c>='0'&&c<='9') return c-'0'; if(c>='A'&&c<='F') return c-'A'+10; if(c>='a'&&c<='f') return c-'a'+10; return -1; }
bool unescape_field(const std::string& in,std::string& out) { out.clear(); for(std::size_t i=0;i<in.size();++i) { if(in[i]!='%') { out.push_back(in[i]); continue; } if(i+2u>=in.size()) return false; const int hi=hex_value(in[i+1u]),lo=hex_value(in[i+2u]); if(hi<0||lo<0) return false; out.push_back(static_cast<char>((hi<<4)|lo)); i+=2u; } return true; }
std::vector<std::string> split(const std::string& line) { std::vector<std::string> fields; std::size_t start=0; for(;;) { const auto pos=line.find('\t',start); fields.push_back(line.substr(start,pos==std::string::npos?pos:pos-start)); if(pos==std::string::npos) break; start=pos+1u; } return fields; }
bool parse_u64(const std::string& s,std::uint64_t& v) { if(s.empty()) return false; try { std::size_t n=0; const auto x=std::stoull(s,&n); if(n!=s.size()) return false; v=x; return true; } catch(...) { return false; } }
bool parse_double(const std::string& s,double& v) { if(s.empty()) return false; try { std::size_t n=0; const double x=std::stod(s,&n); if(n!=s.size()||!std::isfinite(x)) return false; v=x; return true; } catch(...) { return false; } }
} // namespace
bool LearningRepository::valid(const KnowledgeRecord& r) noexcept { const auto bounded=[](const std::string& s,std::size_t n){return s.size()<=n;}; const auto required=[](const std::string& s,std::size_t n){return !s.empty()&&s.size()<=n;}; const auto outcome=static_cast<unsigned>(r.outcome); return required(r.event_id,128u)&&required(r.algorithm_id,256u)&&required(r.algorithm_version,128u)&&required(r.workload_id,256u)&&bounded(r.source_ref,2048u)&&bounded(r.evidence_digest,256u)&&bounded(r.license_id,128u)&&bounded(r.lesson,4096u)&&required(r.failure_reason,2048u) ? false : required(r.event_id,128u)&&required(r.algorithm_id,256u)&&required(r.algorithm_version,128u)&&required(r.workload_id,256u)&&bounded(r.source_ref,2048u)&&bounded(r.evidence_digest,256u)&&bounded(r.license_id,128u)&&bounded(r.lesson,4096u)&&bounded(r.failure_reason,2048u)&&( !r.lesson.empty()||!r.failure_reason.empty())&&outcome<=static_cast<unsigned>(ExperimentOutcome::Cancelled)&&std::isfinite(r.baseline_score)&&std::isfinite(r.candidate_score)&&std::isfinite(r.stability_score)&&r.baseline_score>=0.0&&r.baseline_score<=1.0&&r.candidate_score>=0.0&&r.candidate_score<=1.0&&r.stability_score>=0.0&&r.stability_score<=1.0&&r.recorded_at_unix_ns>0u; }
std::string LearningRepository::encode(const KnowledgeRecord& r) { std::ostringstream o; o.imbue(std::locale::classic()); o<<kSchemaVersion<<'\t'<<escape_field(r.event_id)<<'\t'<<escape_field(r.algorithm_id)<<'\t'<<escape_field(r.algorithm_version)<<'\t'<<escape_field(r.workload_id)<<'\t'<<escape_field(r.source_ref)<<'\t'<<escape_field(r.evidence_digest)<<'\t'<<escape_field(r.license_id)<<'\t'<<escape_field(r.lesson)<<'\t'<<escape_field(r.failure_reason)<<'\t'<<static_cast<unsigned>(r.outcome)<<'\t'<<r.baseline_score<<'\t'<<r.candidate_score<<'\t'<<r.stability_score<<'\t'<<r.memory_bytes<<'\t'<<r.recorded_at_unix_ns; return o.str(); }
bool LearningRepository::decode(const std::string& line,KnowledgeRecord& r) { const auto f=split(line); if(f.size()!=16u||f[0]!="1") return false; std::string* fields[]={&r.event_id,&r.algorithm_id,&r.algorithm_version,&r.workload_id,&r.source_ref,&r.evidence_digest,&r.license_id,&r.lesson,&r.failure_reason}; for(std::size_t i=0;i<9u;++i) if(!unescape_field(f[i+1u],*fields[i])) return false; std::uint64_t outcome=0; if(!parse_u64(f[10],outcome)||outcome>static_cast<std::uint64_t>(ExperimentOutcome::Cancelled)) return false; r.outcome=static_cast<ExperimentOutcome>(outcome); if(!parse_double(f[11],r.baseline_score)||!parse_double(f[12],r.candidate_score)||!parse_double(f[13],r.stability_score)||!parse_u64(f[14],r.memory_bytes)||!parse_u64(f[15],r.recorded_at_unix_ns)) return false; return valid(r); }
RepositoryStatus LearningRepository::append(const KnowledgeRecord& r) { if(!valid(r)) return RepositoryStatus::InvalidRecord; const std::string line=encode(r); if(line.size()>kMaxRecordBytes) return RepositoryStatus::LimitExceeded; std::lock_guard<std::mutex> lock(mutex_); std::error_code ec; if(!path_.parent_path().empty()) std::filesystem::create_directories(path_.parent_path(),ec); if(ec) return RepositoryStatus::IoError;
 // Idempotency guard: retries with an already committed event ID must not
 // append a second learning event. The mutex serializes calls through this
 // repository instance; cross-process locking remains a separate concern.
 bool needs_separator=false;
 { std::error_code exists_ec; const bool file_exists=std::filesystem::exists(path_,exists_ec); if(exists_ec) return RepositoryStatus::IoError;
   if(file_exists) {
     std::ifstream existing(path_,std::ios::binary); if(!existing) return RepositoryStatus::IoError;
     std::string existing_line; while(std::getline(existing,existing_line)) { if(existing_line.size()>kMaxRecordBytes) continue; KnowledgeRecord prior{}; if(decode(existing_line,prior)&&prior.event_id==r.event_id) return RepositoryStatus::DuplicateEvent; }
     if(existing.bad()) return RepositoryStatus::IoError;
     existing.clear(); existing.seekg(0,std::ios::end); const auto end=existing.tellg();
     if(end<0) return RepositoryStatus::IoError;
     if(end>std::streampos(0)) { existing.seekg(-1,std::ios::end); char last=0; if(!existing.get(last)) return RepositoryStatus::IoError; needs_separator=(last!='\n'); }
   }
 }
 std::ofstream out(path_,std::ios::binary|std::ios::app); if(!out) return RepositoryStatus::IoError;
 // Preserve an interrupted, non-newline-terminated tail as one rejected line.
 // Start the next record on a fresh line so later valid events remain readable.
 if(needs_separator) out.put('\n');
 out<<line<<'\n'; out.flush(); return out.good()?RepositoryStatus::Ok:RepositoryStatus::IoError; }
ReadResult LearningRepository::read_all(std::size_t limit) const { ReadResult result{}; if(limit>kMaxRecordsPerRead){result.status=RepositoryStatus::LimitExceeded;return result;} std::lock_guard<std::mutex> lock(mutex_); std::ifstream in(path_,std::ios::binary); if(!in) { if(!std::filesystem::exists(path_)) return result; result.status=RepositoryStatus::IoError; return result; } std::string line; while(std::getline(in,line)) { if(line.size()>kMaxRecordBytes) {++result.rejected_lines;continue;} KnowledgeRecord r{}; if(!decode(line,r)){++result.rejected_lines;continue;} if(result.records.size()>=limit){result.status=RepositoryStatus::LimitExceeded;return result;} result.records.push_back(std::move(r)); } if(in.bad()) result.status=RepositoryStatus::IoError; else if(result.rejected_lines>0u) result.status=RepositoryStatus::CorruptRecord; return result; }
ReadResult LearningRepository::find_by_workload(const std::string& workload,std::size_t limit) const { auto all=read_all(limit); if(all.status==RepositoryStatus::LimitExceeded||all.status==RepositoryStatus::IoError) return all; std::vector<KnowledgeRecord> matches; for(auto& r:all.records) if(r.workload_id==workload) matches.push_back(std::move(r)); all.records=std::move(matches); return all; }
} // namespace mtbx::hi::patch12
