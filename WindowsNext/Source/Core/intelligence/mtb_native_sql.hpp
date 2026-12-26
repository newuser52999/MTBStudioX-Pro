#pragma once
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#ifdef _MSC_VER
#pragma comment(lib,"winsqlite3.lib")
#endif

// Stable subset of the SQLite C ABI. Link the OS library without a package fetch.
#ifndef SQLITE_VERSION
struct sqlite3;
struct sqlite3_stmt;
extern "C" {
int sqlite3_open_v2(const char*,sqlite3**,int,const char*);
int sqlite3_close(sqlite3*);
int sqlite3_prepare_v2(sqlite3*,const char*,int,sqlite3_stmt**,const char**);
int sqlite3_finalize(sqlite3_stmt*);
int sqlite3_reset(sqlite3_stmt*);
int sqlite3_step(sqlite3_stmt*);
int sqlite3_bind_blob(sqlite3_stmt*,int,const void*,int,void(*)(void*));
int sqlite3_bind_int64(sqlite3_stmt*,int,long long);
int sqlite3_bind_int(sqlite3_stmt*,int,int);
const void* sqlite3_column_blob(sqlite3_stmt*,int);
int sqlite3_column_bytes(sqlite3_stmt*,int);
long long sqlite3_column_int64(sqlite3_stmt*,int);
int sqlite3_column_int(sqlite3_stmt*,int);
int sqlite3_busy_timeout(sqlite3*,int);
int sqlite3_limit(sqlite3*,int,int);
}
#endif

namespace mtb::ai::native_data {
class Database {
    sqlite3* db_=nullptr;
public:
    Database(const Database&)=delete;
    Database& operator=(const Database&)=delete;
    explicit Database(const std::filesystem::path& path,bool create=true){
        auto name=path.u8string();
        if(sqlite3_open_v2(reinterpret_cast<const char*>(name.c_str()),&db_,create?6:2,nullptr)!=0){
            if(db_)sqlite3_close(db_);
            throw std::runtime_error("Native index unavailable");
        }
        sqlite3_busy_timeout(db_,150);
        sqlite3_limit(db_,0,1024*1024);
    }
    ~Database(){sqlite3_close(db_);}
    class Statement {
        sqlite3_stmt* stmt_=nullptr;
        static void check(int code){
            if(code)throw std::runtime_error("Native index operation failed");
        }
    public:
        Statement(const Statement&)=delete;
        Statement& operator=(const Statement&)=delete;
        Statement(Database& owner,const char* sql){
            check(sqlite3_prepare_v2(owner.db_,sql,-1,&stmt_,nullptr));
        }
        ~Statement(){sqlite3_finalize(stmt_);}
        Statement& bind(int i,std::string_view bytes){
            check(sqlite3_bind_blob(stmt_,i,bytes.data(),static_cast<int>(bytes.size()),
                                    reinterpret_cast<void(*)(void*)>(-1)));
            return *this;
        }
        Statement& bind(int i,int n){check(sqlite3_bind_int(stmt_,i,n));return *this;}
        Statement& bind64(int i,long long n){check(sqlite3_bind_int64(stmt_,i,n));return *this;}
        bool next(){
            const auto rc=sqlite3_step(stmt_);
            if(rc==100)return true;
            if(rc!=101)check(rc);
            return false;
        }
        void run(){while(next()){}check(sqlite3_reset(stmt_));}
        std::string bytes(int i)const{
            auto p=static_cast<const char*>(sqlite3_column_blob(stmt_,i));
            return p?std::string(p,static_cast<std::size_t>(sqlite3_column_bytes(stmt_,i))):std::string{};
        }
        long long integer(int i)const{return sqlite3_column_int64(stmt_,i);}
        int number(int i)const{return sqlite3_column_int(stmt_,i);}
    };
    Statement query(const char* sql){return Statement(*this,sql);}
    void exec(const char* sql){query(sql).run();}
};
} // namespace mtb::ai::native_data
