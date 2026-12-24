#include "mtbx/hi/canonical_record.hpp"
#include "mtbx/hi/sha256.hpp"
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace mtbx::hi::learning {
namespace {
constexpr std::string_view kDomain{"MTB-HI-LEARNING-RECORD-V1"};
constexpr std::size_t kMaxFieldBytes=1024u*1024u;
constexpr std::size_t kMaxRecordBytes=8u*1024u*1024u;
void put_u8(std::vector<std::uint8_t>& out,std::uint8_t value){out.push_back(value);}
void put_u32(std::vector<std::uint8_t>& out,std::uint32_t value){
    for(unsigned i=0;i<4u;++i) out.push_back(static_cast<std::uint8_t>((value>>(i*8u))&0xffu));
}
void put_u64(std::vector<std::uint8_t>& out,std::uint64_t value){
    for(unsigned i=0;i<8u;++i) out.push_back(static_cast<std::uint8_t>((value>>(i*8u))&0xffu));
}
bool put_string(std::vector<std::uint8_t>& out,const std::string& value){
    if(value.size()>kMaxFieldBytes || value.size()>std::numeric_limits<std::uint32_t>::max()) return false;
    put_u32(out,static_cast<std::uint32_t>(value.size()));
    for(const char raw_byte:value) out.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(raw_byte)));
    return out.size()<=kMaxRecordBytes;
}
std::uint64_t canonical_double(double value) noexcept {
    return std::bit_cast<std::uint64_t>(value==0.0?0.0:value);
}
bool enum_values_valid(const LearningRecord& r) noexcept {
    return static_cast<std::uint8_t>(r.outcome)<=static_cast<std::uint8_t>(Outcome::Mixed) &&
           static_cast<std::uint8_t>(r.failure_class)<=static_cast<std::uint8_t>(FailureClass::Other) &&
           static_cast<std::uint8_t>(r.evidence)<=static_cast<std::uint8_t>(EvidenceKind::Verified);
}
}
CanonicalRecordResult canonical_record_bytes(const LearningRecord& record) {
    LearningRecord checked=record;
    checked.record_id="content-id-pending";
    const auto validation=validate(checked);
    if(!validation.valid) return {false,validation.reason,{}};
    if(!enum_values_valid(record)) return {false,"enum value is outside the schema range",{}};
    if(!std::isfinite(record.measurement.value)) return {false,"measurement value must be finite",{}};
    CanonicalRecordResult result{};
    auto& out=result.bytes;
    out.reserve(512u);
    for(const char raw_byte:kDomain) out.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(raw_byte)));
    put_u8(out,0u);
    put_u32(out,record.schema_version);
    const std::string* fields[]={
        &record.algorithm_name,&record.algorithm_version,&record.source_commit_or_hash,
        &record.workload,&record.environment,&record.expected_result,&record.observed_result,
        &record.reproduction_reference,&record.root_cause,&record.useful_lesson,
        &record.limitations,&record.licence,&record.author_or_source,
        &record.measurement.metric,&record.measurement.unit};
    for(const auto* field:fields){
        if(!put_string(out,*field)) return {false,"record field or total record exceeds canonical size bound",{}};
    }
    put_u8(out,static_cast<std::uint8_t>(record.outcome));
    put_u8(out,static_cast<std::uint8_t>(record.failure_class));
    put_u8(out,static_cast<std::uint8_t>(record.evidence));
    put_u64(out,canonical_double(record.root_cause_confidence));
    put_u64(out,canonical_double(record.measurement.value));
    put_u32(out,record.measurement.sample_count);
    if(out.size()>kMaxRecordBytes) return {false,"canonical record exceeds size bound",{}};
    result.valid=true;
    result.reason="canonical record encoded";
    return result;
}
Validation assign_content_id(LearningRecord& record) {
    const auto encoded=canonical_record_bytes(record);
    if(!encoded.valid) return {false,encoded.reason};
    record.record_id=identity::to_hex(identity::sha256(encoded.bytes));
    return {true,"content ID assigned"};
}
Validation verify_content_id(const LearningRecord& record) {
    if(record.record_id.size()!=64u) return {false,"record_id must be a 64-character SHA-256 hex digest"};
    for(const char ch:record.record_id){
        const bool digit=ch>='0'&&ch<='9';
        const bool lower=ch>='a'&&ch<='f';
        if(!digit&&!lower) return {false,"record_id must use lowercase hexadecimal"};
    }
    LearningRecord copy=record;
    copy.record_id.clear();
    const auto result=assign_content_id(copy);
    if(!result.valid) return result;
    if(copy.record_id!=record.record_id) return {false,"record content does not match its SHA-256 ID"};
    return {true,"content ID verified"};
}
} // namespace mtbx::hi::learning
