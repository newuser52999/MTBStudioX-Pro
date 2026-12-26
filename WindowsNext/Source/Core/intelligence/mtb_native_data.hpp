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
    long long object(const std::string& data){
        const auto packed=codec::pack(data),key=checksum(data);
        // Compare bytes, not just fingerprints, before sharing an object.
        db_.query("INSERT INTO objects(digest,packed,n) SELECT ?1,?2,?3 WHERE NOT EXISTS "
                  "(SELECT 1 FROM objects WHERE digest=?1 AND packed=?2)")
            .bind(1,key).bind(2,packed).bind(3,static_cast<int>(data.size())).run();
        db_.exec("INSERT INTO recovery SELECT oid,packed FROM objects WHERE oid=last_insert_rowid() AND changes()=1");
        auto q=db_.query("SELECT oid FROM objects WHERE digest=? AND packed=? LIMIT 1");
        q.bind(1,key).bind(2,packed);
        require(q.next());
        return q.integer(0);
    }
    void write(const Entry& e){
        require(direct::Store::accepts(e));
        const auto oid=object(e.content);
        const auto meta=metadata(e);
        direct::Record row;
        const bool direct_record=direct::decode_entry(e,row,true);
        db_.query("INSERT INTO refs VALUES(?,?,?,?,?,?,?)")
            .bind(1,e.id).bind(2,e.domain).bind64(3,oid).bind(4,meta).bind(5,stamp(e,meta))
            .bind(6,int(e.verified)).bind(7,int(direct_record)).run();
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
    static std::string block_stamp(const std::string& id,long long part,const std::string& data){
        return checksum(id+":"+std::to_string(part)+":"+checksum(data));
    }
    void write_blocks(const std::string& id,const direct::Record& row){
        db_.exec("CREATE TABLE IF NOT EXISTS chunks(id BLOB,part INTEGER,oid INTEGER REFERENCES objects,digest BLOB,PRIMARY KEY(id,part)) WITHOUT ROWID");
        db_.exec("CREATE TABLE IF NOT EXISTS locations(id BLOB,word BLOB,part INTEGER,PRIMARY KEY(id,word)) WITHOUT ROWID");
        auto insert=db_.query("INSERT INTO chunks VALUES(?,?,?,?)");
        auto post=db_.query("INSERT OR IGNORE INTO terms VALUES(?,?,1)");
        auto locate=db_.query("INSERT OR IGNORE INTO locations VALUES(?,?,?)");
        long long part=0;
        std::string carry;
        row.replay([&](const std::string& data){
            require(++part<=row.parts&&!data.empty()&&data.size()<=32780);
            insert.bind(1,id).bind64(2,part).bind64(3,object(data)).bind(4,block_stamp(id,part,data)).run();
            // Keep the unfinished ASCII token, capped beyond the longest indexed stem.
            auto text=carry+data;
            carry.clear();
            if(part<row.parts){
                const auto start=text.find_last_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")+1;
                carry=text.substr(start,100);
                text.resize(start);
            }
            std::set<std::string> seen;
            for(const auto& term:detail::terms(text)){
                if(term.size()>96||!seen.insert(term).second)continue;
                post.bind(1,id).bind(2,term).run();
                locate.bind(1,id).bind(2,term).bind64(3,part).run();
            }
        });
        require(part==row.parts);
    }
    std::string block(const std::string& id,long long part){
        auto q=db_.query("SELECT objects.packed,recovery.packed,n,chunks.digest FROM chunks JOIN objects USING(oid) "
                         "LEFT JOIN recovery USING(oid) WHERE id=? AND part=?");
        q.bind(1,id).bind64(2,part);
        require(q.next()&&q.number(2)>0&&q.number(2)<=32780);
        for(int copy=0;;++copy){
            try{
                auto data=codec::unpack(q.bytes(copy),static_cast<std::size_t>(q.number(2)));
                require(block_stamp(id,part,data)==q.bytes(3));
                return data;
            }catch(const std::exception&){
                if(copy)throw;
                ++fallbacks;
            }
        }
    }
    void excerpt(Entry& e,std::string_view query){
        direct::Record row;
        if(e.tags.empty()||e.tags.back().rfind("mtb.direct.2 ",0)!=0||
           !direct::decode_entry(e,row,true)||!row.parts)return;
        std::lock_guard<std::mutex> guard(mutex_);
        const auto terms=detail::unique_terms(query);
        std::vector<long long> candidates;
        for(const auto& term:terms){
            auto q=db_.query("SELECT part FROM locations WHERE id=? AND word=?");
            q.bind(1,e.id).bind(2,term);
            if(q.next()&&std::find(candidates.begin(),candidates.end(),q.integer(0))==candidates.end())
                candidates.push_back(q.integer(0));
            if(candidates.size()==8)break;
        }
        if(candidates.empty())candidates.push_back(1);
        // A common word may first occur far before a more specific match.
        // Compare distinct term coverage while retaining just one winning block.
        std::string text;
        std::size_t best=0;
        for(auto part:candidates){
            require(part>=1&&part<=row.parts);
            auto passage=block(e.id,part);
            if(part>1){
                const auto prior=block(e.id,part-1);
                auto start=prior.size()>128?prior.size()-128:0;
                while(start<prior.size()&&(static_cast<unsigned char>(prior[start])&192)==128)++start;
                passage=prior.substr(start)+passage;
            }
            if(candidates.size()==1){text=std::move(passage);break;}
            std::set<std::string> hits;
            for(const auto& word:detail::terms(passage))
                if(std::find(terms.begin(),terms.end(),word)!=terms.end())hits.insert(word);
            if(text.empty()||hits.size()>best){
                best=hits.size();
                text=std::move(passage);
            }
            if(best==terms.size())break;
        }
        e.content=text+"\n\n"+row.fields.at("summary")+"\n\n"+row.fields.at("evidence_ref");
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
                auto entry=row.entry(domain);
                write(entry);
                if(row.parts)write_blocks(entry.id,row);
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
    bool get(const std::string& id,std::string& json,bool preview=false){
        Entry e;
        direct::Record row;
        if(!lookup("direct:"+id,e)||!direct::decode_entry(std::move(e),row,preview))return false;
        json=row.json();
        return true;
    }
    bool stream_json(const std::string& id,const direct::Sink& emit){
        Entry e;
        direct::Record row;
        const auto key="direct:"+id;
        if(!lookup(key,e)||!direct::decode_entry(std::move(e),row,true))return false;
        row.replay=[&](const direct::Sink& sink){
            for(long long i=1;i<=row.parts;++i){
                std::string data;
                {
                    std::lock_guard<std::mutex> guard(mutex_);
                    data=block(key,i);
                }
                sink(data);
            }
        };
        row.stream(emit);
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
            if(lookup(id,e)){
                try{excerpt(e,query);}catch(const std::exception&){continue;}
                shortlist.upsert(e);
            }
            if(shortlist.size()>=std::max<std::size_t>(16,limit))break;
        }
        return shortlist.search_bm25(query,target,strict,limit,verified);
    }
};
} // namespace mtb::ai::native_data
