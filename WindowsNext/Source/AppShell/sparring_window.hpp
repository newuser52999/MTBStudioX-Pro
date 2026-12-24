#pragma once
#include "../../../studio_pipeline/sparring.hpp"
#include "studio_surface.hpp"
#include <chrono>
#include <windows.h>

namespace mtb::shell {
// Optional input source and dashboard for the editor's existing fighting preview.
class SparringWindow {
    using Clock=std::chrono::steady_clock;
    HWND window_=nullptr;
    sparring::Bout bout_;
    Clock::time_point last_{};
    bool tapped_=false;
    StudioSurface stage_;
    StageWindowSize size_;
    studio::World world_;
    unsigned pending_=0;
    static constexpr int width=960,height=540;
    static constexpr COLORREF ink=RGB(12,21,34),paper=RGB(235,242,255),dim=RGB(166,187,210),
        blue=RGB(103,226,219),amber=RGB(255,180,99);
    struct Draw {
        HDC dc;
        void rect(int x,int y,int w,int h,COLORREF color)const{
            RECT area{x,y,x+w,y+h};
            SetDCBrushColor(dc,color);
            FillRect(dc,&area,reinterpret_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        }
        void label(int x,int y,const std::wstring& value,COLORREF color=paper)const{
            SetTextColor(dc,color);
            TextOutW(dc,x,y,value.c_str(),static_cast<int>(value.size()));
        }
    };
    void render(const Draw& d){
        const auto& match=bout_.match();
        d.rect(0,0,width,49,ink);
        d.rect(0,486,width,54,ink);
        for(unsigned i=0;i<2;++i){
            const auto health=match.roster().active_health(i+1);
            const auto color=i?amber:blue;
            const int x=i?643:17;
            const unsigned hp=health?health->hp:0;
            d.label(x,6,i?(bout_.custom()?L"Trained AI":L"Bundled AI"):L"Player",color);
            const auto status=!hp?L"Out":match.attacking(i+1)?martial::moves[martial::current(match,i+1)].label:
                health->blocking?L"Guard":bout_.moving(i)?L"Moving":L"Ready";
            d.label(x+111,6,status);
            d.label(x+235,6,std::to_wstring(hp)+L" HP",paper);
            d.rect(x,34,300,6,RGB(45,65,86));
            const auto span=int(hp*300/1000);
            d.rect(x+(i?300-span:0),34,span,6,color);
        }
        const auto winner=match.roster().round().state()==fighting::RoundState::TeamOneWins;
        d.label(405,2,bout_.finished()?(winner?L"Player wins":L"AI wins"):
              bout_.paused?L"Paused    /    P to play":L"Sparring    /    120 Hz");
        d.label(394,24,stage_.status(),dim);
        d.rect(0,457,width,29,ink);
        d.label(17,459,bout_.defense_enabled()?L"D    Defense on    /    100 demos":L"D    Defense off    /    Original policy",blue);
        d.label(380,459,L"AI blocks   "+std::to_wstring(bout_.blocks())+
            L"        Counters landed   "+std::to_wstring(bout_.counters()));
        d.label(792,459,L"D resets round",dim);
        d.label(17,489,L"Arrows   Move      Z   Jab      X   Guard      C   Roundhouse      V   Uppercut      N   Spinning heel      J   Side kick");
        d.label(17,513,L"P   Play / pause      R   Reset      Q   Quality      T   Rays      L   Path trace      M   12K export      F11   Fullscreen      Esc   Exit",dim);
    }
    void paint(HWND window){
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(window,&ps);
        RECT client{};GetClientRect(window,&client);
        int w=std::min(int(client.right),int(client.bottom*16/9));
        int h=std::min(int(client.bottom),int(client.right*9/16));
        if(w<=0||h<=0){EndPaint(window,&ps);return;}
        auto buffer=CreateCompatibleDC(dc);
        auto image=CreateCompatibleBitmap(dc,w,h);
        if(!buffer||!image){
            if(image)DeleteObject(image);
            if(buffer)DeleteDC(buffer);
            EndPaint(window,&ps);return;
        }
        auto old=SelectObject(buffer,image);
        auto font=CreateFontW(-18,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        auto previous=SelectObject(buffer,font);
        SelectObject(buffer,GetStockObject(DC_BRUSH));
        SelectObject(buffer,GetStockObject(NULL_PEN));
        SetBkMode(buffer,TRANSPARENT);
        int state=0;
        try{
            stage_.draw(buffer,w,h,studio::Mode::Fighting,&bout_,world_,nullptr);
            state=scaleHud(buffer,w,h);
            render({buffer});
        }
        catch(...){
            stage_.stopPhoto();pause();
            if(!state)state=scaleHud(buffer,w,h);
            Draw d{buffer};d.rect(0,0,width,height,ink);
            d.label(15,12,L"Rendering paused. Press Q to change quality or Esc to exit.");
        }
        RestoreDC(buffer,state);
        if(client.right!=w||client.bottom!=h)
            FillRect(dc,&client,reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        BitBlt(dc,(client.right-w)/2,(client.bottom-h)/2,w,h,buffer,0,0,SRCCOPY);
        SelectObject(buffer,old);
        SelectObject(buffer,previous);
        DeleteObject(font);
        DeleteObject(image);
        DeleteDC(buffer);
        EndPaint(window,&ps);
    }
    void pause(){bout_.pause();tapped_=false;pending_=0;}
    void key(WPARAM code,bool down,bool repeated){
        if(code==VK_ESCAPE&&down){close();return;}
        if(down&&!repeated){
            if(code==VK_F11)size_.fullscreen(window_);
            if(code=='T')stage_.toggleTrace();
            if(code=='L'){pause();stage_.togglePhoto();}
            if(code=='Q')stage_.quality();
            if(code=='B')stage_.copy(window_);
            if(code=='M'&&!stage_.master.active()){pause();stage_.save(window_,studio::Mode::Fighting,&bout_,world_,nullptr);}
            if(code=='P'||code=='R')stage_.stopPhoto();
            if(code=='R'){pause();bout_.restart();}
            if(code=='D'){stage_.stopPhoto();pause();bout_.set_defense(!bout_.defense_enabled());}
            if(code=='P'&&!bout_.finished()){
                if(bout_.paused){bout_.paused=false;last_=Clock::now();}
                else pause();
            }
        }
        if(!bout_.paused && !bout_.finished()){
            if(code==VK_LEFT)bout_.keys.left=down;
            if(code==VK_RIGHT)bout_.keys.right=down;
            if(code=='X')bout_.keys.block=down;
            const unsigned action=code=='C'?2:code=='V'?3:code=='N'?4:code=='J'?5:0;
            if(action){
                if(down){bout_.keys.technique=action;if(!repeated)pending_=action;}
                else if(bout_.keys.technique==action)bout_.keys.technique=0;
            }
            if(code=='Z'){
                bout_.keys.attack=down;
                if(down&&!repeated)tapped_=true;
            }
        }
        InvalidateRect(window_,nullptr,FALSE);
    }
    static LRESULT CALLBACK procedure(HWND w,UINT msg,WPARAM a,LPARAM b){
        auto self=reinterpret_cast<SparringWindow*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            self=static_cast<SparringWindow*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);
            SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
            self->window_=w;
        }
        if(self){
            if(msg==WM_PAINT){self->paint(w);return 0;}
            if(msg==WM_ERASEBKGND)return 1;
            if(msg==WM_KILLFOCUS){self->pause();InvalidateRect(w,nullptr,FALSE);}
            if(msg==WM_KEYDOWN||msg==WM_KEYUP){
                self->key(a,msg==WM_KEYDOWN,(b&(1L<<30))!=0);
                return 0;
            }
            if(msg==WM_NCDESTROY){
                self->pause();
                self->stage_.close();self->window_=nullptr;
                const auto owner=GetWindow(w,GW_OWNER);
                if(owner)EnableWindow(GetDlgItem(owner,142),TRUE);
            }
        }
        return DefWindowProcW(w,msg,a,b);
    }
public:
    static constexpr UINT Menu=251;
    SparringWindow(fighting::MatchRuntime& match,sparring::Positions& positions):bout_(match,positions){}
    bool active()const{return window_!=nullptr;}
    bool defense_enabled()const{return bout_.defense_enabled();}
    bool playing()const{return window_&&!bout_.paused&&!bout_.finished();}
    bool moving(unsigned i)const{return bout_.moving(i);}
    void close(){if(window_)DestroyWindow(window_);}
    void show(HWND owner,const std::filesystem::path& settings){
        if(window_){ShowWindow(window_,SW_RESTORE);SetForegroundWindow(window_);return;}
        bout_.start(settings.empty()?std::filesystem::path{}:settings.parent_path()/L"AI"/L"Training");
        WNDCLASSW wc{};
        wc.lpfnWndProc=procedure;
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName=L"MTBSparring";
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("window class");
        size_.reset();
        constexpr DWORD style=StageWindowSize::style;
        RECT rect{0,0,width,height};
        AdjustWindowRect(&rect,style,FALSE);
        if(!CreateWindowW(wc.lpszClassName,L"MTBStudioX Pro - AI sparring",style,CW_USEDEFAULT,CW_USEDEFAULT,
                          rect.right-rect.left,rect.bottom-rect.top,owner,nullptr,wc.hInstance,this))
            throw std::runtime_error("sparring window");
        EnableWindow(GetDlgItem(owner,142),FALSE);
        ShowWindow(window_,SW_SHOW);
        SetFocus(window_);
    }
    void update(const sparring::Pad& player){
        if(!window_)return;
        if(stage_.refresh(window_))InvalidateRect(window_,nullptr,FALSE);
        if(!window_ || bout_.paused || bout_.finished())return;
        if(GetFocus()!=window_ || IsIconic(window_)){pause();return;}
        const auto now=Clock::now();
        const auto elapsed=std::chrono::duration<double>(now-last_).count();
        last_=now;
        const auto heldMove=bout_.keys.technique;
        if(pending_)bout_.keys.technique=pending_;
        const bool held=bout_.keys.attack;
        if(tapped_)bout_.keys.attack=true;
        const auto before=bout_.frames();
        bout_.advance(elapsed,player);
        bout_.keys.attack=held;bout_.keys.technique=heldMove;
        if(bout_.frames()!=before){
            tapped_=false;pending_=0;
            InvalidateRect(window_,nullptr,FALSE);
        }
    }
};
} // namespace mtb::shell
