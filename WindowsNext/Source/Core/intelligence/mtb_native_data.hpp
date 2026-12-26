#pragma once
#include "direct_record.hpp"
#include "mtb_native_sql.hpp"
#include "mtb_native_codec.hpp"
#include <list>

namespace mtb::ai::native_data {
namespace detail=v2::learning_detail;
inline std::string checksum(std::string_view bytes){
    return detail::hex64(detail::fnv1a64(bytes));
}

inline std::string fingerprint(const direct::Entry& e){
    // Direct records cannot contain NUL. Delimit every field to preserve boundaries.
    std::string fields=e.id+'\0'+e.domain+'\0'+e.title+'\0'+e.source+'\0'+e.content;
    for(const auto& tag:e.tags){fields.push_back('\0');fields+=tag;}
    return checksum(fields);
}

// A disposable projection of the checked knowledge snapshot. No model or transport.
// Each panel owns one session. The source must outlive the session.
class Engine {
    const direct::Store& source_;
    std::unique_ptr<Database> disk_;
    std::map<std::string,std::string> expected_;
    struct Hot {std::string id,json;};
    std::list<Hot> hot_;
    std::size_t used_=0,budget_=256*1024,misses_=0;
    void trim(){
        while(used_>budget_&&!hot_.empty()){
            used_-=hot_.back().json.size();
            hot_.pop_back();
        }
    }
    void remember(const std::string& id,const std::string& json){
        hot_.push_front({id,json});
        used_+=json.size();
        trim();
    }
    void write(direct::Record row,const std::string& scope,const std::string& digest){
        auto& db=*disk_;
        const auto& id=row.fields.at("id");
        const auto& content=row.fields.at("content");
        const auto packed=codec::pack(content),key=checksum(content);
        // Bound the index even for adversarial text with thousands of unique terms.
        std::map<std::string,int> score;
        auto add=[&](const std::string& text,int weight){
            for(const auto& term:detail::terms(text)){
                if(term.size()>96||(score.size()>=512&&!score.count(term)))continue;
                score[term]=std::min(1000,score[term]+weight);
            }
        };
        add(id,12);add(row.fields.at("title"),10);
        for(const auto& tag:row.tags)add(tag,5);
        add(row.fields.at("summary"),3);add(content,1);
        // A checksum only narrows the lookup. Compare exact bytes before reuse.
        auto find=db.query("SELECT oid FROM objects WHERE digest=? AND packed=?");
        find.bind(1,key).bind(2,packed);
        int oid=0;
        if(find.next())oid=find.number(0);
        else{
            db.query("INSERT INTO objects(digest,packed,n) VALUES(?,?,?)")
                .bind(1,key).bind(2,packed).bind(3,static_cast<int>(content.size())).run();
            auto last=db.query("SELECT last_insert_rowid()");
            if(!last.next())throw std::runtime_error("Object insertion failed");
            oid=last.number(0);
        }
        row.fields["content"]="_";
        db.query("INSERT OR REPLACE INTO refs(id,scope,oid,meta,digest) VALUES(?,?,?,?,?)")
            .bind(1,id).bind(2,scope).bind(3,oid).bind(4,row.json()).bind(5,digest).run();
        db.query("DELETE FROM terms WHERE id=?").bind(1,id).run();
        auto insert=db.query("INSERT INTO terms(id,word,weight) VALUES(?,?,?)");
        for(const auto& term:score)
            insert.bind(1,id).bind(2,term.first).bind(3,term.second).run();
        ++writes;
    }
    void reconcile(){
        auto& db=*disk_;
        db.exec("PRAGMA trusted_schema=OFF");
        db.exec("PRAGMA synchronous=FULL");
        db.exec("PRAGMA journal_mode=DELETE");
        db.exec("PRAGMA cache_size=-2048");
        auto mapping=db.query("PRAGMA mmap_size=16777216");
        if(mapping.next())mapped_bytes=mapping.number(0);
        mapping.run();
        db.exec("BEGIN IMMEDIATE");
        db.exec("CREATE TABLE IF NOT EXISTS objects(oid INTEGER PRIMARY KEY,digest BLOB,packed BLOB,n INTEGER)");
        db.exec("CREATE INDEX IF NOT EXISTS by_digest ON objects(digest)");
        db.exec("CREATE TABLE IF NOT EXISTS refs(id BLOB PRIMARY KEY,scope BLOB,oid INTEGER,meta BLOB,digest BLOB)");
        db.exec("CREATE TABLE IF NOT EXISTS terms(id BLOB,word BLOB,weight INTEGER,PRIMARY KEY(id,word)) WITHOUT ROWID");
        db.exec("CREATE INDEX IF NOT EXISTS by_word ON terms(word)");
        std::map<std::string,std::string> previous;
        auto old=db.query("SELECT id,digest FROM refs");
        while(old.next()){
            if(previous.size()>=8192)throw std::runtime_error("Index limit");
            previous.emplace(old.bytes(0),old.bytes(1));
        }
        source_.visit_direct([&](const direct::Entry& e){
            const auto id=e.id.substr(7);
            const auto stamp=fingerprint(e);
            auto it=previous.find(id);
            if(it==previous.end()||it->second!=stamp){
                direct::Record row;
                if(!direct::decode_entry(e,row))return;
                write(std::move(row),e.domain,stamp);
            }
            expected_[id]=stamp;
            if(it!=previous.end())previous.erase(it);
        });
        for(const auto& item:previous){
            db.query("DELETE FROM terms WHERE id=?").bind(1,item.first).run();
            db.query("DELETE FROM refs WHERE id=?").bind(1,item.first).run();
        }
        if(writes||!previous.empty())
            db.exec("DELETE FROM objects WHERE oid NOT IN (SELECT oid FROM refs)");
        db.exec("COMMIT");
    }
    bool read_disk(const std::string& id,std::string& json){
        const auto expected=expected_.find(id);
        if(expected==expected_.end())return false;
        auto q=disk_->query("SELECT meta,packed,n,objects.digest,scope FROM refs JOIN objects USING(oid) WHERE id=?");
        q.bind(1,id);
        if(!q.next())return false;
        direct::Record row;
        const auto meta=q.bytes(0);
        if(!row.parse(meta))return false;
        auto content=codec::unpack(q.bytes(1),static_cast<std::size_t>(q.number(2)));
        if(checksum(content)!=q.bytes(3))return false;
        row.fields["content"]=std::move(content);
        auto candidate=row.json();
        if(fingerprint(row.entry(q.bytes(4)))!=expected->second||row.fields.at("id")!=id)return false;
        json=std::move(candidate);
        return true;
    }
public:
    std::size_t writes=0,hits=0,disk_reads=0,fallbacks=0;
    int mapped_bytes=0;
    Engine(const std::filesystem::path& dir,const direct::Store& source):source_(source){
        try{
            disk_=std::make_unique<Database>(dir/"mtb-native-v1.sqlite");
            reconcile();
        }catch(const std::exception&){
            // Closing rolls back any unfinished index transaction.
            disk_.reset();
        }
    }
    bool indexed()const{return disk_!=nullptr;}
    std::size_t budget()const{return budget_;}
    bool get(const std::string& id,std::string& json){
        for(auto it=hot_.begin();it!=hot_.end();++it)if(it->id==id){
            ++hits;
            budget_=std::min<std::size_t>(2*1024*1024,budget_+65536);
            hot_.splice(hot_.begin(),hot_,it);
            json=hot_.front().json;
            return true;
        }
        if(++misses_%16==0)budget_=std::max<std::size_t>(256*1024,budget_/2);
        if(disk_)try{
            if(read_disk(id,json)){++disk_reads;remember(id,json);return true;}
        }catch(const std::exception&){}
        ++fallbacks;
        if(!direct::export_one(source_,id,json))return false;
        remember(id,json);
        return true;
    }
    // Ranked IDs only. Materialize a selected body with get(), never the whole result set.
    std::vector<std::string> search(const std::string& query,const std::string& scope=""){
        if(!disk_)throw std::runtime_error("Native index unavailable");
        auto words=detail::unique_terms(query);
        if(words.empty())return {};
        if(words.size()>16)words.resize(16);
        std::string sql="SELECT id FROM terms JOIN refs USING(id) WHERE word IN (?";
        for(std::size_t i=1;i<words.size();++i)sql+=",?";
        sql+=")";
        if(!scope.empty())sql+=" AND scope IN (?,?)";
        sql+=" GROUP BY id ORDER BY COUNT(*) DESC,SUM(weight) DESC,id LIMIT 100";
        auto q=disk_->query(sql.c_str());
        int slot=1;
        for(const auto& word:words)q.bind(slot++,word);
        if(!scope.empty()){q.bind(slot++,scope);q.bind(slot,"shared");}
        std::vector<std::string> ids;
        while(q.next()){
            auto id=q.bytes(0);
            if(expected_.count(id))ids.push_back(std::move(id));
        }
        return ids;
    }
};
} // namespace mtb::ai::native_data
