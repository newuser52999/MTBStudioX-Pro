#pragma once
#include "direct_record.hpp"
#include "mtb_native_sql.hpp"
#include "mtb_native_codec.hpp"
#include <list>

namespace mtb::ai::native_data {
namespace detail=v2::learning_detail;
inline constexpr auto filename="mtb-knowledge-v2.sqlite";
inline std::string checksum(std::string_view bytes){
    return detail::hex64(detail::fnv1a64(bytes));
}

// Immutable reference IDs. Each batch owns a short SQLite write transaction.
// Readers fetch only the matching pages. Old snapshots are never opened for writing.
class Engine final:public v2::KnowledgeReader {
    using Entry=direct::Entry;
    Database db_;
    std::mutex mutex_;
    struct Hot {Entry entry;std::size_t bytes;};
    std::list<Hot> hot_;
    std::size_t used_=0,budget_=256*1024,misses_=0;
    static void require(bool ok){
        if(!ok)throw std::runtime_error("Invalid native knowledge store or record");
    }
    static std::string metadata(const Entry& e){
        std::ostringstream out;
        out<<std::quoted(e.title)<<' '<<std::quoted(e.source)<<' '<<e.verified<<' '
           <<e.confidence<<' '<<e.timestamp<<' '<<e.tags.size();
        for(const auto& tag:e.tags)out<<' '<<std::quoted(tag);
        return out.str();
    }
    static std::string stamp(const Entry& e,const std::string& meta){
        return checksum(std::to_string(e.id.size())+":"+e.id+e.domain+":"+meta+":"+checksum(e.content));
    }
    void schema(){
        db_.exec("CREATE TABLE objects(oid INTEGER PRIMARY KEY,digest BLOB NOT NULL,packed BLOB NOT NULL,n INTEGER NOT NULL)");
        db_.exec("CREATE INDEX by_digest ON objects(digest)");
        db_.exec("CREATE TABLE recovery(oid INTEGER PRIMARY KEY,packed BLOB NOT NULL)");
        db_.exec("CREATE TABLE refs(id BLOB PRIMARY KEY,scope BLOB,oid INTEGER REFERENCES objects,meta BLOB,digest BLOB,verified INTEGER,direct INTEGER)");
        db_.exec("CREATE INDEX by_kind ON refs(direct,id)");
        db_.exec("CREATE TABLE terms(id BLOB,word BLOB,weight INTEGER,PRIMARY KEY(id,word)) WITHOUT ROWID");
        db_.exec("CREATE INDEX by_word ON terms(word)");
        db_.exec("CREATE TABLE totals(singleton INTEGER PRIMARY KEY CHECK(singleton=1),records INTEGER NOT NULL)");
        db_.exec("INSERT INTO totals VALUES(1,0)");
        db_.exec("PRAGMA user_version=2");
    }
    void write(const Entry& e){
        require(direct::Store::accepts(e));
        const auto packed=codec::pack(e.content),key=checksum(e.content);
        // Compare bytes, not just fingerprints, before sharing an object.
        db_.query("INSERT INTO objects(digest,packed,n) SELECT ?1,?2,?3 WHERE NOT EXISTS "
                  "(SELECT 1 FROM objects WHERE digest=?1 AND packed=?2)")
            .bind(1,key).bind(2,packed).bind(3,static_cast<int>(e.content.size())).run();
        db_.exec("INSERT INTO recovery SELECT oid,packed FROM objects WHERE oid=last_insert_rowid() AND changes()=1");
        const auto meta=metadata(e);
        direct::Record row;
        const bool direct_record=direct::decode_entry(e,row);
        db_.query("INSERT INTO refs SELECT ?,?,oid,?,?,?,? FROM objects WHERE digest=? AND packed=? LIMIT 1")
            .bind(1,e.id).bind(2,e.domain).bind(3,meta).bind(4,stamp(e,meta))
            .bind(5,int(e.verified)).bind(6,int(direct_record)).bind(7,key).bind(8,packed).run();
        auto inserted=db_.query("SELECT changes()");
        require(inserted.next()&&inserted.number(0)==1);
        std::map<std::string,int> score;
        auto add=[&](const std::string& text,int weight){
            for(const auto& term:detail::terms(text)){
                if(term.size()>96)continue;
                score[term]=std::min(1000,score[term]+weight);
            }
        };
        add(direct_record?e.id.substr(7):e.id,12);
        add(e.title,10);
        for(const auto& tag:direct_record?row.tags:e.tags)add(tag,5);
        if(direct_record)add(row.fields.at("summary"),2);
        add(e.content,1);
        auto insert=db_.query("INSERT INTO terms VALUES(?,?,?)");
        for(const auto& term:score)
            insert.bind(1,e.id).bind(2,term.first).bind(3,term.second).run();
    }
    int version(){
        auto q=db_.query("PRAGMA user_version");
        require(q.next());
        return q.number(0);
    }
    bool read(std::string_view id,Entry& e,bool spare){
        auto q=db_.query(spare?
            "SELECT scope,meta,refs.digest,recovery.packed,n,objects.digest FROM refs JOIN objects USING(oid) JOIN recovery USING(oid) WHERE id=?":
            "SELECT scope,meta,refs.digest,packed,n,objects.digest FROM refs JOIN objects USING(oid) WHERE id=?");
        q.bind(1,id);
        if(!q.next())return false;
        Entry next;
        next.id=std::string(id);
        next.domain=q.bytes(0);
        auto meta=q.bytes(1);
        std::istringstream input(meta);
        std::size_t n=0;
        require(bool(input>>std::quoted(next.title)>>std::quoted(next.source)>>next.verified
                     >>next.confidence>>next.timestamp>>n)&&n<=64);
        next.tags.resize(n);
        for(auto& tag:next.tags)require(bool(input>>std::quoted(tag)));
        next.content=codec::unpack(q.bytes(3),static_cast<std::size_t>(q.number(4)));
        require(checksum(next.content)==q.bytes(5)&&stamp(next,meta)==q.bytes(2)&&direct::Store::accepts(next));
        e=std::move(next);
        return true;
    }
    std::vector<std::string> rank(std::string_view query,const std::string& scope,bool only_direct,bool verified){
        auto terms=detail::unique_terms(query);
        if(terms.empty())return {};
        if(terms.size()>32)terms.resize(32);
        std::string sql="SELECT id FROM terms JOIN refs USING(id) WHERE word IN (?";
        for(std::size_t i=1;i<terms.size();++i)sql+=",?";
        sql+=")";
        if(only_direct)sql+=" AND direct=1";
        if(verified)sql+=" AND verified=1";
        if(!scope.empty())sql+=" AND scope IN (?,?)";
        sql+=" GROUP BY id ORDER BY COUNT(*) DESC,SUM(weight) DESC,id LIMIT 100";
        auto q=db_.query(sql.c_str());
        int slot=1;
        for(const auto& term:terms)q.bind(slot++,term);
        if(!scope.empty()){q.bind(slot++,scope);q.bind(slot,"shared");}
        std::vector<std::string> result;
        while(q.next())result.push_back(q.bytes(0));
        return result;
    }
public:
    std::size_t hits=0,disk_reads=0,fallbacks=0;
    int mapped_bytes=0;
    explicit Engine(const std::filesystem::path& file,bool create=false):db_(file,create){
        db_.exec("PRAGMA trusted_schema=OFF");
        db_.exec("PRAGMA foreign_keys=ON");
        db_.exec("PRAGMA synchronous=FULL");
        db_.exec("PRAGMA cache_size=-2048");
        db_.exec("PRAGMA temp_store=FILE");
        auto mapping=db_.query("PRAGMA mmap_size=16777216");
        if(mapping.next())mapped_bytes=mapping.number(0);
        if(!create)require(version()==2);
    }
    template<class Stream>
    void append(const std::filesystem::path& dir,const std::string& domain,Stream stream){
        std::lock_guard<std::mutex> guard(mutex_);
        db_.exec("BEGIN IMMEDIATE");
        try{
            long long added=0;
            if(version()==0){
                schema();
                const auto path=dir/"knowledge.mtbknowledge";
                if(std::filesystem::exists(path)||std::filesystem::exists(dir/"knowledge.mtbknowledge.bak")){
                    direct::Store old;
                    // Do not silently promote an older backup over an unreadable primary.
                    require(old.load_from_file(path));
                    old.visit_snapshot([&](const Entry& entry){write(entry);++added;});
                }
            }else require(version()==2);
            stream([&](const direct::Record& row){
                write(row.entry(domain));
                ++added;
            });
            db_.query("UPDATE totals SET records=records+? WHERE singleton=1")
                .bind64(1,added).run();
            db_.exec("COMMIT");
        }catch(...){
            db_.exec("ROLLBACK");
            throw;
        }
    }
    static std::shared_ptr<Engine> browse(const std::filesystem::path& dir){
        if(std::filesystem::exists(dir/filename))return std::make_shared<Engine>(dir/filename);
        // A pre-migration export must not create or modify durable files.
        auto temp=std::make_shared<Engine>(":memory:",true);
        temp->append(dir,"shared",[](auto){});
        return temp;
    }
    std::size_t count()override{
        std::lock_guard<std::mutex> guard(mutex_);
        auto q=db_.query("SELECT records FROM totals WHERE singleton=1");
        require(q.next()&&q.integer(0)>=0);
        return static_cast<std::size_t>(q.integer(0));
    }
    std::size_t budget()const{return budget_;}
    bool lookup(std::string_view id,Entry& e)override{
        std::lock_guard<std::mutex> guard(mutex_);
        for(auto it=hot_.begin();it!=hot_.end();++it)if(it->entry.id==id){
            ++hits;
            budget_=std::min<std::size_t>(2*1024*1024,budget_+65536);
            hot_.splice(hot_.begin(),hot_,it);
            e=hot_.front().entry;
            return true;
        }
        if(++misses_%16==0)budget_=std::max<std::size_t>(256*1024,budget_/2);
        try{
            if(!read(id,e,false))return false;
            ++disk_reads;
        }catch(const std::exception&){
            ++fallbacks;
            try{if(!read(id,e,true))return false;}catch(const std::exception&){return false;}
        }
        const auto bytes=e.content.size()+metadata(e).size()+e.id.size()+sizeof(Hot)+e.tags.size()*sizeof(std::string);
        hot_.push_front({e,bytes});
        used_+=bytes;
        while(used_>budget_&&!hot_.empty()){
            used_-=hot_.back().bytes;
            hot_.pop_back();
        }
        return true;
    }
    bool get(const std::string& id,std::string& json){
        Entry e;
        direct::Record row;
        if(!lookup("direct:"+id,e)||!direct::decode_entry(std::move(e),row))return false;
        json=row.json();
        return true;
    }
    std::vector<std::string> page(const std::string& after=""){
        std::lock_guard<std::mutex> guard(mutex_);
        auto q=db_.query("SELECT id FROM refs WHERE direct=1 AND id>? ORDER BY id LIMIT 101");
        q.bind(1,after);
        std::vector<std::string> result;
        while(q.next())result.push_back(q.bytes(0));
        return result;
    }
    std::vector<std::string> search(const std::string& query,const std::string& scope=""){
        std::lock_guard<std::mutex> guard(mutex_);
        auto ids=rank(query,scope,true,false);
        for(auto& id:ids)id.erase(0,7);
        return ids;
    }
    std::vector<v2::KnowledgeMatch> recall(std::string_view query,v2::StudioDomain target,
        bool strict,std::size_t limit,bool verified)override{
        using D=v2::StudioDomain;
        const char* scope=target==D::Game?"game":target==D::Asset3D?"asset3d":target==D::Animation?
            "animation":target==D::Movie?"movie":target==D::Simulation?"simulation":"shared";
        std::vector<std::string> ids;
        {
            std::lock_guard<std::mutex> guard(mutex_);
            ids=rank(query,strict?scope:"",false,verified);
        }
        // Preserve domain, verification and title weighting when reranking the shortlist.
        direct::Store shortlist;
        for(const auto& id:ids){
            Entry e;
            if(lookup(id,e))shortlist.upsert(e);
            if(shortlist.size()>=std::max<std::size_t>(16,limit))break;
        }
        return shortlist.search_bm25(query,target,strict,limit,verified);
    }
};
} // namespace mtb::ai::native_data
