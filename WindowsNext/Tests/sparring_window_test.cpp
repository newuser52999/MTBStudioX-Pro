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
        using sparring::Difficulty;
        if(!ui.learning())return 25;
        key(VK_F2);
        if(ui.learning()||ui.playing())return 26;
        key(VK_F2);
        if(!ui.learning()||ui.playing())return 27;
        if(ui.difficulty()!=(i?Difficulty::Hard:Difficulty::Normal))return 11;
        for(unsigned level=0;level<4;++level){
            key('1'+level);
            if(ui.difficulty()!=Difficulty(level)||!ui.defense_enabled()||ui.playing())return 12;
        }
        // Click inside the first tab. Ignore key repeat while changing level.
        SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(58,465));
        if(ui.difficulty()!=Difficulty::Easy)return 13;
        SendMessageW(panel,WM_KEYDOWN,'2',1L<<30);
        if(ui.difficulty()!=Difficulty::Easy)return 14;
        sparring::Pad pad{};
        pad.connected=true;pad.buttons=4;
        ui.update(pad);
        if(ui.difficulty()!=Difficulty::Easy)return 15;
        pad.buttons=0;ui.update(pad);
        pad.buttons=4;ui.update(pad);ui.update(pad);
        if(ui.difficulty()!=Difficulty::ExtraHard)return 16;
        pad.buttons=8;ui.update(pad);
        if(ui.difficulty()!=Difficulty::Easy)return 17;
        pad.buttons=0x10;ui.update(pad);ui.update(pad);
        if(!ui.playing())return 18;
        pad.buttons=8;ui.update(pad);
        if(ui.difficulty()!=Difficulty::Easy||!ui.playing())return 19;
        pad.buttons=0x10;ui.update(pad);
        if(ui.playing())return 20;
        key('2');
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
        ui.update(pad); // Start held while refocusing cannot resume a paused game.
        if(ui.playing())return 24;
        key('D');
        if(ui.defense_enabled()||ui.playing()||positions[0].x!=100)return 9;
        key('D');
        if(!ui.defense_enabled()||ui.playing())return 10;
        key('R');
        if(positions[1].x!=500 || positions[0].x!=100)return 7;
        key('P');
        key('K'); // A queued move cannot survive a difficulty reset.
        key('3');
        if(ui.playing()||ui.difficulty()!=Difficulty::Hard||positions[0].x!=100)return 21;
        key('P');Sleep(24);ui.update({});
        if(match.attacking(1))return 22;
        key('K');Sleep(24);ui.update({});
        if(match.move_id(1)!=martial::palm)return 23;
        key('R');
        key('P');
        SendMessageW(panel,WM_KEYDOWN,'X',0);
        for(int j=0;j<100&&ui.observations()==0;++j){Sleep(18);ui.update({});}
        SendMessageW(panel,WM_KEYUP,'X',0);
        if(!ui.observations())return 28;
        key('2');
        if(ui.observations())return 29;
        key('3');
        if(!ui.observations())return 30;
        key(VK_ESCAPE);
        if(ui.active() || !IsWindowEnabled(toggle) || IsWindow(panel))return 8;
    }
    DestroyWindow(owner);
    return 0;
}
