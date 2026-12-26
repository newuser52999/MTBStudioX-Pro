#pragma once
#include "../local_ai_startup.hpp"
#include <map>
#include <set>
#include <iostream>

namespace mtb::ai::direct {
namespace fs = std::filesystem;
using Entry = v2::KnowledgeEntry;
using Store = v2::EnhancedKnowledgeBase;
using local_llm_detail::JsonReader;
constexpr std::size_t max_bytes = 4194304;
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
        e.tags.push_back("mtb.direct.1 "+fields.at("kind")+" "+std::to_string(body.size())+" "+
                         std::to_string(summary.size()));
        return e;
    }
};
inline bool export_one(const Store& db,const std::string& id,std::string& json) {
    Entry e;
    if (!db.copy_by_id("direct:"+id,e)||e.tags.empty()) return false;
    std::istringstream meta(e.tags.back());
    std::string marker,kind;
    std::size_t n=0,m=0;
    if (!(meta>>marker>>kind>>n>>m)||marker!="mtb.direct.1"||n>65536||m>4096||
        n+m+4>e.content.size()) return false;
    e.tags.pop_back();
    Record out;
    out.fields={{"schema","mtb.knowledge.1"},{"kind",kind},{"id",id},{"title",e.title},
                {"content",e.content.substr(0,n)},{"summary",e.content.substr(n+2,m)},
                {"source_ref",e.source},{"evidence_ref",e.content.substr(n+m+4)}};
    out.tags=e.tags;
    json=out.json();
    return Record{}.parse(json);
}
inline bool parse_batch(const std::string& bytes,std::vector<Record>& rows) {
    rows.clear();
    if (bytes.empty()||bytes.size()>max_bytes) return false;
    std::istringstream lines(bytes);
    std::string line;
    std::set<std::string> ids;
    while (std::getline(lines,line)) {
        Record row;
        if (rows.size()>=256||!row.parse(line)||!ids.insert(row.fields.at("id")).second) return false;
        rows.push_back(std::move(row));
    }
    return !rows.empty();
}
inline std::shared_ptr<Store> save_reviewed(const fs::path& directory,const std::string& domain,
                                            const std::vector<Record>& rows) {
    if (directory.empty()||rows.empty()||rows.size()>256) return {};
    const auto path=directory/"knowledge.mtbknowledge";
    fs::create_directories(directory);
    const auto lock=directory/".direct-import.lock";
    if (!fs::create_directory(lock)) return {};
    struct Unlock { fs::path path; ~Unlock(){std::error_code ec;fs::remove(path,ec);} } unlock{lock};
    std::shared_ptr<Store> db;
    const auto state=startup::load_store(path,db);
    if (state==startup::StoreStatus::Missing) db=std::make_shared<Store>();
    else if (state!=startup::StoreStatus::Loaded) return {};
    for (const auto& row:rows) {
        auto e=row.entry(domain);
        Entry previous;
        if (db->copy_by_id(e.id,previous)||!db->upsert(e)) return {};
    }
    return db->save_to_file(path)?db:nullptr;
}
inline bool import_batch(const fs::path& directory,const std::string& domain,
                         const std::string& bytes,std::istream& answers,std::ostream& preview) {
    std::vector<Record> rows;
    if (directory.empty()||!parse_batch(bytes,rows)) return false;
    for (const auto& row:rows) {
        preview<<row.json()<<"\n";
    }
    preview<<"Import entire batch as unverified references into "<<domain<<"? [y/N] "<<std::flush;
    std::string answer;
    if (!std::getline(answers,answer)||(answer!="y"&&answer!="Y")) return false;
    return save_reviewed(directory,domain,rows)!=nullptr;
}
} // namespace mtb::ai::direct
