#include "mtbx/hi/ledger_retrieval_bridge.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string_view>

namespace mtbx::hi::knowledge {
namespace {
constexpr std::string_view kPrefix="MTBHI_LEDGER_V1|";
constexpr std::size_t kFieldCount=15u;

std::uint64_t fnv1a(std::string_view text) noexcept {
    std::uint64_t hash=14695981039346656037ull;
    for(char raw:text) {
        hash^=static_cast<std::uint64_t>(static_cast<unsigned char>(raw));
        hash*=1099511628211ull;
    }
    return hash;
}

int hex_value(char c) noexcept {
    if(c>='0'&&c<='9') return c-'0';
    if(c>='a'&&c<='f') return c-'a'+10;
    if(c>='A'&&c<='F') return c-'A'+10;
    return -1;
}

bool parse_checksum(std::string_view text,std::uint64_t& value) noexcept {
    if(text.size()!=16u) return false;
    value=0u;
    for(char c:text) {
        const int digit=hex_value(c);
        if(digit<0) return false;
        value=(value<<4u)|static_cast<std::uint64_t>(digit);
    }
    return true;
}

bool parse_unsigned(std::string_view text,std::uint64_t& value) noexcept {
    if(text.empty()) return false;
    value=0u;
    const auto result=std::from_chars(text.data(),text.data()+text.size(),value);
    return result.ec==std::errc{}&&result.ptr==text.data()+text.size();
}

bool parse_fields(std::string_view payload,
                  std::array<std::string_view,kFieldCount>& fields) noexcept {
    if(payload.size()<kPrefix.size()||payload.substr(0u,kPrefix.size())!=kPrefix) return false;
    std::size_t position=kPrefix.size();
    for(auto& field:fields) {
        const std::size_t colon=payload.find(':',position);
        if(colon==std::string_view::npos) return false;
        std::uint64_t length=0u;
        if(!parse_unsigned(payload.substr(position,colon-position),length)||
           length>static_cast<std::uint64_t>(payload.size())) return false;
        const std::size_t start=colon+1u;
        if(length>static_cast<std::uint64_t>(payload.size()-start)) return false;
        const std::size_t end=start+static_cast<std::size_t>(length);
        if(end>=payload.size()||payload[end]!='|') return false;
        field=payload.substr(start,static_cast<std::size_t>(length));
        position=end+1u;
    }
    return position==payload.size();
}

bool to_u8(std::string_view text,std::uint8_t& value) noexcept {
    std::uint64_t parsed=0u;
    if(!parse_unsigned(text,parsed)||parsed>255u) return false;
    value=static_cast<std::uint8_t>(parsed);
    return true;
}

bool to_u32(std::string_view text,std::uint32_t& value) noexcept {
    std::uint64_t parsed=0u;
    if(!parse_unsigned(text,parsed)||parsed>std::numeric_limits<std::uint32_t>::max()) return false;
    value=static_cast<std::uint32_t>(parsed);
    return true;
}

bool to_u64(std::string_view text,std::uint64_t& value) noexcept {
    return parse_unsigned(text,value);
}

bool parse_record(std::string_view line,learning::Record& record,
                  LedgerReadStatus& status,std::string& message) {
    const std::size_t marker=line.rfind('#');
    if(marker==std::string_view::npos||marker<kPrefix.size()) {
        status=LedgerReadStatus::InvalidRecord;
        message="missing checksum separator";
        return false;
    }
    std::uint64_t expected=0u;
    if(!parse_checksum(line.substr(marker+1u),expected)) {
        status=LedgerReadStatus::InvalidRecord;
        message="checksum must contain exactly 16 hexadecimal digits";
        return false;
    }
    const std::string_view payload=line.substr(0u,marker);
    if(fnv1a(payload)!=expected) {
        status=LedgerReadStatus::ChecksumMismatch;
        message="FNV-1a checksum mismatch";
        return false;
    }
    if(payload.substr(0u,kPrefix.size())!=kPrefix) {
        status=LedgerReadStatus::UnsupportedVersion;
        message="unsupported learning ledger schema";
        return false;
    }
    std::array<std::string_view,kFieldCount> fields{};
    if(!parse_fields(payload,fields)) {
        status=LedgerReadStatus::InvalidRecord;
        message="malformed length-prefixed ledger fields";
        return false;
    }
    std::uint32_t schema=0u;
    std::uint8_t outcome=0u,state=0u,correct=0u;
    if(!to_u32("1",schema)||!to_u8(fields[7],outcome)||!to_u8(fields[8],state)||
       !to_u64(fields[13],record.created_at_ns)||!to_u8(fields[14],correct)||correct>1u) {
        status=LedgerReadStatus::InvalidRecord;
        message="invalid numeric ledger field";
        return false;
    }
    record.schema_version=schema;
    record.record_id=std::string(fields[0]);
    record.algorithm_id=std::string(fields[1]);
    record.algorithm_version=std::string(fields[2]);
    record.workload_id=std::string(fields[3]);
    record.platform_id=std::string(fields[4]);
    record.evidence_ref=std::string(fields[5]);
    record.replacement_id=std::string(fields[6]);
    record.outcome=static_cast<learning::Outcome>(outcome);
    record.artifact_state=static_cast<learning::ArtifactState>(state);
    record.reason=std::string(fields[9]);
    record.lesson=std::string(fields[10]);
    record.limitations=std::string(fields[11]);
    record.restoration_condition=std::string(fields[12]);
    record.correctness_verified=correct==1u;
    if(!learning::valid(record)) {
        status=LedgerReadStatus::InvalidRecord;
        message="ledger record failed Patch 31 schema validation";
        return false;
    }
    return true;
}

Entry to_entry(const learning::Record& record) {
    Entry entry{};
    entry.id=record.record_id;
    entry.kind=(record.outcome==learning::Outcome::Rejected||
                record.outcome==learning::Outcome::Failed||
                record.outcome==learning::Outcome::Retired)
        ? Kind::FailureLesson : Kind::Algorithm;
    // Correctness evidence is not provenance review or licence approval.
    entry.trust=Trust::Unverified;
    entry.license=LicenseState::Unknown;
    entry.title=record.algorithm_id+" v"+record.algorithm_version;
    entry.summary=record.lesson;
    entry.content="Outcome: "+std::to_string(static_cast<unsigned int>(record.outcome))+
        ". Reason: "+record.reason+". Workload: "+record.workload_id+
        ". Platform: "+record.platform_id+". Limitations: "+record.limitations+
        ". Restoration condition: "+record.restoration_condition+
        ". Replacement: "+record.replacement_id;
    entry.tags={"learning-ledger",record.workload_id,record.platform_id};
    entry.evidence_ref=record.evidence_ref;
    entry.replacement_id=record.replacement_id;
    entry.correctness_passed=record.correctness_verified;
    entry.retired=record.artifact_state==learning::ArtifactState::Retired||
                  record.outcome==learning::Outcome::Retired;
    return entry;
}
} // namespace

LedgerReadResult load_learning_ledger(const std::string& path,LedgerReadLimits limits) {
    LedgerReadResult result{};
    struct AllOrErrorGuard {
        LedgerReadResult& value;
        ~AllOrErrorGuard() {
            if(value.status!=LedgerReadStatus::Ok) {
                value.entries.clear();
                value.records_loaded=0u;
            }
        }
    } guard{result};
    if(path.empty()||limits.maximum_file_bytes==0u||limits.maximum_record_bytes<kPrefix.size()+20u||
       limits.maximum_records==0u) {
        result.status=LedgerReadStatus::InvalidRecord;
        result.message="invalid path or zero/undersized reader limits";
        return result;
    }
    std::ifstream input(path,std::ios::binary);
    if(!input) {
        result.status=LedgerReadStatus::OpenError;
        result.message="could not open learning ledger";
        return result;
    }
    std::string line;
    line.reserve(std::min<std::size_t>(limits.maximum_record_bytes,4096u));
    std::size_t total_bytes=0u;
    bool oversized=false;
    char ch=0;
    while(input.get(ch)) {
        if(total_bytes==limits.maximum_file_bytes) {
            result.status=LedgerReadStatus::FileLimitExceeded;
            result.line_number=result.records_loaded+1u;
            result.message="learning ledger exceeds configured file byte limit";
            return result;
        }
        ++total_bytes;
        if(ch!='\n') {
            if(line.size()<limits.maximum_record_bytes) line.push_back(ch);
            else oversized=true;
            continue;
        }
        ++result.line_number;
        if(oversized) {
            result.status=LedgerReadStatus::RecordTooLarge;
            result.message="ledger record exceeds configured record byte limit";
            return result;
        }
        if(line.empty()) {
            result.status=LedgerReadStatus::InvalidRecord;
            result.message="empty ledger line";
            return result;
        }
        if(result.records_loaded>=limits.maximum_records) {
            result.status=LedgerReadStatus::RecordLimitExceeded;
            result.message="learning ledger exceeds configured record count";
            return result;
        }
        learning::Record record{};
        if(!parse_record(line,record,result.status,result.message)) return result;
        result.entries.push_back(to_entry(record));
        ++result.records_loaded;
        line.clear();
        oversized=false;
    }
    if(input.bad()) {
        result.status=LedgerReadStatus::IoError;
        result.message="I/O error while reading learning ledger";
        return result;
    }
    if(!line.empty()||oversized) {
        result.status=LedgerReadStatus::InvalidRecord;
        result.message="truncated final ledger record (missing newline)";
        return result;
    }
    return result;
}

const char* ledger_read_status_name(LedgerReadStatus status) noexcept {
    switch(status) {
        case LedgerReadStatus::Ok:return "Ok";
        case LedgerReadStatus::OpenError:return "OpenError";
        case LedgerReadStatus::FileLimitExceeded:return "FileLimitExceeded";
        case LedgerReadStatus::RecordLimitExceeded:return "RecordLimitExceeded";
        case LedgerReadStatus::RecordTooLarge:return "RecordTooLarge";
        case LedgerReadStatus::InvalidRecord:return "InvalidRecord";
        case LedgerReadStatus::ChecksumMismatch:return "ChecksumMismatch";
        case LedgerReadStatus::UnsupportedVersion:return "UnsupportedVersion";
        case LedgerReadStatus::IoError:return "IoError";
    }
    return "InvalidRecord";
}
} // namespace mtbx::hi::knowledge
