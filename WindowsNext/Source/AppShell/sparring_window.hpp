#pragma once
#include "../../../studio_pipeline/sparring.hpp"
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
    static constexpr int width=720,height=390;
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
        void joint(int x,int y,int radius,COLORREF color)const{
            SetDCBrushColor(dc,color);
            Ellipse(dc,x-radius,y-radius,x+radius,y+radius);
        }
        void limb(int x,int y,int dx,int dy,COLORREF color)const{
            const auto pen=CreatePen(PS_SOLID,11,color);
            if(!pen)return;
            const auto previous=SelectObject(dc,pen);
            MoveToEx(dc,x,y,nullptr);
            LineTo(dc,x+dx,y+dy);
            SelectObject(dc,previous);
            DeleteObject(pen);
        }
        void fighter(int x,int dir,COLORREF color,bool moving,bool hit,bool block,bool down)const{
            if(down){
                rect(x-22,251,44,19,color);
                joint(x-dir*24,257,10,color);
                return;
            }
            const int stride=moving?int(9*std::sin(x*.12)):0;
            const int lean=hit?dir*7:0;
            limb(x,229,-dir*(14+stride),35,color);
            limb(x,229,dir*(14+stride),35,color);
            rect(x-15,193,30,39,color);
            rect(x-14+lean,164,28,25,color);
            rect(x-11+lean,171,22,9,ink);
            rect(x+dir*6+lean-3,173,6,5,paper);
            limb(x-dir*7,204,-dir*13,16,color);
            limb(x,201,dir*(hit?64:18),hit?0:7,color);
            joint(x+dir*(hit?64:19),hit?201:208,10,color);
            if(block)rect(x+dir*24-3,166,6,62,paper);
        }
    };
    void render(const Draw& d)const{
        const auto& match=bout_.match();
        const auto& positions=bout_.positions();
        d.rect(0,0,width,height,ink);
        d.rect(18,80,684,192,RGB(25,40,58));
        for(int x=40;x<=680;x+=40)d.rect(x,80,1,190,RGB(35,53,74));
        d.rect(40,270,640,2,dim);
        for(unsigned i=0;i<2;++i){
            const auto health=match.roster().active_health(i+1);
            const auto color=i?amber:blue;
            const int x=i?392:28;
            const unsigned hp=health?health->hp:0;
            const std::wstring title=i?(bout_.custom()?L"P2    Trained AI":L"P2    Bundled AI"):L"P1    Player";
            d.label(x,19,title,color);
            d.label(x+215,19,std::to_wstring(hp)+L" HP",paper);
            d.rect(x,48,300,10,RGB(45,65,86));
            const auto span=int(hp*300/1000);
            d.rect(x+(i?300-span:0),48,span,10,color);
            const auto& p=positions[i];
            d.fighter(40+int(p.x+p.width/2),i?-1:1,color,bout_.moving(i),
                      match.attacking(i+1),health&&health->blocking,!hp);
            const auto status=!hp?L"Out":match.attacking(i+1)?L"Strike":health->blocking?
                              L"Guard":bout_.moving(i)?L"Moving":L"Ready";
            d.label(i?618:36,94,status,color);
        }
        const auto winner=match.roster().round().state()==fighting::RoundState::TeamOneWins;
        const std::wstring state=bout_.finished()?(winner?L"Player wins":L"AI wins"):
                                  bout_.paused?L"Paused    /    P to play":L"Sparring";
        d.label((width-int(state.size())*9)/2,110,state);
        d.label(26,297,L"Move   Left / Right         Strike   Z or A button         Guard   X or B button");
        d.label(26,340,L"P   Play / pause               R   Restart                          Esc   End sparring",dim);
    }
    void paint(HWND window){
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(window,&ps);
        auto buffer=CreateCompatibleDC(dc);
        auto image=CreateCompatibleBitmap(dc,width,height);
        auto old=SelectObject(buffer,image);
        auto font=CreateFontW(-18,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        auto previous=SelectObject(buffer,font);
        SelectObject(buffer,GetStockObject(DC_BRUSH));
        SelectObject(buffer,GetStockObject(NULL_PEN));
        SetBkMode(buffer,TRANSPARENT);
        render({buffer});
        BitBlt(dc,0,0,width,height,buffer,0,0,SRCCOPY);
        SelectObject(buffer,old);
        SelectObject(buffer,previous);
        DeleteObject(font);
        DeleteObject(image);
        DeleteDC(buffer);
        EndPaint(window,&ps);
    }
    void pause(){bout_.pause();tapped_=false;}
    void key(WPARAM code,bool down,bool repeated){
        if(code==VK_ESCAPE&&down){close();return;}
        if(down&&!repeated){
            if(code=='R'){pause();bout_.restart();}
            if(code=='P'&&!bout_.finished()){
                if(bout_.paused){bout_.paused=false;last_=Clock::now();}
                else pause();
            }
        }
        if(!bout_.paused && !bout_.finished()){
            if(code==VK_LEFT)bout_.keys.left=down;
            if(code==VK_RIGHT)bout_.keys.right=down;
            if(code=='X')bout_.keys.block=down;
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
                self->window_=nullptr;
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
        constexpr DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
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
        if(!window_ || bout_.paused || bout_.finished())return;
        if(GetFocus()!=window_ || IsIconic(window_)){pause();return;}
        const auto now=Clock::now();
        const auto elapsed=std::chrono::duration<double>(now-last_).count();
        last_=now;
        const bool held=bout_.keys.attack;
        if(tapped_)bout_.keys.attack=true;
        const auto before=bout_.frames();
        bout_.advance(elapsed,player);
        bout_.keys.attack=held;
        if(bout_.frames()!=before){
            tapped_=false;
            InvalidateRect(window_,nullptr,FALSE);
        }
    }
};
} // namespace mtb::shell
