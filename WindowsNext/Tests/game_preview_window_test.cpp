#include "../Source/AppShell/game_preview_window.hpp"
int main(){
    using namespace mtb;
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 12;
    HWND owner=CreateWindowW(L"STATIC",L"Preview test",WS_OVERLAPPEDWINDOW,0,0,400,200,
        nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!owner)return 1;
    ShowWindow(owner,SW_SHOW);
    shell::GamePreviewWindow ui;
    for(auto mode:{lab::Task::Racing,lab::Task::Npc}){
        ui.show(owner,{},mode);
        HWND panel=GetFocus();
        auto game=ui.active();
        if(!panel||GetWindow(panel,GW_OWNER)!=owner||!game||game->task!=mode||!game->paused)return 2;
        UpdateWindow(panel);
        auto key=[&](WPARAM code){SendMessageW(panel,WM_KEYDOWN,code,0);SendMessageW(panel,WM_KEYUP,code,0);};
        if(game->racing()){
            if(!ui.view().skyLoaded() || ui.view().overhead)return 13;
            key('Q');
            if(ui.view().resolution()!=3840)return 14;
            UpdateWindow(panel);
            if(ui.view().overhead)return 15;
            key('Q');
            const bool tracing=ui.view().tracing();
            key('T');
            if(ui.view().tracing()==tracing)return 18;
            key('T');
            key('L');UpdateWindow(panel);
            if(!ui.view().photo()||!game->paused)return 19;
            key('C');
            if(ui.view().photo())return 20;
            if(!ui.view().overhead || ui.view().resolution()!=1280)return 16;
            UpdateWindow(panel);
            key('C');
            key('A');
            if(game->race.assist)return 3;
        }else{
            key('F');
            if(!game->nav.follow)return 4;
            SendMessageW(panel,WM_LBUTTONDOWN,0,MAKELPARAM(265,266));
            if(game->nav.follow||game->nav.target.x!=0||game->nav.target.y!=8)return 5;
        }
        const double start=game->race.cars[1].body.x;
        key('P');
        SendMessageW(panel,WM_KEYDOWN,VK_RIGHT,0);
        Sleep(55);ui.update({});
        if(!game->ticks||!game->keys.right)return 6;
        if(game->racing()?game->race.cars[1].body.x<=start:game->nav.player.x<=-3)return 7;
        SetFocus(owner);
        auto ticks=game->ticks;
        Sleep(35);ui.update({});
        if(!game->paused||game->keys.right||game->ticks!=ticks)return 8;
        SetFocus(panel);
        key('N');
        if(game->ticks || !game->paused || game->seed!=lab::demo_seed+1)return 9;
        key('R');
        if(game->seed!=lab::demo_seed+1)return 10;
        key(VK_ESCAPE);
        if(ui.active()||IsWindow(panel))return 11;
    }
    for(auto mode:{studio::Mode::Platformer,studio::Mode::SurvivalHorror,studio::Mode::TransportTycoon}){
        ui.showStage(owner,{},mode);
        HWND panel=GetFocus();UpdateWindow(panel);
        if(!ui.stageVisible())return 21;
        if(ui.projectsActors()!=(mode==studio::Mode::SurvivalHorror))return 24;
        SendMessageW(panel,WM_KEYDOWN,VK_F11,0);UpdateWindow(panel);
        SendMessageW(panel,WM_KEYDOWN,VK_F11,0);UpdateWindow(panel);
        SendMessageW(panel,WM_KEYDOWN,'P',0);
        Sleep(26);ui.update({});UpdateWindow(panel);
        if(!ui.playing()||!ui.stageVisible())return 22;
        SendMessageW(panel,WM_KEYDOWN,'L',0);UpdateWindow(panel);
        if(ui.playing()||!ui.stageVisible())return 23;
        ui.close();
    }
    DestroyWindow(owner);
    CoUninitialize();
}
