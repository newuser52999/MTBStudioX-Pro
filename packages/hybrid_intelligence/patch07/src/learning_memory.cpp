#include "mtbx/hi/learning_memory.hpp"
#include <cmath>
#include <cstring>
#include <utility>
#include <fstream>
#include <limits>
#include <type_traits>
namespace mtbx::hi::patch07 {
namespace {
constexpr std::uint32_t kMagic=0x374C424Du; // MBL7
constexpr std::uint32_t kMaxPayload=1024u*1024u;
std::uint64_t hash_bytes(const std::string& s) noexcept {
    std::uint64_t h=14695981039346656037ull;
    for(char c:s){h^=static_cast<unsigned char>(c);h*=1099511628211ull;} return h;
}
template<class T> void put(std::string& out,T value){
    static_assert(std::is_integral_v<T>);
    for(std::size_t i=0;i<sizeof(T);++i) out.push_back(static_cast<char>((static_cast<std::uint64_t>(value)>>(i*8u))&0xffu));
}
template<class T> bool get(const std::string& in,std::size_t& pos,T& value){
    static_assert(std::is_integral_v<T>);
    if(pos+sizeof(T)>in.size()) return false;
    std::uint64_t v=0;
    for(std::size_t i=0;i<sizeof(T);++i) v|=static_cast<std::uint64_t>(static_cast<unsigned char>(in[pos++]))<<(i*8u);
    value=static_cast<T>(v); return true;
}
void put_string(std::string& out,const std::string& s){put<std::uint32_t>(out,static_cast<std::uint32_t>(s.size()));out.append(s);}
bool get_string(const std::string& in,std::size_t& p,std::string& s){
    std::uint32_t n=0;if(!get(in,p,n)||n>kMaxPayload||p+n>in.size())return false;
    s.assign(in.data()+p,n);p+=n;return true;
}
void put_double(std::string& out,double d){
    static_assert(sizeof(double)==sizeof(std::uint64_t));
    std::uint64_t bits=0;std::memcpy(&bits,&d,sizeof(bits));put(out,bits);
}
bool get_double(const std::string& in,std::size_t& p,double& d){
    std::uint64_t bits=0;if(!get(in,p,bits))return false;__builtin_memcpy(&d,&bits,sizeof(d));return true;
}
std::string encode(const LearningRecord& r){
    std::string p;
    const std::string* fields[]={&r.record_id,&r.domain,&r.subject_id,&r.observation,&r.hypothesis,
        &r.reason_for_outcome,&r.generalizable_lesson,&r.evidence_reference,&r.evaluator_version};
    for(const auto* f:fields)put_string(p,*f);
    put_double(p,r.baseline_quality);put_double(p,r.candidate_quality);
    put_double(p,r.baseline_latency_ms);put_double(p,r.candidate_latency_ms);
    put<std::uint8_t>(p,r.evidence_verified?1u:0u);put<std::uint8_t>(p,r.lesson_reviewed?1u:0u);
    put<std::uint8_t>(p,r.privacy_reviewed?1u:0u);put<std::uint8_t>(p,static_cast<std::uint8_t>(r.model_use));
    return p;
}
bool decode(const std::string& p,LearningRecord& r){
    std::size_t pos=0;std::string* fields[]={&r.record_id,&r.domain,&r.subject_id,&r.observation,&r.hypothesis,
        &r.reason_for_outcome,&r.generalizable_lesson,&r.evidence_reference,&r.evaluator_version};
    for(auto* f:fields)if(!get_string(p,pos,*f))return false;
    std::uint8_t evidence=0,reviewed=0,privacy=0,use=0;
    if(!get_double(p,pos,r.baseline_quality)||!get_double(p,pos,r.candidate_quality)||
       !get_double(p,pos,r.baseline_latency_ms)||!get_double(p,pos,r.candidate_latency_ms)||
       !get(p,pos,evidence)||!get(p,pos,reviewed)||!get(p,pos,privacy)||!get(p,pos,use)||pos!=p.size()||
       evidence>1u||reviewed>1u||privacy>1u||use>2u)return false;
    r.evidence_verified=evidence!=0u;r.lesson_reviewed=reviewed!=0u;r.privacy_reviewed=privacy!=0u;
    r.model_use=static_cast<ModelUse>(use);return valid_record(r);
}
}
bool valid_record(const LearningRecord& r) noexcept {
    return !r.record_id.empty()&&!r.domain.empty()&&!r.subject_id.empty()&&
      !r.observation.empty()&&!r.reason_for_outcome.empty()&&!r.evidence_reference.empty()&&
      std::isfinite(r.baseline_quality)&&r.baseline_quality>=0.0&&r.baseline_quality<=1.0&&
      std::isfinite(r.candidate_quality)&&r.candidate_quality>=0.0&&r.candidate_quality<=1.0&&
      std::isfinite(r.baseline_latency_ms)&&r.baseline_latency_ms>=0.0&&
      std::isfinite(r.candidate_latency_ms)&&r.candidate_latency_ms>=0.0&&
      static_cast<std::uint8_t>(r.model_use)<=2u;
}
bool append_record(const std::string& path,const LearningRecord& r) noexcept {
    try{
        if(path.empty()||!valid_record(r))return false;
        const std::string payload=encode(r);if(payload.empty()||payload.size()>kMaxPayload)return false;
        std::ofstream f(path,std::ios::binary|std::ios::app);if(!f)return false;
        const std::uint32_t n=static_cast<std::uint32_t>(payload.size());
        const std::uint64_t sum=hash_bytes(payload);
        std::string header;put(header,kMagic);put(header,n);put(header,sum);
        f.write(header.data(),static_cast<std::streamsize>(header.size()));
        f.write(payload.data(),static_cast<std::streamsize>(payload.size()));f.flush();
        return f.good();
    }catch(...){return false;}
}
LoadResult load_records(const std::string& path) noexcept {
    LoadResult out{};
    try{
        std::ifstream f(path,std::ios::binary);if(!f)return out;
        for(;;){
            std::string header(16,'\0');f.read(&header[0],16);
            if(f.gcount()==0)break;
            if(f.gcount()!=16){out.truncated_tail=true;++out.rejected_records;break;}
            std::size_t hp=0;std::uint32_t magic=0,n=0;std::uint64_t sum=0;
            if(!get(header,hp,magic)||!get(header,hp,n)||!get(header,hp,sum)||magic!=kMagic||n==0u||n>kMaxPayload){
                ++out.rejected_records;out.truncated_tail=true;break;
            }
            std::string payload(n,'\0');f.read(&payload[0],static_cast<std::streamsize>(n));
            if(static_cast<std::uint32_t>(f.gcount())!=n){++out.rejected_records;out.truncated_tail=true;break;}
            LearningRecord r{};
            if(hash_bytes(payload)!=sum||!decode(payload,r)){++out.rejected_records;continue;}
            out.records.push_back(std::move(r));++out.valid_records;
        }
    }catch(...){out.truncated_tail=true;++out.rejected_records;}
    return out;
}
std::vector<LearningRecord> curated_model_records(const LoadResult& loaded){
    std::vector<LearningRecord> out;
    for(const auto& r:loaded.records)
        if(r.evidence_verified&&r.lesson_reviewed&&r.privacy_reviewed&&
           r.model_use!=ModelUse::None&&!r.generalizable_lesson.empty())out.push_back(r);
    return out;
}
} // namespace mtbx::hi::patch07
