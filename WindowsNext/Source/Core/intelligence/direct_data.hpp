#pragma once
#include "../local_ai_startup.hpp"
#include "mtb_stream_record.hpp"
#include <cstdio>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace mtb::ai::direct {
// OS ownership is released on process death. Respect locks from older clients.
class ImportLock {
#ifdef _WIN32
    HANDLE handle_;
public:
    explicit ImportLock(const fs::path& path):handle_(CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,
        0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr)){}
    ~ImportLock(){if(held())CloseHandle(handle_);}
    bool held()const{return handle_!=INVALID_HANDLE_VALUE;}
#else
    int fd_;
public:
    explicit ImportLock(const fs::path& path):fd_(::open(path.c_str(),O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600)){
        if(fd_>=0&&flock(fd_,LOCK_EX|LOCK_NB)!=0){::close(fd_);fd_=-1;}
    }
    ~ImportLock(){if(held())::close(fd_);}
    bool held()const{return fd_>=0;}
#endif
    ImportLock(const ImportLock&)=delete;
    ImportLock& operator=(const ImportLock&)=delete;
};

// SQLite's empty filename creates a private temporary database deleted on close.
// Keep both the reviewed bytes and unique ID index out of the live knowledge store.
class Review {
    native_data::Database db_{fs::path{}};
    long long count_=0,items_=0;
    explicit Review(std::istream& input,const std::atomic<bool>* cancel){
        db_.exec("PRAGMA cache_size=-1024");
        db_.exec("PRAGMA cache_spill=ON");
        db_.exec("CREATE TABLE staged(seq INTEGER PRIMARY KEY,id BLOB UNIQUE,body BLOB,digest BLOB,parts INTEGER)");
        db_.exec("CREATE TABLE blocks(seq INTEGER,part INTEGER,body BLOB,digest BLOB,PRIMARY KEY(seq,part)) WITHOUT ROWID");
        db_.exec("CREATE TABLE preview(item INTEGER PRIMARY KEY,seq INTEGER,part INTEGER)");
        db_.exec("BEGIN");
        auto insert=db_.query("INSERT INTO staged(id,body,digest,parts) VALUES(?,?,?,?)");
        auto block=db_.query("INSERT INTO blocks VALUES(?,?,?,?)");
        auto item=db_.query("INSERT INTO preview VALUES(?,?,?)");
        RecordInput reader(input,cancel);
        for(;;){
            Record row;
            long long part=0;
            const auto header=items_+1;
            if(!reader.next(row,[&](const std::string& data){
                block.bind64(1,count_+1).bind64(2,++part).bind(3,data).bind(4,native_data::checksum(data)).run();
                item.bind64(1,header+part).bind64(2,count_+1).bind64(3,part).run();
            }))break;
            if(!Store::accepts(row.entry("shared")))throw std::runtime_error("Invalid reference");
            const auto body=row.json();
            insert.bind(1,row.fields.at("id")).bind(2,body).bind(3,native_data::checksum(body)).bind64(4,part).run();
            item.bind64(1,header).bind64(2,++count_).bind(3,0).run();
            items_=header+part;
        }
        if(!count_)throw std::runtime_error("Empty input");
        db_.exec("COMMIT");
    }
    static std::string checked(native_data::Database::Statement& row){
        auto body=row.bytes(0);
        if(native_data::checksum(body)!=row.bytes(1))throw std::runtime_error("Damaged review");
        return body;
    }
public:
    static std::shared_ptr<Review> stage(std::istream& input,const std::atomic<bool>* cancel=nullptr){
        try{return std::shared_ptr<Review>(new Review(input,cancel));}
        catch(const std::exception&){return {};}
    }
    long long size()const{return count_;}
    long long preview_size()const{return items_;}
    static constexpr long long page_size=8;
    std::string page(long long after){
        auto q=db_.query("SELECT seq,part FROM preview WHERE item>? ORDER BY item LIMIT ?");
        q.bind64(1,after).bind64(2,page_size);
        std::string preview;
        while(q.next()){
            const auto part=q.integer(1);
            auto value=db_.query(part?"SELECT body,digest FROM blocks WHERE seq=? AND part=?":
                                       "SELECT body,digest FROM staged WHERE seq=?");
            value.bind64(1,q.integer(0));
            if(part)value.bind64(2,part);
            if(!value.next())throw std::runtime_error("Incomplete review");
            preview+=(part?"Content block "+std::to_string(part)+" "+quote(checked(value)):checked(value))+"\r\n";
        }
        return preview;
    }
    void print(std::ostream& out){
        replay([&](const Record& row){
            row.stream([&](const std::string& data){out<<data;});
            out<<'\n';
        },nullptr);
    }
    template<class Emit> void replay(Emit emit,const std::atomic<bool>* cancel){
        auto q=db_.query("SELECT body,digest,parts,seq FROM staged ORDER BY seq");
        long long seen=0;
        while(q.next()){
            if(cancel&&cancel->load())throw std::runtime_error("Cancelled");
            Record row;
            if(!row.parse(checked(q)))throw std::runtime_error("Invalid staged reference");
            row.parts=q.integer(2);
            if(row.parts)row.replay=[this,cancel,seq=q.integer(3),total=row.parts](const Sink& sink){
                auto blocks=db_.query("SELECT body,digest,part FROM blocks WHERE seq=? ORDER BY part");
                blocks.bind64(1,seq);
                long long part=0;
                while(blocks.next()){
                    if((cancel&&cancel->load())||blocks.integer(2)!=++part)throw std::runtime_error("Interrupted review");
                    sink(checked(blocks));
                }
                if(part!=total)throw std::runtime_error("Missing block");
            };
            emit(row);
            ++seen;
        }
        if(seen!=count_||(cancel&&cancel->load()))throw std::runtime_error("Incomplete import");
    }
};

inline std::shared_ptr<Store> save_reviewed(const fs::path& directory,const std::string& domain,
                                            Review& rows,const std::atomic<bool>* cancel=nullptr) {
    if(directory.empty()||(cancel&&cancel->load()))return {};
    auto stream=[&](auto emit){rows.replay(emit,cancel);};
    fs::create_directories(directory);
    ImportLock lock(directory/".mtb-native-writer");
    if(!lock.held()||fs::exists(directory/".direct-import.lock"))return {};
    const auto path=directory/native_data::filename;
    try{
        if(!fs::exists(path)){
            // Build beside the legacy snapshot. Only publish a fully committed migration.
            const auto pending=directory/"mtb-knowledge-v2.pending";
            std::error_code ec;
            fs::remove(pending,ec);
            if(ec)return {};
            fs::remove(directory/"mtb-knowledge-v2.pending-journal",ec);
            if(ec)return {};
            {
                native_data::Engine first(pending,true);
                first.append(directory,domain,stream);
            }
            if(fs::exists(path)||(cancel&&cancel->load()))return {};
            fs::rename(pending,path);
            return std::make_shared<Store>(std::make_shared<native_data::Engine>(path));
        }
        auto engine=std::make_shared<native_data::Engine>(path);
        auto db=std::make_shared<Store>(engine);
        engine->append(directory,domain,stream);
        return db;
    }catch(const std::exception&){return {};}
}
inline int export_file(native_data::Engine& engine,const std::string& id,const fs::path& file){
#ifdef _WIN32
    FILE* out=nullptr;
    if(_wfopen_s(&out,file.c_str(),L"wbx")!=0)return 5;
#else
    FILE* out=std::fopen(file.c_str(),"wbx");
    if(!out)return 5;
#endif
    int result=0;
    try{
        if(!engine.stream_json(id,[&](const std::string& data){
            if(std::fwrite(data.data(),1,data.size(),out)!=data.size())throw std::runtime_error("Export failed");
        }))result=4;
        else if(std::fputc('\n',out)==EOF)result=6;
    }catch(...){result=6;}
    if(std::fclose(out)!=0)result=6;
    if(result){std::error_code ec;fs::remove(file,ec);}
    return result;
}
inline bool import_batch(const fs::path& directory,const std::string& domain,
                         std::istream& input,std::istream& answers,std::ostream& preview) {
    auto rows=Review::stage(input);
    if(directory.empty()||!rows)return false;
    rows->print(preview);
    preview<<"Import "<<rows->size()<<" unverified references into "<<domain<<"? [y/N] "<<std::flush;
    std::string answer;
    if(!preview||!std::getline(answers,answer)||(answer!="y"&&answer!="Y"))return false;
    return save_reviewed(directory,domain,*rows)!=nullptr;
}
} // namespace mtb::ai::direct
