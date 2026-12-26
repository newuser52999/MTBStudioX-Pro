#pragma once
#include "mtb_native_data.hpp"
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
    ImportLock lock(directory/".mtb-native-writer");
    if(!lock.held()||fs::exists(directory/".direct-import.lock"))return {};
    std::shared_ptr<Store> db;
    const auto state=startup::load_store(path,db);
    if (state==startup::StoreStatus::Missing) db=std::make_shared<Store>();
    else if (state!=startup::StoreStatus::Loaded) return {};
    for (const auto& row:rows) {
        auto e=row.entry(domain);
        Entry previous;
        if (db->copy_by_id(e.id,previous)||!db->upsert(e)) return {};
    }
    if(!db->save_to_file(path))return {};
    // The durable file commits first. Reopening rebuilds missing index deltas after a crash.
    native_data::Engine index(directory,*db);
    return db;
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
