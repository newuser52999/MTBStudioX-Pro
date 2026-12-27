#pragma once
#include "../../../studio_pipeline/live_session.hpp"
#include <chrono>
#include <memory>
#include <windows.h>

namespace mtb::shell {
class LivePlay {
    using Clock=std::chrono::steady_clock;
    using Path=std::filesystem::path;
    HWND window_=nullptr;
    Path home_;
    std::unique_ptr<live::Session> game_;
    live::Input keys_{};
    Clock::time_point last_;
    std::wstring notice_;
    static constexpr COLORREF ink=RGB(13,22,36), slate=RGB(32,49,68), grid=RGB(41,61,78),
        white=RGB(236,244,255), faint=RGB(173,198,220), mint=RGB(103,227,204), gold=RGB(255,183,99);
    static constexpr int width=800,height=512;
    struct Canvas {
        HDC dc;
        void rect(int x,int y,int w,int h,COLORREF color)const{
            RECT r{x,y,x+w,y+h};
            SetDCBrushColor(dc,color);
            FillRect(dc,&r,reinterpret_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        }
        void text(int x,int y,const std::wstring& label,COLORREF color=white)const{
            SetTextColor(dc,color);
            TextOutW(dc,x,y,label.c_str(),static_cast<int>(label.size()));
        }
        void disk(int x,int y,int r,COLORREF color)const{
            SetDCBrushColor(dc,color);
            Ellipse(dc,x-r,y-r,x+r,y+r);
        }
        void robot(int x,int y,int direction,COLORREF color,bool guard=false,bool strike=false)const{
            rect(x-16,y-24,12,24,color);rect(x+4,y-24,12,24,color);
            rect(x-20,y-60,40,42,color);rect(x-17,y-91,34,27,color);
            rect(x-12,y-84,24,10,ink);rect(x+direction*7-3,y-81,6,4,white);
            const int reach=strike?51:22;
            rect(x+(direction<0?-reach:0),y-55,reach,10,color);
            disk(x+direction*reach,y-50,10,color);
            if(guard)rect(x+direction*33-3,y-82,6,62,white);
        }
    };
    void draw(const Canvas& c)const{
        const auto& g=*game_;
        const auto& e=g.scene;
        const wchar_t* titles[]={L"Jump",L"Combat",L"Racing",L"NPC movement"};
        const wchar_t* controls[]={L"Space   Jump",L"Auto approach     Down   Guard     Space   Strike",
                                   L"Left / Right   Steer     Up   Throttle     Down   Brake",
                                   L"Arrow keys   Move through both openings to the gold target"};
        c.rect(0,0,width,height,ink);
        c.text(22,16,std::wstring(L"MTBStudioX   /   ")+titles[g.mode],white);
        c.text(295,16,g.manual?L"PLAYER":g.custom?L"TRAINED AI":L"BUNDLED AI",mint);
        c.text(460,16,L"Seed  "+std::to_wstring(g.seed),faint);
        c.text(666,16,L"Goal   "+std::to_wstring(g.progress())+L" / "+std::to_wstring(g.goal()),gold);
        c.rect(20,55,760,280,slate);
        for(int i=0;i<19;++i)c.rect(20+i*40,55,1,280,grid);
        for(int i=0;i<7;++i)c.rect(20,55+i*40,760,1,grid);
        if(g.mode==0){
            c.rect(20,290,760,3,faint);
            for(auto h:g.jump.layout){
                int x=118+int((h.x-g.jump.body.x)*52);
                if(x<27||x>728)continue;
                const int size=int(h.height*52);
                c.rect(x,290-size,int(52*h.width),size,gold);
            }
            c.robot(118,290+int(52*g.jump.body.y),1,mint);
        }else if(g.mode==1){
            const auto& d=e.duel;
            c.rect(48,88,250,9,grid);c.rect(502,88,250,9,grid);
            c.rect(48,88,int(d.player*2.5),9,mint);c.rect(502,88,int(d.enemy*2.5),9,gold);
            c.text(48,62,L"Health  "+std::to_wstring(d.player),mint);
            c.text(502,62,L"Opponent  "+std::to_wstring(d.enemy),gold);
            c.text(318,120,L"Strike in  "+std::to_wstring(d.windup*100)+L" ms",d.windup<=2?gold:white);
            const int offset=int(52*d.gap);
            c.robot(400-offset,290,1,mint,d.guarding,d.recovery==4);
            c.robot(400+offset,290,-1,gold,false,d.windup==1);
            c.rect(30,290,740,3,faint);
        }else if(g.mode==2){
            const auto& r=e.race;
            for(int i=0;i<720;++i){
                const int center=200+int(r.center(i/6.)*17);
                c.rect(40+i,center-34,1,69,faint);
                c.rect(40+i,center-32,1,65,ink);
                if(i%22<11)c.rect(40+i,center,1,2,faint);
                if((i+1)%120==0)c.rect(39+i,center-34,3,69,(i+1)/120<=e.progress?mint:gold);
            }
            const int x=40+int(r.x*6),y=200+int(r.y*17);
            c.rect(x-10,y-7,20,14,mint);c.rect(x-4,y-5,8,10,slate);
            c.text(36,65,std::to_wstring(int(r.speed*3.6))+L" km/h     Limit  "+
                   std::to_wstring(int((r.limit(r.x)+2.5)*3.6)),white);
        }else{
            const auto& npc=e.npc;
            for(int i=0;i<2;++i){
                const int gap=195-int(npc.gaps[i]*34),x=60+(i+1)*44*5;
                c.rect(x-5,59,10,gap-81,faint);
                c.rect(x-5,gap+22,10,309-gap,faint);
            }
            c.disk(720,195-int(npc.gaps[2]*34),14,gold);
            c.disk(720,195-int(npc.gaps[2]*34),8,ink);
            c.disk(60+int(44*npc.pose.y),195-int(npc.pose.x*34),10,mint);
        }
        const auto state=g.status()==1?L"Passed":g.status()<0?L"Failed":g.paused?L"Paused":L"Running";
        c.text(22,349,state,g.status()<0?gold:mint);
        c.text(115,349,g.slow?L"0.5x":L"1.0x",faint);
        c.text(185,349,controls[g.mode]);
        c.text(22,390,L"P   Play / pause      M   Take over / AI      H   Half speed      R   Retry      N   New      Esc   Close");
        c.text(22,432,L"Player decisions   "+std::to_wstring(g.human_count),mint);
        c.text(22,468,notice_.empty()?(g.can_teach()?L"T   Save this win for the next Train agent run":
             L"Only wins with player decisions can be saved for training."):notice_,faint);
    }
    void paint(HWND w){
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(w,&ps);
        auto back=CreateCompatibleDC(dc);
        auto bitmap=CreateCompatibleBitmap(dc,width,height);
        auto old=SelectObject(back,bitmap);
        auto font=CreateFontW(-18,0,0,0,FW_MEDIUM,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        auto oldFont=SelectObject(back,font);
        SelectObject(back,GetStockObject(DC_BRUSH));
        SelectObject(back,GetStockObject(NULL_PEN));
        SetBkMode(back,TRANSPARENT);
        draw({back});
        BitBlt(dc,0,0,width,height,back,0,0,SRCCOPY);
        SelectObject(back,oldFont);
        SelectObject(back,old);
        DeleteObject(font);
        DeleteObject(bitmap);
        DeleteDC(back);
        EndPaint(w,&ps);
    }
    void key(WPARAM k,bool down,bool repeated){
        auto& g=*game_;
        if(k==VK_LEFT)keys_.left=down;
        if(k==VK_RIGHT)keys_.right=down;
        if(k==VK_UP)keys_.up=down;
        if(k==VK_DOWN)keys_.down=down;
        if(k==VK_SPACE)keys_.action=down;
        if(!down || repeated)return;
        if(k=='P' && !g.status()){g.paused=!g.paused;last_=Clock::now();}
        if(k=='M' && !g.status()){g.manual=!g.manual;keys_={};}
        if(k=='H')g.slow=!g.slow;
        if(k=='N'||k=='R'){g.restart(k=='N');notice_.clear();keys_={};}
        if(k=='T' && g.can_teach()){
            notice_=g.save(home_)?L"Saved locally. Select Train agent to include these decisions.":
                                  L"Already saved for this seed. Press N for a new scenario.";
        }
        if(k==VK_ESCAPE)DestroyWindow(window_);
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM a,LPARAM b){
        auto self=reinterpret_cast<LivePlay*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            self=static_cast<LivePlay*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
            self->window_=w;
        }
        if(self)try{
            if(msg==WM_CREATE)return SetTimer(w,1,16,nullptr)?0:-1;
            if(msg==WM_PAINT){self->paint(w);return 0;}
            if(msg==WM_ERASEBKGND)return 1;
            if(msg==WM_KILLFOCUS){self->game_->paused=true;self->keys_={};InvalidateRect(w,nullptr,FALSE);}
            if(msg==WM_KEYDOWN||msg==WM_KEYUP){
                self->key(a,msg==WM_KEYDOWN,(b&(1L<<30))!=0);
                if(self->window_)InvalidateRect(w,nullptr,FALSE);
                return 0;
            }
            if(msg==WM_TIMER){
                auto now=Clock::now();
                if(!self->game_->paused&&!self->game_->status()){
                    self->game_->advance(std::chrono::duration<double>(now-self->last_).count(),self->keys_);
                    InvalidateRect(w,nullptr,FALSE);
                }
                self->last_=now;
                return 0;
            }
            if(msg==WM_NCDESTROY){KillTimer(w,1);self->window_=nullptr;}
        }catch(...){
            self->game_->paused=true;
            self->notice_=L"Playtest paused. Check the local AI folder and retry.";
            InvalidateRect(w,nullptr,FALSE);
            return 0;
        }
        return DefWindowProcW(w,msg,a,b);
    }
public:
    bool active()const{return window_!=nullptr;}
    void close(){if(window_)DestroyWindow(window_);}
    void open(HWND parent,const Path& directory,int mode){
        if(directory.empty())throw std::runtime_error("missing playtest folder");
        if(window_ && game_->mode==mode){ShowWindow(window_,SW_RESTORE);SetForegroundWindow(window_);return;}
        close();
        home_=directory/L"Training";
        game_=std::make_unique<live::Session>(mode,1000000+static_cast<unsigned>(GetTickCount64()%1000000),home_);
        keys_={};
        notice_.clear();
        WNDCLASSW wc{};
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=L"MTBLivePlay";
        wc.lpfnWndProc=proc;
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("class");
        constexpr DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
        RECT rect{0,0,width,height};
        AdjustWindowRect(&rect,style,FALSE);
        if(!CreateWindowW(wc.lpszClassName,L"MTBStudioX Pro - Live play",style,CW_USEDEFAULT,CW_USEDEFAULT,
                    rect.right-rect.left,rect.bottom-rect.top,parent,nullptr,wc.hInstance,this))
            throw std::runtime_error("live play");
        ShowWindow(window_,SW_SHOW);
        SetFocus(window_);
    }
};
} // namespace mtb::shell
