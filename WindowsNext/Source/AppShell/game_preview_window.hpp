#pragma once
#include "../../../studio_pipeline/game_preview.hpp"
#include "alpine_view.hpp"
#include <chrono>
#include <memory>
#include <windows.h>

namespace mtb::shell {
class GamePreviewWindow {
    using Clock=std::chrono::steady_clock;
    using Game=preview::Session;
    HWND window_=nullptr;
    std::unique_ptr<Game> game_;
    Clock::time_point last_{};
    bool blocked_=false;
    AlpineView alpine_;
    bool full_=false;
    RECT restored_{};
    static constexpr DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    void fullscreen(){
        if(!full_){
            MONITORINFO info{};info.cbSize=sizeof(info);
            if(!GetMonitorInfoW(MonitorFromWindow(window_,MONITOR_DEFAULTTONEAREST),&info))return;
            GetWindowRect(window_,&restored_);
            SetWindowLongPtrW(window_,GWL_STYLE,WS_POPUP|WS_VISIBLE);
            const RECT r=info.rcMonitor;
            SetWindowPos(window_,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
        }else{
            SetWindowLongPtrW(window_,GWL_STYLE,style|WS_VISIBLE);
            SetWindowPos(window_,nullptr,restored_.left,restored_.top,restored_.right-restored_.left,
                restored_.bottom-restored_.top,SWP_FRAMECHANGED|SWP_NOZORDER);
        }
        full_=!full_;
    }
    static constexpr int width=800,height=540;
    static constexpr int mid=265,base=458,scale=24;
    static constexpr COLORREF ink=RGB(12,21,34),panel=RGB(25,40,58),grid=RGB(43,62,82),
        white=RGB(235,242,255),dim=RGB(166,187,210),mint=RGB(103,226,219),
        gold=RGB(255,190,93),rose=RGB(248,133,148);
    static std::wstring number(double n){
        if(n<0)return L"-"+number(-n);
        const auto value=int(n*10+.5);
        return std::to_wstring(value/10)+L"."+std::to_wstring(value%10);
    }
    struct Canvas {
        HDC dc;
        void rect(int x,int y,int w,int h,COLORREF color)const{
            RECT box{x,y,x+w,y+h};
            SetDCBrushColor(dc,color);
            FillRect(dc,&box,reinterpret_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        }
        void disk(int x,int y,int r,COLORREF color)const{
            SetDCBrushColor(dc,color);
            Ellipse(dc,x-r,y-r,x+r+1,y+r+1);
        }
        void text(int x,int y,const std::wstring& value,COLORREF color=white)const{
            SetTextColor(dc,color);
            TextOutW(dc,x,y,value.c_str(),int(value.size()));
        }
        void car(int x,int y,double heading,COLORREF color)const{
            const double c=std::cos(heading),s=std::sin(heading);
            auto part=[&](int left,int top,int right,int bottom,COLORREF paint){
                const auto at=[&](int u,int v){return POINT{LONG(x+c*u-s*v),LONG(y+s*u+c*v)};};
                POINT shape[]{at(left,top),at(right,top),at(right,bottom),at(left,bottom)};
                SetDCBrushColor(dc,paint);
                Polygon(dc,shape,4);
            };
            part(-6,-11,6,11,ink);part(-5,-13,5,13,color);
            part(-4,-6,4,7,ink);part(-3,-2,3,4,color);
            part(-5,-13,-2,-10,white);part(2,-13,5,-10,white);
            part(-5,10,5,12,ink);
        }
    };
    void race(const Canvas& d)const{
        const auto& race=game_->race;
        const auto& player=race.cars[0].body;
        const double camera=player.x;
        constexpr int pixels=14;
        constexpr int road=int(preview::contact::roadHalfWidth*pixels+.5);
        const auto screen=[&](double y){return mid+int((y-player.center(camera))*pixels);};
        // Scroll with the player and draw the same road width used by physics.
        const int state=SaveDC(d.dc);
        IntersectClipRect(d.dc,18,66,512,466);
        for(int row=66;row<466;++row){
            const double distance=camera+double(308-row)/pixels;
            const int x=screen(player.center(distance));
            d.rect(x-road-4,row,2*road+8,1,(int(distance+20)%2)?white:rose);
            d.rect(x-road,row,2*road,1,RGB(53,70,88));
            if(int(distance+40)%4<2){
                const int lane=int(preview::Race::lane*pixels/2);
                d.rect(x-lane,row,2,1,dim);d.rect(x+lane,row,2,1,dim);
            }
            if(distance>=preview::Race::length && distance<preview::Race::length+1.)
                for(int i=0;i<22;++i)d.rect(x-road+i*6,row,6,1,((row/6+i)%2)?white:ink);
        }
        constexpr COLORREF colors[]{mint,gold,rose};
        for(int i=2;i>=0;--i){
            const auto& car=race.cars[i].body;
            if(race.cars[i].finish)continue;
            d.car(screen(car.y),308-int((car.x-camera)*pixels),car.heading,race.cars[i].flash?white:colors[i]);
        }
        RestoreDC(d.dc,state);
        d.text(546,76,L"SPRINT    /    120 m",dim);
        const wchar_t* labels[]{L"You",L"Rival 1",L"Rival 2"};
        for(int i=0;i<3;++i){
            const auto& car=race.cars[i];
            const int y=106+73*i;
            d.text(546,y,labels[i],colors[i]);
            d.text(660,y,car.finish<0?L"DNF":car.finish?number(car.finishTime)+L" s":
                number(car.body.x)+L" m");
            const wchar_t* stateText=car.finish?L"Done":car.flash?L"Contact":car.braking?L"Braking":
                car.passing>=0?(car.line>race.cars[car.passing].offset()?L"Pass right":L"Pass left"):L"Racing";
            d.text(546,y+37,stateText,car.flash?rose:dim);
            d.text(662,y+37,L"Passes "+std::to_wstring(car.passes),dim);
            d.rect(546,y+26,210,4,grid);
            d.rect(546,y+26,int(210*std::clamp(car.body.x/preview::Race::length,0.,1.)),4,colors[i]);
        }
        d.text(546,330,number(player.speed*3.6)+L" km/h   #"+std::to_wstring(race.place(0))+L" / 3");
        d.text(546,362,L"Contacts   "+std::to_wstring(race.cars[0].contacts)+L"     Rail   "+std::to_wstring(race.cars[0].penalties),dim);
        d.text(546,405,race.assist?L"A    Assist on":L"A    Assist off",mint);
        d.text(546,432,L"Arrows    Drive / brake",dim);
    }
    void navigation(const Canvas& d)const{
        const auto& n=game_->nav;
        const auto col=[](double x){return mid+int(x*scale);};
        const auto row=[](double y){return base-int(y*scale);};
        d.rect(col(-4),row(16),8*scale,16*scale,RGB(37,55,73));
        for(int i=0;i<=16;++i)d.rect(col(-4),row(i),8*scale,1,grid);
        for(int i=-4;i<=4;++i)d.rect(col(i),row(16),1,16*scale,grid);
        for(const auto& w:n.walls)d.rect(col(w.x),row(w.y+w.height),int(w.width*scale),5,dim);
        d.text(56,row(10)-10,L"Gate 2",dim);
        d.text(56,row(5)-10,L"Gate 1",dim);
        const int tx=col(n.target.x),ty=row(n.target.y);
        d.disk(tx,ty,12,rose);d.disk(tx,ty,9,panel);
        d.disk(col(n.player.x),row(n.player.y),7,mint);
        d.disk(col(n.npc.x),row(n.npc.y),6,gold);
        d.disk(col(n.npc.x),row(n.npc.y),2,ink);
        d.text(546,85,L"NAVIGATION",dim);
        d.text(546,129,L"You    /    Arrow keys",mint);
        d.text(546,163,L"NPC    /    "+std::wstring(n.arrived?L"Arrived":n.follow?L"Following":L"En route"),gold);
        d.text(546,197,n.follow?L"Target    /    Player":L"Target    /    Map pin",rose);
        d.text(546,250,L"Distance    "+number(std::hypot(n.npc.x-n.target.x,n.npc.y-n.target.y))+L" m");
        d.text(546,320,L"Click map to send NPC");
        d.text(546,350,L"F    Follow player");
        if(blocked_)d.text(546,405,L"Choose clear ground",rose);
    }
    void draw(const Canvas& d)const{
        const auto& g=*game_;
        d.rect(0,0,width,height,ink);
        d.rect(18,66,494,400,panel);
        d.rect(526,66,256,400,panel);
        d.text(20,20,g.racing()?L"AI racing":L"NPC navigation",mint);
        d.text(220,20,g.custom?L"Trained locally":L"Bundled model",dim);
        d.text(402,20,L"Layout "+std::to_wstring(g.seed),dim);
        d.text(620,20,g.finished()?L"Race complete":g.paused?L"Paused   /   P to play":L"Live",gold);
        if(g.racing())race(d);else navigation(d);
        d.text(22,492,L"P    Play / pause           R    Restart           N    New layout           Esc    Close",dim);
    }
    void paint(HWND w){
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(w,&ps);
        RECT area{};GetClientRect(w,&area);
        const int availableW=area.right,availableH=area.bottom;
        if(!availableW||!availableH){EndPaint(w,&ps);return;}
        const bool chase=game_->racing()&&!alpine_.overhead;
        const double ratio=chase?16./9:double(width)/height;
        const int tw=std::min(availableW,int(availableH*ratio+.5));
        const int th=std::min(availableH,int(availableW/ratio+.5));
        const int bw=chase?tw:width,bh=chase?th:height;
        auto back=CreateCompatibleDC(dc);
        auto bitmap=CreateCompatibleBitmap(dc,bw,bh);
        if(!back||!bitmap){
            if(bitmap)DeleteObject(bitmap);
            if(back)DeleteDC(back);
            EndPaint(w,&ps);
            return;
        }
        auto old=SelectObject(back,bitmap);
        auto font=CreateFontW(-18,0,0,0,FW_MEDIUM,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        auto oldFont=SelectObject(back,font);
        SelectObject(back,GetStockObject(DC_BRUSH));
        SelectObject(back,GetStockObject(NULL_PEN));
        SetBkMode(back,TRANSPARENT);
        try{
            if(chase)alpine_.draw(back,bw,bh,*game_);
            else draw({back});
            if(tw!=availableW||th!=availableH)FillRect(dc,&area,reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            SetStretchBltMode(dc,HALFTONE);
            SetBrushOrgEx(dc,0,0,nullptr);
            StretchBlt(dc,(availableW-tw)/2,(availableH-th)/2,tw,th,back,0,0,bw,bh,SRCCOPY);
        }catch(...){
            game_->pause();alpine_.stopPhoto();alpine_.overhead=true;
            SetWindowTextW(w,L"MTBStudioX Pro - Preview paused after rendering error");
        }
        SelectObject(back,oldFont);
        SelectObject(back,old);
        DeleteObject(font);
        DeleteObject(bitmap);
        DeleteDC(back);
        EndPaint(w,&ps);
    }
    void key(WPARAM k,bool down,bool repeated){
        auto& g=*game_;
        if(!g.paused){
            if(k==VK_LEFT)g.keys.left=down;
            if(k==VK_RIGHT)g.keys.right=down;
            if(k==VK_UP)g.keys.up=down;
            if(k==VK_DOWN)g.keys.down=down;
        }
        if(!down||repeated)return;
        if(g.racing() && (k=='P'||k=='C'||k=='R'||k=='N'))alpine_.stopPhoto();
        if(k=='P' && !g.finished()){
            if(g.paused){g.paused=false;last_=Clock::now();}
            else g.pause();
        }
        if(k=='R'||k=='N'){g.restart(k=='N');blocked_=false;}
        if(g.racing()){
            if(k=='C')alpine_.overhead=!alpine_.overhead;
            if(k=='Q')alpine_.quality();
            if(k=='T')alpine_.toggleTrace();
            if(k=='B' && alpine_.photo() && !alpine_.copyPhoto(window_))MessageBeep(MB_ICONWARNING);
            if(k=='L'){g.pause();alpine_.togglePhoto();}
            if(k==VK_F11)fullscreen();
        }
        if(k=='A' && g.racing())g.race.assist=!g.race.assist;
        if(k=='F' && !g.racing()){
            g.nav.follow=true;g.nav.until_decision=0;g.nav.arrived=false;
            g.nav.target={g.nav.player.x,g.nav.player.y};blocked_=false;
        }
        if(k==VK_ESCAPE)close();
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM a,LPARAM b){
        auto self=reinterpret_cast<GamePreviewWindow*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            self=static_cast<GamePreviewWindow*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
            self->window_=w;
        }
        if(self){
            auto& g=*self->game_;
            if(msg==WM_PAINT){self->paint(w);return 0;}
            if(msg==WM_ERASEBKGND)return 1;
            if(msg==WM_KILLFOCUS){g.pause();InvalidateRect(w,nullptr,FALSE);}
            if(msg==WM_LBUTTONDOWN && !g.racing()){
                const int x=short(LOWORD(b)),y=short(HIWORD(b));
                self->blocked_=!g.nav.set_target({double(x-mid)/scale,double(base-y)/scale});
                InvalidateRect(w,nullptr,FALSE);
                return 0;
            }
            if(msg==WM_KEYDOWN||msg==WM_KEYUP){
                self->key(a,msg==WM_KEYDOWN,(b&(1L<<30))!=0);
                if(self->window_)InvalidateRect(w,nullptr,FALSE);
                return 0;
            }
            if(msg==WM_NCDESTROY){self->alpine_.stopPhoto();g.pause();self->window_=nullptr;}
        }
        return DefWindowProcW(w,msg,a,b);
    }
public:
    static constexpr UINT Racing=252,Navigation=253;
    const AlpineView& view()const{return alpine_;}
    void close(){if(window_)DestroyWindow(window_);}
    const Game* active()const{return window_?game_.get():nullptr;}
    void show(HWND owner,const std::filesystem::path& settings,lab::Task task){
        if(window_ && game_->task==task){ShowWindow(window_,SW_RESTORE);SetForegroundWindow(window_);return;}
        const auto home=settings.empty()?std::filesystem::path{}:settings.parent_path()/L"AI"/L"Training";
        auto next=std::make_unique<Game>(task,lab::demo_seed,home);
        close();
        game_=std::move(next);
        blocked_=false;
        WNDCLASSW wc{};
        wc.lpfnWndProc=proc;
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName=L"MTBGamePreview";
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("class");
        alpine_.overhead=false;full_=false;
        const int units=std::clamp(std::min((GetSystemMetrics(SM_CXSCREEN)-40)/16,
                                         (GetSystemMetrics(SM_CYSCREEN)-100)/9),40,80);
        RECT r{0,0,game_->racing()?16*units:width,game_->racing()?9*units:height};
        AdjustWindowRect(&r,style,FALSE);
        const auto title=game_->racing()?L"MTBStudioX Pro - AI racing":L"MTBStudioX Pro - NPC navigation";
        if(!CreateWindowW(wc.lpszClassName,title,style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,
            r.bottom-r.top,owner,nullptr,wc.hInstance,this))throw std::runtime_error("preview");
        ShowWindow(window_,SW_SHOW);
        SetFocus(window_);
    }
    void update(const input::GamepadState& pad){
        if(!window_)return;
        if(alpine_.ready() && !IsIconic(window_))InvalidateRect(window_,nullptr,FALSE);
        if(game_->paused || game_->finished())return;
        if(GetFocus()!=window_ || IsIconic(window_)){game_->pause();return;}
        const auto now=Clock::now();
        game_->advance(std::chrono::duration<double>(now-last_).count(),pad);
        last_=now;
        InvalidateRect(window_,nullptr,FALSE);
    }
};
} // namespace mtb::shell
