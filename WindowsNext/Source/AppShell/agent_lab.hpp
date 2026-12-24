#pragma once
#include "../../../studio_pipeline/policy.hpp"
#include <windows.h>

namespace mtb::shell {
class AgentLab {
    using Path=std::filesystem::path;
    HANDLE process_=nullptr;
    bool training_=false;
public:
    Path run;
    AgentLab()=default;
    AgentLab(const AgentLab&)=delete;
    AgentLab& operator=(const AgentLab&)=delete;
    ~AgentLab(){ if(process_)CloseHandle(process_); }
    bool running()const{return process_!=nullptr;}

    std::wstring start(const Path& directory,bool train,bool movie){
        if(directory.empty()||running())return L"Training folder unavailable or worker busy.";
        const Path home=directory/L"Training";
        wchar_t filename[32768]{};
        auto size=GetModuleFileNameW(nullptr,filename,32768);
        if(!size||size>=32768)throw std::runtime_error("app path");
        const auto tools=Path(filename).parent_path()/L"studio_pipeline";
        const auto python=tools/L".venv"/L"Scripts"/L"python.exe";
        const auto script=tools/L"desktop.py";
        run.clear();
        if((train||movie)&&(!is_regular_file(python)||!is_regular_file(script))){
            run=tools;
            return L"Install the training tools first. Run Setup-Agent.cmd in the folder below.";
        }
        std::filesystem::create_directories(home);
        run=home/(std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(GetCurrentProcessId()));
        if(!std::filesystem::create_directory(run))throw std::runtime_error("run folder");
        if(!train){
            const auto path=home/L"active.mtb";
            const bool custom=exists(path);
            const auto model=custom?agent::Policy::load(path):agent::Policy{};
            const auto r=agent::record(model,run);
            if(!r.passed)return L"Course failed. Review trace.csv in the run folder.";
            if(!movie)return std::wstring(custom?L"Trained agent":L"Bundled agent")+L" cleared "+
                std::to_wstring(r.cleared)+L"/5 hurdles in "+std::to_wstring(r.ticks)+
                L" ticks at 120 Hz. Saved trace.csv and episode.json.";
        }
        training_=train;
        auto command=L"\""+python.wstring()+L"\" \""+script.wstring()+
                     (train?L"\" train \"":L"\" movie \"")+run.wstring()+L"\"";
        STARTUPINFOW info{};
        info.cb=sizeof(info);
        PROCESS_INFORMATION child{};
        if(!CreateProcessW(python.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                           nullptr,tools.c_str(),&info,&child))throw std::runtime_error("worker");
        CloseHandle(child.hThread);
        process_=child.hProcess;
        return train?L"Training and checking a new jump policy...":L"Rendering with Blender and FFmpeg...";
    }
    std::wstring poll(){
        if(!process_||WaitForSingleObject(process_,0)==WAIT_TIMEOUT)return {};
        DWORD code=1;
        const bool ok=GetExitCodeProcess(process_,&code)&&code==0;
        CloseHandle(process_);
        process_=nullptr;
        if(!ok)return L"Job failed. See job.log in the run folder. The active policy was preserved.";
        return training_?L"Policy validated and activated. Use Replay agent to try it.":
                         L"Movie verified. Open the run folder to play courier.mp4.";
    }
};
} // namespace mtb::shell
