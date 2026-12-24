#include "../Source/AppShell/sparring_window.hpp"

int main(){
    using namespace mtb;
    HWND owner=CreateWindowW(L"STATIC",L"Sparring test host",WS_OVERLAPPEDWINDOW,0,0,400,200,
                             nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!owner)return 1;
    auto toggle=CreateWindowW(L"BUTTON",L"Fighting test",WS_CHILD|WS_VISIBLE,10,10,140,24,
                              owner,reinterpret_cast<HMENU>(142),GetModuleHandleW(nullptr),nullptr);
    ShowWindow(owner,SW_SHOW);
    fighting::MatchRuntime match;
    sparring::Positions positions;
    shell::SparringWindow ui(match,positions);
    for(int i=0;i<2;++i){
        ui.show(owner,{});
        if(!ui.active() || !toggle || IsWindowEnabled(toggle))return 2;
        HWND panel=GetFocus();
        if(!panel||GetWindow(panel,GW_OWNER)!=owner)return 3;
        UpdateWindow(panel);
        auto key=[&](WPARAM code){SendMessageW(panel,WM_KEYDOWN,code,0);SendMessageW(panel,WM_KEYUP,code,0);};
        ui.update({});
        if(positions[1].x!=500)return 4;
        key(VK_F11);UpdateWindow(panel);key(VK_F11);UpdateWindow(panel);
        key('P');
        SendMessageW(panel,WM_KEYDOWN,VK_RIGHT,0);
        Sleep(35);
        ui.update({});
        SendMessageW(panel,WM_KEYUP,VK_RIGHT,0);
        if(positions[1].x>=500||positions[0].x<=100)return 5;
        SetFocus(owner);
        const auto frozen=positions[1].x;
        Sleep(35);
        ui.update({});
        if(positions[1].x!=frozen)return 6;
        SetFocus(panel);
        key('D');
        if(ui.defense_enabled()||ui.playing()||positions[0].x!=100)return 9;
        key('D');
        if(!ui.defense_enabled()||ui.playing())return 10;
        key('R');
        if(positions[1].x!=500 || positions[0].x!=100)return 7;
        key(VK_ESCAPE);
        if(ui.active() || !IsWindowEnabled(toggle) || IsWindow(panel))return 8;
    }
    DestroyWindow(owner);
    return 0;
}
