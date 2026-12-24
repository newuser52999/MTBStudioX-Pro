#pragma once
#include "stage_master.hpp"
#include <windows.h>
#include <shlobj.h>

namespace mtb::shell {
class MasterWindow {
    studio::Master job;
    unsigned last=0;
public:
    bool active()const{return job.active();}
    void cancel(){job.cancel();}
    void start(const trace::Scene& scene,const std::vector<trace::uint>& sky){
        if(active())return;
        PWSTR raw=nullptr;
        if(FAILED(SHGetKnownFolderPath(FOLDERID_Pictures,KF_FLAG_CREATE,nullptr,&raw)))
            throw std::runtime_error("Pictures folder unavailable");
        std::filesystem::path folder(raw);
        CoTaskMemFree(raw);
        auto id=std::chrono::system_clock::now().time_since_epoch().count();
        folder/=L"MTB-12K-"+std::to_wstring(id);
        if(!job.start(scene,sky,folder))throw std::runtime_error("12K export");
        last=0;
    }
    bool poll(HWND w){
        if(!active())return false;
        if(job.ready()){
            bool success=false;
            try{success=job.finish();}catch(...){}
            const auto message=success?L"Saved Master.bmp and Playback.bmp in\n"+job.folder().wstring():
                std::wstring(L"Export failed. Check Pictures access and allow 310 MB of free space.");
            MessageBoxW(w,message.c_str(),L"MTBStudioX Pro   /   12K",MB_OK|(success?MB_ICONINFORMATION:MB_ICONWARNING));
            return true;
        }
        if(last==job.percent())return false;
        last=job.percent();
        return true;
    }
    std::wstring progress()const{return L"12K    "+std::to_wstring(job.percent())+L"%";}
};
}
