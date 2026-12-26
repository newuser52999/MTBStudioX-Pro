#pragma once
#include "../local_llm_provider.hpp"
#include <map>
#include <functional>
#include <set>
#include <iostream>

namespace mtb::ai::direct {
namespace fs = std::filesystem;
using Entry = v2::KnowledgeEntry;
using Store = v2::EnhancedKnowledgeBase;
using local_llm_detail::JsonReader;
using Sink=std::function<void(const std::string&)>;
inline std::string quote(const std::string& value) {
    return "\"" + local_llm_detail::json_escape(value) + "\"";
}
inline bool clean(const std::string& value, bool optional = false) {
    if (!optional && value.find_first_not_of(" \t\r\n")==std::string::npos) return false;
    for (unsigned char c : value)
        if ((c<32 && c!='\t' && c!='\r' && c!='\n') || c==127) return false;
    return true;
}
struct Record {
    std::map<std::string,std::string> fields;
    std::vector<std::string> tags;
    long long parts=0;
    std::function<void(const Sink&)> replay;
    void stream(const Sink& emit)const{
        if(!parts){emit(json());return;}
        // The ordered map serializes content first. Only escape one block at a time.
        const std::string prefix="{\"content\":\"";
        emit(prefix);
        replay([&](const std::string& block){emit(local_llm_detail::json_escape(block));});
        emit(json().substr(prefix.size()+local_llm_detail::json_escape(fields.at("content")).size()));
    }
    std::string json() const {
        std::string out="{";
        for (const auto& f:fields) out+=quote(f.first)+":"+quote(f.second)+",";
        out+="\"tags\":[";
        for (std::size_t i=0;i<tags.size();++i) out+=(i?",":"")+quote(tags[i]);
        return out+"]}";
    }
    bool parse(const std::string& line) {
        if (!JsonReader(line).valid_document()) return false;
        JsonReader r(line);
        if (!r.consume_char('{')) return false;
        bool have_tags=false;
        std::set<std::string> unique;
        do {
            std::string key,value;
            if (!r.read_string(key)||!r.consume_char(':')) return false;
            if (key=="tags") {
                if (have_tags||!r.consume_char('[')) return false;
                have_tags=true;
                if (r.peek_non_ws()!=']') do {
                    if (!r.read_string(value)||!clean(value)||value.size()>128||tags.size()>=63) return false;
                    tags.push_back(value);
                    for (char& c:value) if (c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
                    if (!unique.insert(value).second) return false;
                } while (r.consume_char(','));
                if (!r.consume_char(']')) return false;
            } else if (fields.size()>=8||!r.read_string(value)||!clean(value,key=="evidence_ref")||
                       !fields.emplace(key,value).second) return false;
        } while (r.consume_char(','));
        if (!r.consume_char('}')||fields.size()!=8||!have_tags) return false;
        for (auto key:{"id","kind","schema","source_ref","title","summary","content","evidence_ref"})
            if (!fields.count(key)) return false;
        static const std::set<std::string> kinds={"formula","algorithm","source-reference",
            "benchmark","failure-lesson","design-decision"};
        return fields["schema"]=="mtb.knowledge.1" && kinds.count(fields["kind"]) &&
            fields["id"].size()<=185 && fields["title"].size()<=512 &&
            fields["source_ref"].size()<=2048 && fields["summary"].size()<=4096 &&
            fields["evidence_ref"].size()<=4096;
    }
    Entry entry(const std::string& domain) const {
        const auto& body=fields.at("content");
        const auto& summary=fields.at("summary");
        Entry e{"direct:"+fields.at("id"),domain,fields.at("title"),
            body+"\n\n"+summary+"\n\n"+fields.at("evidence_ref"),tags,fields.at("source_ref"),false,0,0};
        // Preserve the existing disk schema. Store byte counts to recover embedded newlines.
        e.tags.push_back((parts?"mtb.direct.2 ":"mtb.direct.1 ")+fields.at("kind")+" "+std::to_string(body.size())+" "+
                         std::to_string(summary.size())+(parts?" "+std::to_string(parts):""));
        return e;
    }
};
inline bool decode_entry(Entry e,Record& out,bool allow_parts=false) {
    if (e.id.rfind("direct:",0)!=0||e.tags.empty()) return false;
    const auto id=e.id.substr(7);
    std::istringstream meta(e.tags.back());
    std::string marker,kind;
    std::size_t n=0,m=0;
    if (!(meta>>marker>>kind>>n>>m)||n>65536||m>4096||
        n+m+4>e.content.size()) return false;
    out.parts=0;
    if(marker=="mtb.direct.2"){
        if(!allow_parts||!(meta>>out.parts)||out.parts<1)return false;
    }else if(marker!="mtb.direct.1")return false;
    e.tags.pop_back();
    out.fields={{"schema","mtb.knowledge.1"},{"kind",kind},{"id",id},{"title",e.title},
                {"content",e.content.substr(0,n)},{"summary",e.content.substr(n+2,m)},
                {"source_ref",e.source},{"evidence_ref",e.content.substr(n+m+4)}};
    out.tags=e.tags;
    return Record{}.parse(out.json());
}
inline bool export_one(const Store& db,const std::string& id,std::string& json) {
    Entry e;
    Record out;
    if(!db.copy_by_id("direct:"+id,e)||!decode_entry(std::move(e),out))return false;
    json=out.json();
    return true;
}
} // namespace mtb::ai::direct
