#include "preview_host.hpp"
#include "game_preview_window.hpp"
#include "sparring_window.hpp"
#include "live_play.hpp"
#include <shlobj.h>

namespace mtb::showcase {
std::filesystem::path settings_path(){
    PWSTR raw=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)))return {};
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> folder(raw,CoTaskMemFree);
    return std::filesystem::path(folder.get())/L"MTBStudioX"/L"WindowsNext"/L"settings.txt";
}

// Keep the live match independent of the editor's roster test and project state.
// The child windows retain pointers to these objects until WM_NCDESTROY.
struct Host::Session {
    fighting::MatchRuntime match;
    sparring::Positions positions{};
    shell::SparringWindow dojo{match,positions};
    shell::GamePreviewWindow stage;
    shell::LivePlay live;
    ~Session(){live.close();stage.close();dojo.close();}
};

Host::Host()=default;
Host::~Host()=default;
void Host::close() noexcept {session_.reset();}

bool Host::open(HWND owner,Scene scene,const std::filesystem::path& settings) noexcept {
    if(!IsWindow(owner))return false;
    try{
        close();
        auto next=std::make_unique<Session>();
        switch(scene){
        case Scene::Dojo: next->dojo.show(owner,settings);break;
        case Scene::Race: next->stage.show(owner,settings,lab::Task::Racing);break;
        case Scene::Navigation: next->stage.show(owner,settings,lab::Task::Npc);break;
        case Scene::Patrol: next->stage.showStage(owner,settings,studio::Mode::SurvivalHorror);break;
        case Scene::Ruins: next->stage.showStage(owner,settings,studio::Mode::Platformer);break;
        case Scene::Transit: next->stage.showStage(owner,settings,studio::Mode::TransportTycoon);break;
        case Scene::Jump:
            if(settings.empty())return false;
            next->live.open(owner,settings.parent_path()/L"AI",0);
            break;
        default:return false;
        }
        session_=std::move(next);
        return true;
    }catch(...){return false;}
}

bool Host::update(const input::GamepadState& pad) noexcept {
    if(!session_)return false;
    try{
        session_->dojo.update(pad);
        session_->stage.update(pad);
        if(session_->dojo.active()||session_->stage.active()||session_->live.active())return true;
    }catch(...){
        // An optional preview must never terminate the editor.
    }
    close();
    return false;
}
} // namespace mtb::showcase
