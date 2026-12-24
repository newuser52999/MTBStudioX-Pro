#include "mtbx/hi/learning_journal.hpp"
#include <array>
#include <bit>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>

namespace mtbx::hi::learning {
namespace {
constexpr std::array<char, 4> kMagic{'M','T','B','L'};
constexpr std::uint16_t kFormatVersion = 1;
constexpr std::uint32_t kMaxPayload = 1024u * 1024u;
constexpr std::size_t kHeaderSize = 16u;

void put_u8(std::vector<std::uint8_t>& out, std::uint8_t v) { out.push_back(v); }
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    for (unsigned i=0; i<2u; ++i) out.push_back(static_cast<std::uint8_t>((v >> (i*8u)) & 0xffu));
}
void put_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (unsigned i=0; i<4u; ++i) out.push_back(static_cast<std::uint8_t>((v >> (i*8u)) & 0xffu));
}
void put_u64(std::vector<std::uint8_t>& out, std::uint64_t v) {
    for (unsigned i=0; i<8u; ++i) out.push_back(static_cast<std::uint8_t>((v >> (i*8u)) & 0xffu));
}
bool get_u8(const std::vector<std::uint8_t>& in, std::size_t& p, std::uint8_t& v) {
    if (p >= in.size()) return false; v=in[p++]; return true;
}
bool get_u32(const std::vector<std::uint8_t>& in, std::size_t& p, std::uint32_t& v) {
    if (in.size()-p < 4u) return false; v=0;
    for(unsigned i=0;i<4u;++i) v |= static_cast<std::uint32_t>(in[p++]) << (i*8u);
    return true;
}
bool get_u64(const std::vector<std::uint8_t>& in, std::size_t& p, std::uint64_t& v) {
    if (in.size()-p < 8u) return false; v=0;
    for(unsigned i=0;i<8u;++i) v |= static_cast<std::uint64_t>(in[p++]) << (i*8u);
    return true;
}
bool put_string(std::vector<std::uint8_t>& out, const std::string& s) {
    if (s.size() > 65535u) return false;
    put_u16(out, static_cast<std::uint16_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end()); return true;
}
bool get_string(const std::vector<std::uint8_t>& in, std::size_t& p, std::string& s) {
    if (in.size()-p < 2u) return false;
    const std::uint16_t n=static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[p]) |
        static_cast<std::uint16_t>(static_cast<std::uint16_t>(in[p+1u]) << 8u));
    p+=2u; if (in.size()-p < n) return false;
    s.assign(reinterpret_cast<const char*>(in.data()+p), n); p+=n; return true;
}
std::uint32_t checksum(const std::vector<std::uint8_t>& bytes) {
    std::uint32_t h=2166136261u;
    for(const auto b:bytes) { h ^= b; h *= 16777619u; }
    return h;
}
bool encode(const LearningRecord& r, std::vector<std::uint8_t>& out) {
    const std::string* fields[] = {&r.record_id,&r.algorithm_name,&r.algorithm_version,
        &r.source_commit_or_hash,&r.workload,&r.environment,&r.expected_result,
        &r.observed_result,&r.reproduction_reference,&r.root_cause,&r.useful_lesson,
        &r.limitations,&r.licence,&r.author_or_source,&r.measurement.metric,&r.measurement.unit};
    put_u32(out,r.schema_version);
    for(const auto* field:fields) if(!put_string(out,*field)) return false;
    put_u8(out,static_cast<std::uint8_t>(r.outcome));
    put_u8(out,static_cast<std::uint8_t>(r.failure_class));
    put_u8(out,static_cast<std::uint8_t>(r.evidence));
    put_u64(out,std::bit_cast<std::uint64_t>(r.root_cause_confidence));
    put_u64(out,std::bit_cast<std::uint64_t>(r.measurement.value));
    put_u32(out,r.measurement.sample_count);
    return out.size() <= kMaxPayload;
}
bool decode(const std::vector<std::uint8_t>& in, LearningRecord& r) {
    std::size_t p=0; std::uint32_t schema=0;
    if(!get_u32(in,p,schema)) return false; r.schema_version=schema;
    std::string* fields[] = {&r.record_id,&r.algorithm_name,&r.algorithm_version,
        &r.source_commit_or_hash,&r.workload,&r.environment,&r.expected_result,
        &r.observed_result,&r.reproduction_reference,&r.root_cause,&r.useful_lesson,
        &r.limitations,&r.licence,&r.author_or_source,&r.measurement.metric,&r.measurement.unit};
    for(auto* field:fields) if(!get_string(in,p,*field)) return false;
    std::uint8_t outcome=0, failure=0, evidence=0; std::uint64_t confidence=0, value=0;
    if(!get_u8(in,p,outcome)||!get_u8(in,p,failure)||!get_u8(in,p,evidence)||
       !get_u64(in,p,confidence)||!get_u64(in,p,value)||!get_u32(in,p,r.measurement.sample_count)) return false;
    if(p!=in.size()) return false;
    if(outcome>static_cast<std::uint8_t>(Outcome::Mixed) ||
       failure>static_cast<std::uint8_t>(FailureClass::Other) ||
       evidence>static_cast<std::uint8_t>(EvidenceKind::Verified)) return false;
    r.outcome=static_cast<Outcome>(outcome); r.failure_class=static_cast<FailureClass>(failure);
    r.evidence=static_cast<EvidenceKind>(evidence);
    r.root_cause_confidence=std::bit_cast<double>(confidence);
    r.measurement.value=std::bit_cast<double>(value);
    return validate(r).valid;
}
std::array<std::uint8_t,kHeaderSize> make_header(const std::vector<std::uint8_t>& payload) {
    std::array<std::uint8_t,kHeaderSize> h{};
    for(std::size_t i=0;i<kMagic.size();++i) h[i]=static_cast<std::uint8_t>(kMagic[i]);
    h[4]=static_cast<std::uint8_t>(kFormatVersion); h[5]=0u;
    const auto n=static_cast<std::uint32_t>(payload.size());
    for(unsigned i=0;i<4u;++i) h[8u+i]=static_cast<std::uint8_t>((n>>(i*8u))&0xffu);
    const auto sum=checksum(payload);
    for(unsigned i=0;i<4u;++i) h[12u+i]=static_cast<std::uint8_t>((sum>>(i*8u))&0xffu);
    return h;
}
}
LearningJournal::LearningJournal(std::filesystem::path path):path_(std::move(path)) {}
Validation LearningJournal::append(const LearningRecord& record) {
    const auto valid=validate(record); if(!valid.valid) return valid;
    std::vector<std::uint8_t> payload; if(!encode(record,payload)) return {false,"record exceeds journal bounds"};
    const auto header=make_header(payload);
    std::ofstream out(path_,std::ios::binary|std::ios::app);
    if(!out) return {false,"cannot open journal for append"};
    out.write(reinterpret_cast<const char*>(header.data()),static_cast<std::streamsize>(header.size()));
    out.write(reinterpret_cast<const char*>(payload.data()),static_cast<std::streamsize>(payload.size()));
    out.flush(); if(!out) return {false,"journal append or flush failed"};
    return {true,"record appended"};
}
JournalReadResult LearningJournal::read_all() const {
    JournalReadResult result{}; std::ifstream in(path_,std::ios::binary);
    if(!in) { result.clean_end=!std::filesystem::exists(path_); return result; }
    for(;;) {
        std::array<std::uint8_t,kHeaderSize> h{};
        in.read(reinterpret_cast<char*>(h.data()),static_cast<std::streamsize>(h.size()));
        const auto got=in.gcount();
        if(got==0 && in.eof()) break;
        if(got!=static_cast<std::streamsize>(h.size())) { result.clean_end=false; break; }
        bool magic_ok=true;
        for(std::size_t i=0;i<kMagic.size();++i) magic_ok = magic_ok && h[i]==static_cast<std::uint8_t>(kMagic[i]);
        const auto version=static_cast<std::uint16_t>(h[4]) | static_cast<std::uint16_t>(static_cast<std::uint16_t>(h[5])<<8u);
        std::uint32_t n=0, expected=0;
        for(unsigned i=0;i<4u;++i) { n |= static_cast<std::uint32_t>(h[8u+i])<<(i*8u); expected |= static_cast<std::uint32_t>(h[12u+i])<<(i*8u); }
        if(!magic_ok || version!=kFormatVersion || n>kMaxPayload) { result.clean_end=false; break; }
        std::vector<std::uint8_t> payload(n);
        in.read(reinterpret_cast<char*>(payload.data()),static_cast<std::streamsize>(payload.size()));
        if(in.gcount()!=static_cast<std::streamsize>(payload.size()) || checksum(payload)!=expected) { result.clean_end=false; break; }
        LearningRecord record{};
        if(!decode(payload,record)) { result.clean_end=false; break; }
        result.records.push_back(std::move(record));
        result.valid_bytes += static_cast<std::uintmax_t>(kHeaderSize)+n;
    }
    return result;
}
} // namespace mtbx::hi::learning
