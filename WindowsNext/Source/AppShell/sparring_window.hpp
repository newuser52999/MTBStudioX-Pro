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
    players::Memory memory_;
    std::filesystem::path training_;
    bool loaded_=false;
    sparring::Bout bout_;
    Clock::time_point last_{};
    bool tapped_=false;
    StudioSurface stage_;
    StageWindowSize size_;
    studio::World world_;
    unsigned pending_=0;
    unsigned previousButtons_=0;
    bool padReady_=false;
    static constexpr int tabX[]={16,108,222,316,456};
    static constexpr int tabY=452,tabHeight=30;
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
    // Hit testing and drawing share the centered 16:9 viewport.
    static RECT viewport(HWND window){
        RECT r{};GetClientRect(window,&r);
        const int w=std::min(int(r.right),int(r.bottom*16/9));
        const int h=std::min(int(r.bottom),int(r.right*9/16));
        const LONG x=(r.right-w)/2,y=(r.bottom-h)/2;
        return {x,y,x+w,y+h};
    }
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
        const auto& habits=memory_.get(unsigned(bout_.difficulty()));
        d.rect(0,49,width,27,RGB(19,33,48));
        const wchar_t* state=memory_.damaged()?L"Unreadable history":memory_.failed()?L"Save failed":
            !bout_.defense_enabled()?L"Original / no learning":!memory_.enabled()?L"Learning off":
            memory_.temporary()?L"Session learning":L"Learning locally";
        d.label(17,50,state,memory_.damaged()||memory_.failed()?amber:blue);
        d.label(230,50,L"Observations   "+std::to_wstring(habits.events));
        d.label(499,50,L"F2   Learning on / off",dim);
        d.label(729,50,L"F3   Clear this level",dim);
        d.rect(0,448,width,38,ink);
        for(unsigned i=0;i<std::size(sparring::profiles);++i){
            const bool chosen=bout_.defense_enabled()&&i==unsigned(bout_.difficulty());
            d.rect(tabX[i],tabY,tabX[i+1]-tabX[i]-4,tabHeight,chosen?blue:RGB(34,51,71));
            d.label(tabX[i]+10,tabY+3,std::to_wstring(i+1)+L"  "+sparring::profiles[i].name,chosen?ink:paper);
        }
        d.label(470,455,bout_.defense_enabled()?L"D   Trained":L"D   Original",amber);
        d.label(591,455,L"Blocks  "+std::to_wstring(bout_.blocks()));
        d.label(699,455,L"Counters  "+std::to_wstring(bout_.counters()));
        d.label(838,455,L"Breaks  "+std::to_wstring(bout_.breaks()));
        if(bout_.paused||bout_.finished()){
            d.label(17,487,L"Choose 1-4 or click a level to reset      D-pad left / right while paused      P or Start to play      R to restart");
        }else{
            d.label(17,487,L"Arrows  Move     Z  Jab     X  Guard     C  Roundhouse     V  Uppercut     N  Spinning heel     J  Side kick     K  Palm break");
        }
        d.label(17,512,L"P  Pause     D  Compare and reset     Q  Quality     T  Rays     L  Path trace     M  12K export     F11  Fullscreen     Esc  Exit",dim);
    }
    void paint(HWND window){
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(window,&ps);
        RECT client{};GetClientRect(window,&client);
        const auto view=viewport(window);
        const int w=view.right-view.left,h=view.bottom-view.top;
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
        BitBlt(dc,view.left,view.top,w,h,buffer,0,0,SRCCOPY);
        SelectObject(buffer,old);
        SelectObject(buffer,previous);
        DeleteObject(font);
        DeleteObject(image);
        DeleteDC(buffer);
        EndPaint(window,&ps);
    }
    void pause(){bout_.pause();tapped_=false;pending_=0;memory_.flush();}
    void selectLevel(unsigned i){
        if(i>=std::size(sparring::profiles))return;
        stage_.stopPhoto();
        pause();
        bout_.set_difficulty(sparring::Difficulty(i));
        InvalidateRect(window_,nullptr,FALSE);
    }
    void click(POINTS pt){
        const auto box=viewport(window_);
        if(pt.x<box.left||pt.x>=box.right||pt.y<box.top||pt.y>=box.bottom)return;
        const int x=MulDiv(pt.x-box.left,width,box.right-box.left);
        const int y=MulDiv(pt.y-box.top,height,box.bottom-box.top);
        if(y<tabY||y>=tabY+tabHeight)return;
        for(unsigned i=0;i<std::size(sparring::profiles);++i)
            if(x>=tabX[i]&&x<tabX[i+1]-4){selectLevel(i);return;}
    }
    void key(WPARAM code,bool down,bool repeated){
        if(code==VK_ESCAPE&&down){close();return;}
        if(down&&!repeated){
            if(code>='1'&&code<='4'){selectLevel(unsigned(code-'1'));return;}
            if(code==VK_F2||code==VK_F3){
                pause();stage_.stopPhoto();
                if(memory_.damaged()){
                    MessageBoxW(window_,L"Learning paused. Move sparring-habits.v1 out of AI/Training and reopen the editor. The unreadable file was preserved.",L"AI sparring",MB_OK|MB_ICONWARNING);
                }else if(code==VK_F2){
                    memory_.enable(!memory_.enabled());
                    bout_.restart();
                }else if(MessageBoxW(window_,L"Clear learned player habits on this difficulty and reset the round? Other levels stay unchanged.",
                                      L"AI sparring",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES){
                    memory_.clear(unsigned(bout_.difficulty()));
                    bout_.restart();
                }
                memory_.flush();
                InvalidateRect(window_,nullptr,FALSE);
                return;
            }
            if(code==VK_F11)size_.fullscreen(window_);
            if(code=='T')stage_.toggleTrace();
            if(code=='L'){pause();stage_.togglePhoto();}
            if(code=='Q')stage_.quality();
            if(code=='B')stage_.copy(window_);
            if(code=='M'&&!stage_.master.active()){pause();stage_.save(window_,studio::Mode::Fighting,&bout_,world_,nullptr);}
            if(code=='P'||code=='R')stage_.stopPhoto();
            if(code=='R'){pause();bout_.restart();}
            if(code=='D'){stage_.stopPhoto();pause();bout_.set_defense(!bout_.defense_enabled());}
            if(code=='P'){
                if(bout_.finished()){pause();bout_.restart();}
                if(bout_.paused){bout_.paused=false;last_=Clock::now();}
                else pause();
            }
        }
        if(!bout_.paused && !bout_.finished()){
            if(code==VK_LEFT)bout_.keys.left=down;
            if(code==VK_RIGHT)bout_.keys.right=down;
            if(code=='X')bout_.keys.block=down;
            const unsigned action=code=='C'?2:code=='V'?3:code=='N'?4:code=='J'?5:code=='K'?martial::palm:0;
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
            if(msg==WM_LBUTTONDOWN){self->click(MAKEPOINTS(b));return 0;}
            if(msg==WM_KILLFOCUS){self->padReady_=false;self->pause();InvalidateRect(w,nullptr,FALSE);}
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
    sparring::Difficulty difficulty()const{return bout_.difficulty();}
    bool learning()const{return memory_.enabled()&&bout_.defense_enabled();}
    unsigned observations()const{return memory_.get(unsigned(bout_.difficulty())).events;}
    bool defense_enabled()const{return bout_.defense_enabled();}
    bool playing()const{return window_&&!bout_.paused&&!bout_.finished();}
    bool moving(unsigned i)const{return bout_.moving(i);}
    void close(){if(window_)DestroyWindow(window_);}
    void show(HWND owner,const std::filesystem::path& settings){
        if(window_){ShowWindow(window_,SW_RESTORE);SetForegroundWindow(window_);return;}
        const auto directory=settings.empty()?std::filesystem::path{}:settings.parent_path()/L"AI"/L"Training";
        bout_.start(directory);
        if(!loaded_||directory!=training_){
            memory_.open(directory);
            loaded_=true;training_=directory;
        }
        bout_.attach(&memory_);
        WNDCLASSW wc{};
        wc.lpfnWndProc=procedure;
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName=L"MTBSparring";
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("window class");
        padReady_=false;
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
        if(!window_)return;
        if(GetFocus()!=window_ || IsIconic(window_)){padReady_=false;pause();return;}
        // Ignore buttons already held at connection or when regaining focus.
        const unsigned pressed=player.connected&&padReady_?player.buttons&~previousButtons_:0;
        previousButtons_=player.buttons;
        padReady_=player.connected;
        if((bout_.paused||bout_.finished())&&((pressed&12)==4||(pressed&12)==8)){
            const unsigned delta=(pressed&4)?3u:1u;
            selectLevel((unsigned(bout_.difficulty())+delta)%4);
            return;
        }
        if(pressed&0x10){
            key('P',true,false);
            return;
        }
        if(bout_.paused||bout_.finished())return;
        const auto now=Clock::now();
        const auto elapsed=std::chrono::duration<double>(now-last_).count();
        last_=now;
        const auto heldMove=bout_.keys.technique;
        if(pending_)bout_.keys.technique=pending_;
        const bool held=bout_.keys.attack;
        if(tapped_)bout_.keys.attack=true;
        const auto before=bout_.frames();
        bout_.advance(elapsed,player);
        if(bout_.finished())memory_.flush();
        bout_.keys.attack=held;bout_.keys.technique=heldMove;
        if(bout_.frames()!=before){
            tapped_=false;pending_=0;
            InvalidateRect(window_,nullptr,FALSE);
        }
    }
};
} // namespace mtb::shell
