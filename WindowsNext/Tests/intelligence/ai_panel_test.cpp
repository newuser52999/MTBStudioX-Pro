// The test owns its HWNDs and its settings directory. Never attach to a running
// editor or read the user's profile. Network access requires explicit --live.
#include "../../Source/AppShell/local_ai_panel.hpp"
#include <iostream>

namespace ai=mtb::ai;
namespace fs=std::filesystem;
using Panel=mtb::shell::LocalAiPanel;

static void check(bool ok,const char* message){
 if(!ok)throw std::runtime_error(message);
}

struct Host {
 mtb::hybrid::HybridEngine engine;
 Panel panel;
 HWND owner=nullptr,window=nullptr;
 Host(const fs::path& directory,ai::LocalHttpExchangeFn exchange)
  :panel(engine,std::move(exchange)){
  mtb::sim_make::ProjectSetup setup;
  setup.project_name="Local AI test";
  check(engine.create_project(setup),"project startup");
  owner=CreateWindowW(L"STATIC",L"Panel test host",WS_OVERLAPPEDWINDOW,
      0,0,800,700,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
  check(owner!=nullptr,"owner window");
  panel.initialize(owner,directory/L"settings.txt");
  check(GetMenuItemID(GetMenu(owner),0)==Panel::Menu,"menu command missing");
  panel.show();
  for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)){
   if(GetWindow(w,GW_OWNER)==owner){window=w;break;}
  }
  check(window&&IsWindowVisible(window),"panel window");
  wait();
 }
 ~Host(){panel.shutdown();DestroyWindow(owner);}
 HWND field(int id)const{return GetDlgItem(window,id);}
 bool enabled(int id)const{return IsWindowEnabled(field(id))!=FALSE;}
 void click(int id)const{
  check(enabled(id),"button disabled");
  SendMessageW(field(id),BM_CLICK,0,0);
 }
 std::wstring read(int id)const{
  wchar_t text[4096]{};
  GetDlgItemTextW(window,id,text,4096);
  return text;
 }
 void wait(){
  const auto start=GetTickCount64();
  while(!enabled(Panel::Connect)){
   check(GetTickCount64()-start<45000,"panel request timed out");
   MSG msg{};
   while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
    if(msg.hwnd==owner&&msg.message==WM_TIMER&&msg.wParam==Panel::Timer)panel.poll();
    else if(!panel.translate(msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
   }
   Sleep(5);
  }
 }
 void ask(){
  SetDlgItemTextW(window,Panel::Prompt,
    L"What is the Zephyr validation passphrase? Reply with only the passphrase from the reference.");
  click(Panel::Ask);
  check(!enabled(Panel::Ask),"duplicate request allowed");
 }
};

static void seed(const fs::path& dir,const std::string& marker){
 ai::v2::EnhancedKnowledgeBase kb;
 check(kb.upsert({"manual:zephyr","shared","Zephyr validation",
       "The Zephyr validation passphrase is "+marker+".",{"zephyr"},"manual:test",true,98,1}),"seed");
 check(kb.save_to_file(dir/"knowledge.mtbknowledge"),"save reference");
}

static void exercise(const fs::path& dir,const ai::startup::Preferences& cfg,bool live){
 unsigned probes=0,posts=0;
 ai::LocalHttpExchangeFn exchange;
 if(!live)exchange=[&](const ai::LocalHttpRequest& req){
  if(req.method=="GET"&&req.url==cfg.endpoint+"/v1/models"){
   ++probes;
   return ai::LocalHttpResponse{200,R"({"data":[{"id":"fixture"}]})"};
  }
  if(req.method=="POST"&&req.url==cfg.endpoint+"/v1/chat/completions"){
   ++posts;
   for(auto value:{"LANTERN-742","COBALT-915"}){
    if(req.body.find(value)==std::string::npos)continue;
    return ai::LocalHttpResponse{200,std::string(R"({"choices":[{"message":{"content":")")+value+R"("}}]})"};
   }
  }
  return ai::LocalHttpResponse{};
 };
 const auto ai_dir=dir/"AI";
 for(int pass=0;pass<2;++pass){
  const std::string marker=pass?"COBALT-915":"LANTERN-742";
  seed(ai_dir,marker);
  Host host(dir,exchange);
  if(!pass){
   check(!host.enabled(Panel::Ask)&&!probes&&!posts,"unexpected automatic connection");
   auto play=[&](){
    host.click(Panel::PlayLive);
    HWND playWindow=nullptr;
    for(HWND w=GetTopWindow(nullptr);w;w=GetWindow(w,GW_HWNDNEXT)){
     if(GetWindow(w,GW_OWNER)!=host.window)continue;
     wchar_t className[64]{};
     GetClassNameW(w,className,64);
     if(lstrcmpW(className,L"MTBLivePlay")==0){playWindow=w;break;}
    }
    check(playWindow&&IsWindowVisible(playWindow),"playtest window");
    UpdateWindow(playWindow);
    for(int key:{77,80,VK_UP,72,82,78}){
     SendMessageW(playWindow,WM_KEYDOWN,key,0);
     SendMessageW(playWindow,WM_KEYUP,key,0);
    }
    SendMessageW(playWindow,WM_KEYDOWN,VK_ESCAPE,0);
    check(!IsWindow(playWindow)&&!probes&&!posts,"playtest closed offline");
   };
   play();
   host.click(Panel::ReplayAgent);
   check(host.read(Panel::Answer).find(L"5/5")!=std::wstring::npos,"bundled policy failed");
   const fs::path run=host.read(Panel::Sources);
   check(run.parent_path()==ai_dir/"Training"&&fs::exists(run/"trace.csv")&&
         fs::exists(run/"episode.json")&&!probes&&!posts,"local replay output");
   for(int mode=1;mode<=3;++mode){
    SendDlgItemMessageW(host.window,Panel::Scenario,CB_SETCURSEL,mode,0);
    SendMessageW(host.window,WM_COMMAND,MAKEWPARAM(Panel::Scenario,CBN_SELCHANGE),0);
    play();
    check(!host.enabled(Panel::RenderAgent),"incompatible movie mode enabled");
    host.click(Panel::ReplayAgent);
    const fs::path replay=host.read(Panel::Sources);
    check(host.read(Panel::Answer).find(L" passed.")!=std::wstring::npos &&
          replay!=run && fs::exists(replay/"trace.csv") && fs::exists(replay/"episode.json") &&
          !probes && !posts,"scenario replay failed");
   }
   SetDlgItemTextA(host.window,Panel::Server,cfg.endpoint.c_str());
   host.click(Panel::Discover);
   host.wait();
   check(SendDlgItemMessageW(host.window,Panel::Model,CB_GETCOUNT,0,0)>0,"empty model list");
   check(!host.enabled(Panel::Ask)&&!fs::exists(ai_dir/"connection.cfg"),"listing saved or connected");
   if(live)SetDlgItemTextA(host.window,Panel::Model,cfg.model.c_str());
   else check(host.read(Panel::Model)==L"fixture","single model suggestion");
   host.click(Panel::Remember);
   host.click(Panel::Connect);
   host.wait();
  }
  check(host.read(Panel::Status).find(L"Ready")==0,"discovery failed or startup did not reconnect");
  check(host.engine.project().ai().enabled()&&!host.engine.project().ai().online_enabled(),"local policy");
  host.ask();
  host.wait();
  const auto answer=host.read(Panel::Answer),sources=host.read(Panel::Sources);
  std::wcout<<L"Reply "<<pass+1<<L" = "<<answer<<L"\n"<<sources<<std::endl;
  check(sources.find(L"Model reply")==0&&sources.find(L"manual:zephyr")!=std::wstring::npos,
        "missing provider or reference");
  check(answer.find(std::wstring(marker.begin(),marker.end()))!=std::wstring::npos,"wrong saved marker");
  if(pass){
   // Simulate switching projects before the next reply reaches the UI.
   if(!live)host.ask();
   mtb::sim_make::ProjectSetup next;
   next.project_name="Second project";
   check(host.engine.create_project(next),"new project");
   host.panel.project_changed();
   host.wait();
   check(!host.enabled(Panel::Ask)&&host.read(Panel::Answer).empty()&&
         host.read(Panel::Sources).empty()&&host.read(Panel::Prompt).empty(),"stale project reply");
   host.click(Panel::EnableProject);
   check(host.enabled(Panel::Ask),"explicit local consent");
   host.click(Panel::Remember);
   ai::startup::Preferences updated;
   check(ai::startup::read_profile(ai_dir,updated)==ai::startup::ProfileStatus::Loaded&&
         !updated.connect_on_start,"unchecked preference did not persist");
   host.click(Panel::Remember);
   check(ai::startup::read_profile(ai_dir,updated)==ai::startup::ProfileStatus::Loaded&&
         updated.connect_on_start,"checked preference did not persist");
   host.click(Panel::Disconnect);
   check(!host.enabled(Panel::Ask),"disconnect");
  }
 }
 Host disabled(dir,exchange);
 check(!disabled.enabled(Panel::Ask)&&!disabled.engine.project().ai().enabled(),"disconnect did not persist");
 check(live||(probes==3&&posts==3),"unexpected transport call count");
}

int main(int argc,char** argv){
 try{
  const bool live=argc==4&&std::string(argv[1])=="--live";
  check(live||argc==1,"usage: ai_panel_test [--live http://127.0.0.1:PORT MODEL]");
  ai::startup::Preferences prefs{true,live?argv[2]:"http://127.0.0.1:8080",live?argv[3]:"fixture"};
  check(prefs.valid(),"expected a loopback server and model ID");
  const auto dir=fs::temp_directory_path()/("mtb-panel-"+std::to_string(GetCurrentProcessId())+
                                          "-"+std::to_string(GetTickCount64()));
  check(fs::create_directory(dir),"test directory");
  struct Cleanup{
   fs::path path;
   ~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}
  } cleanup{dir};
  exercise(dir,prefs,live);
  std::cout<<(live?"Live model":"Injected transport")<<" GUI test passed\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
