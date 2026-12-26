#pragma once
#include "../local_ai_startup.hpp"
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
                first.append(directory,domain,rows);
            }
            if(fs::exists(path))return {};
            fs::rename(pending,path);
            return std::make_shared<Store>(std::make_shared<native_data::Engine>(path));
        }
        auto engine=std::make_shared<native_data::Engine>(path);
        auto db=std::make_shared<Store>(engine);
        engine->append(directory,domain,rows);
        return db;
    }catch(const std::exception&){return {};}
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
