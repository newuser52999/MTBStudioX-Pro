#pragma once
#include <array>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <locale>
#include <string>

namespace mtb::players {
// Bounded empirical rates. Halve the older evidence periodically so a
// change in player strategy can undo a previous preference.
struct Rate {
    unsigned yes=0,n=0;
    void add(bool value){
        if(n>=32){yes/=2;n/=2;}
        yes+=unsigned(value);++n;
    }
    bool likely(unsigned minimum=3)const{return n>=minimum&&yes*3>=n*2;}
};
struct Habits {
    unsigned events=0;
    Rate guard,palmMiss,palmRelease;
    std::array<Rate,7> withdraw{}; // indexed by the player's committed move
    std::array<Rate,3> counters{}; // jab, uppercut, side kick
    std::array<Rate,3> replies{}; // successful player replies after guard
    template<class F> void each(F f){
        f(guard);f(palmMiss);f(palmRelease);
        for(auto& r:withdraw)f(r);
        for(auto& r:counters)f(r);
        for(auto& r:replies)f(r);
    }
};
class Memory {
    std::array<Habits,4> data_{};
    bool enabled_=true,dirty_=false,damaged_=false,failed_=false;
    std::filesystem::path file_;
    bool read(){
        std::ifstream in(file_,std::ios::binary);
        in.imbue(std::locale::classic());
        std::string version;
        unsigned on=0;
        if(!(in>>version>>on)||version!="MTB_SPAR_1"||on>1)return false;
        auto parsed=data_;
        for(auto& h:parsed){
            if(!(in>>h.events)||h.events>1000000000u)return false;
            bool valid=true;
            h.each([&](Rate& r){
                if(!(in>>r.yes>>r.n)||r.n>32||r.yes>r.n||r.n>h.events)valid=false;
            });
            if(!valid)return false;
        }
        in>>std::ws;
        if(!in.eof()||in.bad())return false;
        enabled_=on!=0;
        data_=parsed;
        return true;
    }
    bool write(){
        namespace fs=std::filesystem;
        std::error_code ec;
        fs::create_directories(file_.parent_path(),ec);
        if(ec)return false;
        // Never truncate the current file or reuse a stale temporary path.
        auto staging=file_;staging+=".writing";
        if(!fs::create_directory(staging,ec))return false;
        const auto next=staging/"next";
        std::ofstream out(next,std::ios::binary);
        out.imbue(std::locale::classic());
        out<<"MTB_SPAR_1 "<<unsigned(enabled_)<<'\n';
        for(auto& h:data_){
            out<<h.events;
            h.each([&](const Rate& r){out<<' '<<r.yes<<' '<<r.n;});
            out<<'\n';
        }
        out.close();
        if(out)fs::rename(next,file_,ec);
        const bool saved=bool(out)&&!ec;
        if(!saved)fs::remove(next,ec);
        fs::remove(staging,ec);
        return saved;
    }
public:
    void open(const std::filesystem::path& directory){
        *this=Memory{};
        if(directory.empty())return;
        file_=directory/"sparring-habits.v1";
        try{
            if(std::filesystem::exists(file_)&&
               (!std::filesystem::is_regular_file(file_)||std::filesystem::file_size(file_)>4096||!read()))
                damaged_=true;
        }catch(...){damaged_=true;}
    }
    bool enabled()const{return enabled_&&!damaged_;}
    bool damaged()const{return damaged_;}
    bool failed()const{return failed_;}
    bool temporary()const{return file_.empty();}
    const Habits& get(unsigned level)const{return data_.at(level);}
    void enable(bool value){if(!damaged_&&enabled_!=value){enabled_=value;dirty_=true;}}
    void clear(unsigned level){if(!damaged_){data_.at(level)={};dirty_=true;}}
    template<class F> void learn(unsigned level,F update){
        if(!enabled())return;
        auto& h=data_.at(level);
        update(h);
        if(h.events<1000000000u)++h.events;
        dirty_=true;
    }
    bool flush()noexcept{
        if(damaged_)return false;
        if(!dirty_||temporary())return true;
        try{failed_=!write();}catch(...){failed_=true;}
        dirty_=failed_;
        return !failed_;
    }
};
}
