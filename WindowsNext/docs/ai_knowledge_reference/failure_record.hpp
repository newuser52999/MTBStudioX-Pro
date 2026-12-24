// C++20 standalone reference; not an import parser or secret scanner.
#pragma once
#include <string_view>
#include <cstdint>
namespace mtb::knowledge {
enum class FailureKind { Compile, Test, Formula, Performance, Memory, Integration };
struct FailureRecord {
 FailureKind kind;
 std::string_view source, revision, tool, diagnostic, expected, observed;
 std::string_view correction, lesson, evidence;
 bool approved_import, redaction_reviewed, correction_validated;
};
inline bool valid_failure_record(const FailureRecord& r) noexcept {
 auto bounded=[](std::string_view s,std::size_t max,bool required){
  return (!required || !s.empty()) && s.size()<=max &&
         s.find('\0')==std::string_view::npos;
 };
 return static_cast<unsigned>(r.kind)<=static_cast<unsigned>(FailureKind::Integration)
 && r.approved_import && r.redaction_reviewed
 && bounded(r.source,4096,true) && bounded(r.revision,128,true)
 && bounded(r.tool,256,true) && bounded(r.diagnostic,65536,true)
 && bounded(r.expected,16384,true) && bounded(r.observed,16384,true)
 && bounded(r.correction,65536,r.correction_validated)
 && bounded(r.lesson,16384,true)
 && bounded(r.evidence,65536,r.correction_validated);
}
}
// Approval flags must originate from trusted ingestion controls, not imported text.
// Validation checks structure only, not correctness, provenance or redaction.
