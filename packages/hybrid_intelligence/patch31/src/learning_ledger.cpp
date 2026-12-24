#include "mtbx/hi/learning_ledger.hpp"
#include <array>
#include <fstream>
#include <limits>
#include <string_view>
namespace mtbx::hi::learning {
namespace {
std::uint64_t fnv1a(std::string_view text) noexcept {
 std::uint64_t h=14695981039346656037ull;
 for(char raw:text) { const auto c=static_cast<unsigned char>(raw); h^=static_cast<std::uint64_t>(c); h*=1099511628211ull; }
 return h;
}
bool safe_text(const std::string& s) noexcept {
 return s.find('\0')==std::string::npos;
}
void field(std::string& out,const std::string& value) {
 out+=std::to_string(value.size()); out.push_back(':'); out+=value; out.push_back('|');
}
}
bool valid(const Record& r) noexcept {
 const auto outcome=static_cast<unsigned int>(r.outcome);
 const auto state=static_cast<unsigned int>(r.artifact_state);
 return r.schema_version==1u&&!r.record_id.empty()&&!r.algorithm_id.empty()&&
  !r.algorithm_version.empty()&&!r.workload_id.empty()&&!r.platform_id.empty()&&
  !r.evidence_ref.empty()&&!r.reason.empty()&&!r.lesson.empty()&&
  r.created_at_ns>0u&&outcome<=static_cast<unsigned int>(Outcome::Retired)&&
  state<=static_cast<unsigned int>(ArtifactState::Retired)&&
  safe_text(r.record_id)&&safe_text(r.algorithm_id)&&safe_text(r.algorithm_version)&&
  safe_text(r.workload_id)&&safe_text(r.platform_id)&&safe_text(r.evidence_ref)&&
  safe_text(r.replacement_id)&&safe_text(r.reason)&&safe_text(r.lesson)&&
  safe_text(r.limitations)&&safe_text(r.restoration_condition);
}
std::string serialize(const Record& r) {
 std::string payload="MTBHI_LEDGER_V1|";
 field(payload,r.record_id); field(payload,r.algorithm_id); field(payload,r.algorithm_version);
 field(payload,r.workload_id); field(payload,r.platform_id); field(payload,r.evidence_ref);
 field(payload,r.replacement_id); field(payload,std::to_string(static_cast<unsigned int>(r.outcome)));
 field(payload,std::to_string(static_cast<unsigned int>(r.artifact_state)));
 field(payload,r.reason); field(payload,r.lesson); field(payload,r.limitations);
 field(payload,r.restoration_condition); field(payload,std::to_string(r.created_at_ns));
 field(payload,r.correctness_verified?"1":"0");
 constexpr char digits[]="0123456789abcdef";
 const std::uint64_t hash=fnv1a(payload);
 std::string suffix; suffix.resize(16);
 for(std::size_t i=0;i<16u;++i) suffix[15u-i]=digits[(hash>>(i*4u))&0x0fu];
 return payload+"#"+suffix+"\n";
}
AppendStatus append_record(const std::string& path,const Record& r) noexcept {
 if(path.empty()||!valid(r)) return AppendStatus::InvalidRecord;
 try {
  const std::string line=serialize(r);
  std::ofstream out(path,std::ios::binary|std::ios::app);
  if(!out) return AppendStatus::IoError;
  out.write(line.data(),static_cast<std::streamsize>(line.size()));
  out.flush();
  return out.good()?AppendStatus::Appended:AppendStatus::IoError;
 } catch(...) { return AppendStatus::IoError; }
}
} // namespace mtbx::hi::learning
