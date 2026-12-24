#include "mtbx/hi/knowledge_snapshot.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cstdio>
#endif

namespace mtbx::hi::knowledge {
namespace {
constexpr std::string_view kPrefix="MTBHI_KNOWLEDGE_V1|";
constexpr std::size_t kFixedFields=13u;

std::uint64_t fnv1a(std::string_view text) noexcept {
    std::uint64_t hash=14695981039346656037ull;
    for(char raw:text) {
        hash^=static_cast<std::uint64_t>(static_cast<unsigned char>(raw));
        hash*=1099511628211ull;
    }
    return hash;
}
void append_field(std::string& out,std::string_view value) {
    out+=std::to_string(value.size());
    out.push_back(':');
    out.append(value.data(),value.size());
    out.push_back('|');
}
std::string checksum_text(std::string_view payload) {
    constexpr char digits[]="0123456789abcdef";
    std::uint64_t hash=fnv1a(payload);
    std::string out(16u,'0');
    for(std::size_t i=0;i<16u;++i) {
        out[15u-i]=digits[static_cast<std::size_t>(hash&0x0fu)];
        hash>>=4u;
    }
    return out;
}
bool parse_u64(std::string_view text,std::uint64_t& value) noexcept {
    if(text.empty()) return false;
    const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    return parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size();
}
bool parse_checksum(std::string_view text,std::uint64_t& value) noexcept {
    if(text.size()!=16u) return false;
    value=0u;
    for(char c:text) {
        unsigned int digit=0u;
        if(c>='0'&&c<='9') digit=static_cast<unsigned int>(c-'0');
        else if(c>='a'&&c<='f') digit=static_cast<unsigned int>(c-'a'+10);
        else if(c>='A'&&c<='F') digit=static_cast<unsigned int>(c-'A'+10);
        else return false;
        value=(value<<4u)|static_cast<std::uint64_t>(digit);
    }
    return true;
}
bool parse_fields(std::string_view payload,std::vector<std::string_view>& fields) {
    if(payload.size()<kPrefix.size()||payload.substr(0u,kPrefix.size())!=kPrefix) return false;
    std::size_t pos=kPrefix.size();
    while(pos<payload.size()) {
        const std::size_t colon=payload.find(':',pos);
        if(colon==std::string_view::npos) return false;
        std::uint64_t length=0u;
        if(!parse_u64(payload.substr(pos,colon-pos),length)||
           length>static_cast<std::uint64_t>(payload.size())) return false;
        const std::size_t start=colon+1u;
        if(start>payload.size()||length>static_cast<std::uint64_t>(payload.size()-start)) return false;
        const std::size_t end=start+static_cast<std::size_t>(length);
        if(end>=payload.size()||payload[end]!='|') return false;
        fields.push_back(payload.substr(start,static_cast<std::size_t>(length)));
        pos=end+1u;
    }
    return true;
}
bool valid_limits(const SnapshotLimits& l) noexcept {
    return l.maximum_file_bytes>0u&&l.maximum_record_bytes>=kPrefix.size()+20u&&
        l.maximum_entries>0u&&l.maximum_tags_per_entry>0u;
}
bool encode(const Entry& e,const SnapshotLimits& limits,std::string& line) {
    if(!valid(e)||e.tags.size()>limits.maximum_tags_per_entry) return false;
    std::string payload(kPrefix);
    append_field(payload,e.id);
    append_field(payload,std::to_string(static_cast<unsigned int>(e.kind)));
    append_field(payload,std::to_string(static_cast<unsigned int>(e.trust)));
    append_field(payload,std::to_string(static_cast<unsigned int>(e.license)));
    append_field(payload,e.title);
    append_field(payload,e.summary);
    append_field(payload,e.content);
    append_field(payload,std::to_string(e.tags.size()));
    for(const auto& tag:e.tags) append_field(payload,tag);
    append_field(payload,e.evidence_ref);
    append_field(payload,e.source_ref);
    append_field(payload,e.replacement_id);
    append_field(payload,e.correctness_passed?"1":"0");
    append_field(payload,e.retired?"1":"0");
    if(payload.size()+17u>limits.maximum_record_bytes) return false;
    line=payload+"#"+checksum_text(payload)+"\n";
    return line.size()<=limits.maximum_record_bytes;
}
bool decode(std::string_view line,const SnapshotLimits& limits,Entry& entry,
            SnapshotStatus& status,std::string& message) {
    const std::size_t marker=line.rfind('#');
    if(marker==std::string_view::npos) {
        status=SnapshotStatus::InvalidRecord; message="missing checksum separator"; return false;
    }
    std::uint64_t expected=0u;
    if(!parse_checksum(line.substr(marker+1u),expected)) {
        status=SnapshotStatus::InvalidRecord; message="invalid checksum encoding"; return false;
    }
    const auto payload=line.substr(0u,marker);
    if(fnv1a(payload)!=expected) {
        status=SnapshotStatus::ChecksumMismatch; message="snapshot checksum mismatch"; return false;
    }
    if(payload.substr(0u,kPrefix.size())!=kPrefix) {
        status=SnapshotStatus::UnsupportedVersion; message="unsupported snapshot schema"; return false;
    }
    std::vector<std::string_view> fields;
    if(!parse_fields(payload,fields)||fields.size()<kFixedFields) {
        status=SnapshotStatus::InvalidRecord; message="malformed snapshot fields"; return false;
    }
    std::uint64_t kind=0u,trust=0u,license=0u,tag_count=0u,correct=0u,retired=0u;
    if(!parse_u64(fields[1],kind)||!parse_u64(fields[2],trust)||!parse_u64(fields[3],license)||
       !parse_u64(fields[7],tag_count)||tag_count>limits.maximum_tags_per_entry||
       tag_count>static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
        status=SnapshotStatus::InvalidRecord; message="invalid snapshot numeric field or tag count"; return false;
    }
    const std::size_t tags=static_cast<std::size_t>(tag_count);
    const std::size_t expected_fields=13u+tags;
    if(fields.size()!=expected_fields||!parse_u64(fields[11u+tags],correct)||
       !parse_u64(fields[12u+tags],retired)||
       kind>static_cast<std::uint64_t>(Kind::DesignDecision)||
       trust>static_cast<std::uint64_t>(Trust::Verified)||
       license>static_cast<std::uint64_t>(LicenseState::Incompatible)||correct>1u||retired>1u) {
        status=SnapshotStatus::InvalidRecord; message="snapshot enum, tag count or boolean out of range"; return false;
    }
    entry.id=std::string(fields[0]);
    entry.kind=static_cast<Kind>(kind);
    entry.trust=static_cast<Trust>(trust);
    entry.license=static_cast<LicenseState>(license);
    entry.title=std::string(fields[4]);
    entry.summary=std::string(fields[5]);
    entry.content=std::string(fields[6]);
    entry.tags.clear();
    for(std::size_t i=0;i<static_cast<std::size_t>(tag_count);++i)
        entry.tags.emplace_back(fields[8u+i]);
    const std::size_t tail=8u+static_cast<std::size_t>(tag_count);
    entry.evidence_ref=std::string(fields[tail]);
    entry.source_ref=std::string(fields[tail+1u]);
    entry.replacement_id=std::string(fields[tail+2u]);
    entry.correctness_passed=correct==1u;
    entry.retired=retired==1u;
    if(!valid(entry)) {
        status=SnapshotStatus::InvalidRecord; message="snapshot entry failed knowledge validation"; return false;
    }
    return true;
}
bool replace_file(const std::filesystem::path& temporary,const std::filesystem::path& destination) {
#ifdef _WIN32
    return MoveFileExW(temporary.c_str(),destination.c_str(),
        MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    return std::rename(temporary.c_str(),destination.c_str())==0;
#endif
}
} // namespace

SnapshotResult load_snapshot(const std::string& path,SnapshotLimits limits) {
    SnapshotResult result{};
    if(path.empty()||!valid_limits(limits)) {
        result.status=SnapshotStatus::InvalidInput; result.message="invalid path or snapshot limits"; return result;
    }
    std::ifstream input(std::filesystem::u8path(path),std::ios::binary);
    if(!input) { result.status=SnapshotStatus::OpenError; result.message="could not open knowledge snapshot"; return result; }
    std::string line;
    line.reserve(std::min<std::size_t>(limits.maximum_record_bytes,4096u));
    std::size_t total=0u;
    bool oversized=false;
    std::unordered_set<std::string> ids;
    char ch=0;
    while(input.get(ch)) {
        if(total==limits.maximum_file_bytes) {
            result.status=SnapshotStatus::FileLimitExceeded; result.message="snapshot file byte limit exceeded"; break;
        }
        ++total;
        if(ch!='\n') {
            if(line.size()<limits.maximum_record_bytes) line.push_back(ch);
            else oversized=true;
            continue;
        }
        ++result.line_number;
        if(oversized) { result.status=SnapshotStatus::RecordTooLarge; result.message="snapshot record too large"; break; }
        if(result.entries.size()>=limits.maximum_entries) {
            result.status=SnapshotStatus::RecordLimitExceeded; result.message="snapshot entry count limit exceeded"; break;
        }
        Entry entry{};
        if(!decode(line,limits,entry,result.status,result.message)) break;
        if(!ids.insert(entry.id).second) {
            result.status=SnapshotStatus::DuplicateId; result.message="duplicate knowledge entry id"; break;
        }
        result.entries.push_back(std::move(entry));
        ++result.entries_processed;
        line.clear(); oversized=false;
    }
    if(result.status==SnapshotStatus::Ok) {
        if(input.bad()) { result.status=SnapshotStatus::OpenError; result.message="snapshot read I/O error"; }
        else if(oversized||!line.empty()) { result.status=SnapshotStatus::InvalidRecord; result.message="truncated final snapshot record"; }
    }
    if(result.status!=SnapshotStatus::Ok) { result.entries.clear(); result.entries_processed=0u; }
    return result;
}

SnapshotStatus save_snapshot(const std::string& path,const std::vector<Entry>& entries,
                             SnapshotLimits limits) noexcept {
    if(path.empty()||!valid_limits(limits)||entries.size()>limits.maximum_entries)
        return SnapshotStatus::InvalidInput;
    try {
        const auto destination=std::filesystem::u8path(path);
        auto temporary=destination;
        temporary+=std::filesystem::path(".tmp");
        std::unordered_set<std::string> ids;
        std::ofstream output(temporary,std::ios::binary|std::ios::trunc);
        if(!output) return SnapshotStatus::WriteError;
        std::size_t total=0u;
        for(const auto& entry:entries) {
            if(!ids.insert(entry.id).second) { output.close(); std::error_code ec; std::filesystem::remove(temporary,ec); return SnapshotStatus::DuplicateId; }
            std::string line;
            if(!encode(entry,limits,line)) { output.close(); std::error_code ec; std::filesystem::remove(temporary,ec); return SnapshotStatus::InvalidRecord; }
            if(line.size()>limits.maximum_file_bytes-total) {
                output.close(); std::error_code ec; std::filesystem::remove(temporary,ec); return SnapshotStatus::FileLimitExceeded;
            }
            total+=line.size();
            output.write(line.data(),static_cast<std::streamsize>(line.size()));
            if(!output.good()) { output.close(); std::error_code ec; std::filesystem::remove(temporary,ec); return SnapshotStatus::WriteError; }
        }
        output.flush();
        if(!output.good()) { output.close(); std::error_code ec; std::filesystem::remove(temporary,ec); return SnapshotStatus::WriteError; }
        output.close();
        if(!output.good()) { std::error_code ec; std::filesystem::remove(temporary,ec); return SnapshotStatus::WriteError; }
        if(!replace_file(temporary,destination)) { std::error_code ec; std::filesystem::remove(temporary,ec); return SnapshotStatus::ReplaceError; }
        return SnapshotStatus::Ok;
    } catch(...) { return SnapshotStatus::WriteError; }
}

const char* snapshot_status_name(SnapshotStatus status) noexcept {
    switch(status) {
        case SnapshotStatus::Ok:return "Ok";
        case SnapshotStatus::InvalidInput:return "InvalidInput";
        case SnapshotStatus::OpenError:return "OpenError";
        case SnapshotStatus::FileLimitExceeded:return "FileLimitExceeded";
        case SnapshotStatus::RecordLimitExceeded:return "RecordLimitExceeded";
        case SnapshotStatus::RecordTooLarge:return "RecordTooLarge";
        case SnapshotStatus::InvalidRecord:return "InvalidRecord";
        case SnapshotStatus::ChecksumMismatch:return "ChecksumMismatch";
        case SnapshotStatus::UnsupportedVersion:return "UnsupportedVersion";
        case SnapshotStatus::DuplicateId:return "DuplicateId";
        case SnapshotStatus::WriteError:return "WriteError";
        case SnapshotStatus::ReplaceError:return "ReplaceError";
    }
    return "InvalidRecord";
}
} // namespace mtbx::hi::knowledge
