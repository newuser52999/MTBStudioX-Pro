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
 Host(const fs::path& directory,ai::LocalHttpExchangeFn exchange,Panel::DataPicker picker={})
  :panel(engine,std::move(exchange),std::move(picker)){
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
  const auto started=GetTickCount64();
  while(panel.data_pending()){
   check(GetTickCount64()-started<30000,"streaming operation timed out");
   MSG msg{};
   while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
   }
   Sleep(2);
  }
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

// Drive the real controls with a transport that deliberately gives a poor
// proposal, fails an ordinary answer and runs across a project transition.
static void exercise_learning(const fs::path& dir,const ai::startup::Preferences& cfg){
 namespace automatic=ai::v2::automatic;
 using Failure=automatic::Failure;
 const auto root=dir/"AI",file=root/"learning.mtblearn";
 unsigned probes=0,studies=0,requests=0;
 ai::LocalHttpExchangeFn exchange=[&](const ai::LocalHttpRequest& req){
  if(req.method=="GET"){
   ++probes;
   return ai::LocalHttpResponse{200,R"({"data":[{"id":"fixture"}]})"};
  }
  std::string answer;
  if(req.body.find("Research an RGBA")!=std::string::npos)answer="Point";
  else if(req.body.find("Research a streaming")!=std::string::npos)answer="59";
  else{++requests;return ai::LocalHttpResponse{503,{}};}
  ++studies;
  return ai::LocalHttpResponse{200,std::string(R"({"choices":[{"message":{"content":")")+answer+R"("}}]})"};
 };
 check(ai::startup::save_profile(root,cfg),"save automatic profile");
 {
  Host host(dir,exchange);
  check(!fs::exists(file)&&!studies&&host.enabled(Panel::Learn),"unexpected background research");
  host.click(Panel::Learn);
  host.wait();
  check(automatic::enabled(root)&&studies==2&&requests==0,"enabling auto-learning");
  check(host.enabled(Panel::Findings)&&host.enabled(Panel::Retest),"learning controls");
  host.click(Panel::Findings);
  check(host.read(Panel::Report).find(L"Coverage")!=std::wstring::npos&&
        host.read(Panel::Report).find(L"RowStream")!=std::wstring::npos,"test results");
  host.click(Panel::Findings);
  host.ask();
  host.wait();
  automatic::Record item;
  automatic::Store memory;
  check(requests==1&&memory.load_from_file(file)&&memory.lookup("observed:v1:model-inference",item)&&
        !item.verified&&item.outcome==ai::v2::LearningOutcome::Failed,"inference failure not captured");
  host.panel.observe_failure(Failure::Budget);
  host.wait();
  check(studies==3&&memory.load_from_file(file)&&memory.lookup("observed:v1:resize-memory-budget",item),
        "memory rejection should run only the buffer study");
  host.panel.observe_failure(Failure::Resize);
  host.wait();
  check(studies==4&&memory.load_from_file(file)&&memory.lookup("observed:v1:resize-job",item),
        "resize failure should run only the quality study");
  host.click(Panel::Retest);
  host.wait();
  check(studies==6&&memory.load_from_file(file)&&memory.size()==9,"retest grew identical evidence");
 }
 {
  Host host(dir,exchange);
  check(probes==2&&studies==6&&host.enabled(Panel::Findings),"cached startup issued more queries");
  check(!host.enabled(Panel::Online)&&!host.panel.render_plan().coverage,"unexpected web or render permission");
  check(host.panel.change_connectivity(true)&&host.enabled(Panel::Online),"Connectivity opt-in");
  check(host.panel.change_connectivity(false)&&!host.enabled(Panel::Online),"Connectivity off");
  host.click(Panel::Apply);
  host.wait();
  check(host.panel.render_plan().coverage&&studies==6,"fresh render checks without another model request");
  mtb::sim_make::ProjectSetup other;
  other.project_name="No research project";
  check(host.engine.create_project(other),"second project");
  host.panel.project_changed();
  check(!host.panel.render_plan().coverage,"render permission leaked to new project");
  check(host.panel.change_connectivity(true)&&!host.engine.project().setup().online_enabled,
        "loaded project network policy overwritten");
  host.click(Panel::EnableProject);
  host.wait();
  host.panel.observe_failure(Failure::Resize);
  host.wait();
  check(studies==6&&!host.enabled(Panel::Findings)&&!host.enabled(Panel::Retest),"project research leakage");
  host.click(Panel::Learn);
  host.wait();
  check(host.enabled(Panel::Retest)&&studies==6,"explicit research opt-in");
  host.click(Panel::Learn);
  host.panel.observe_failure(Failure::Resize);
  host.wait();
  check(!automatic::enabled(root)&&studies==6&&!host.enabled(Panel::Retest),"opt-out ignored");
 }
 std::cout<<"PASS auto-learning UI, cached restart, failure routing and project consent\n";
}

// Exercise the actual common dialogs in our own UI thread. No simulated global input.
struct NativePicker {
 HWND panel;
 const fs::path& file;
 const wchar_t* caption;
 ULONGLONG start=GetTickCount64();
 bool seen=false,sent=false,timed_out=false,entered=false;
 static inline thread_local NativePicker* active=nullptr;
 static BOOL CALLBACK find_edit(HWND child,LPARAM result){
  wchar_t kind[32]{};
  GetClassNameW(child,kind,32);
  if(lstrcmpiW(kind,L"Edit")!=0||!IsWindowVisible(child))return TRUE;
  // The Save As shell can give its editable combo a different resource ID.
  wchar_t parent[32]{};
  GetClassNameW(GetParent(child),parent,32);
  if(lstrcmpiW(parent,L"ComboBox")==0||GetFocus()==child){
   *reinterpret_cast<HWND*>(result)=child;
   return FALSE;
  }
  for(HWND w=child;w&&w!=GetAncestor(child,GA_ROOT);w=GetParent(w)){
   if(GetDlgCtrlID(w)==0x47c||GetDlgCtrlID(w)==0x480){
    *reinterpret_cast<HWND*>(result)=child;
    return FALSE;
   }
  }
  return TRUE;
 }
 static void CALLBACK tick(HWND,UINT,UINT_PTR,DWORD){
  auto* p=active;
  if(!p)return;
  const auto dialog=GetActiveWindow();
  if(!dialog||dialog==p->panel||GetWindow(dialog,GW_OWNER)!=p->panel)return;
  wchar_t title[128]{},kind[32]{};
  GetWindowTextW(dialog,title,128);
  GetClassNameW(dialog,kind,32);
  if(lstrcmpW(kind,L"#32770")!=0)return;
  if(GetTickCount64()-p->start>8000){
   p->timed_out=true;
   PostMessageW(dialog,WM_COMMAND,IDCANCEL,0);
   return;
  }
  if(lstrcmpW(title,p->caption)!=0||p->sent||!IsWindowVisible(dialog))return;
  if(!p->seen){p->seen=true;return;}
  if(!p->file.empty()&&!p->entered){
   HWND edit=nullptr;
   EnumChildWindows(dialog,find_edit,reinterpret_cast<LPARAM>(&edit));
   if(!edit)return;
   SetFocus(edit);
   p->entered=SetWindowTextW(edit,p->file.c_str())!=FALSE;
   return;
  }
  const auto button=GetDlgItem(dialog,p->file.empty()?IDCANCEL:IDOK);
  if(!button||!IsWindowEnabled(button))return;
  p->sent=true;
  PostMessageW(button,BM_CLICK,0,0);
 }
 static void choose(Host& host,int button,const fs::path& path){
  NativePicker picker{host.window,path,button==Panel::ImportData?
    L"Review local JSONL references":L"Export to a new JSONL file"};
  check(host.enabled(button),"native picker unavailable");
  const auto timer=SetTimer(nullptr,0,180,&tick);
  check(timer!=0,"native picker timer");
  std::cout<<(path.empty()?"Cancel ":"Accept ")<<(button==Panel::ImportData?"Open":"Save As")<<std::endl;
  active=&picker;
  host.click(button);
  active=nullptr;
  KillTimer(nullptr,timer);
  check(picker.seen,"native dialog title not found");
  check(path.empty()||picker.entered,"native filename edit unavailable");
  check(picker.sent,"native dialog button unavailable");
  check(!picker.timed_out,
        button==Panel::ImportData?"native Open did not respond":"native Save As did not respond");
 }
};

static void exercise_native(const fs::path& dir){
 fs::create_directories(dir);
 const auto cwd=fs::current_path();
 const auto input=dir/L"import \u03c0.jsonl",output=dir/L"export \u03c0.jsonl";
 const auto store=dir/"AI"/ai::native_data::filename;
 std::ofstream(input)<<R"({"schema":"mtb.knowledge.1","kind":"formula","id":"native","title":"Dialog fixture","source_ref":"fixture","summary":"Timing","content":"Tick","evidence_ref":"","tags":[]})"<<"\n";
 Host host(dir,{});
 NativePicker::choose(host,Panel::ImportData,{});
 check(!fs::exists(store)&&!host.enabled(Panel::DataSave),"Open cancel changed store");
 NativePicker::choose(host,Panel::ImportData,input);
 check(host.read(Panel::DataPreview).find(L"Dialog fixture")!=std::wstring::npos,"native preview");
 host.click(Panel::DataSave);
 host.click(Panel::ExportData);
 NativePicker::choose(host,Panel::DataSave,{});
 check(host.enabled(Panel::DataSave)&&!fs::exists(output),"Save As cancel lost review");
 NativePicker::choose(host,Panel::DataSave,output);
 ai::direct::Store db(std::make_shared<ai::native_data::Engine>(store));
 std::string expected,actual;
 std::ifstream file(output);
 std::getline(file,actual);
 check(ai::direct::export_one(db,"native",expected)&&expected==actual,
       "native Save As round trip");
 check(cwd==fs::current_path(),"native dialog changed working directory");
 std::cout<<"PASS native Open and Save As, cancellation and Unicode paths\n";
}

static void exercise_data(const fs::path& dir,const ai::startup::Preferences& cfg){
 fs::create_directories(dir);
 const auto input=dir/"input.jsonl",output=dir/"copy.jsonl",store=dir/"AI"/ai::native_data::filename;
 const std::string row=R"({"schema":"mtb.knowledge.1","kind":"formula","id":"clock","title":"Quartzclock","source_ref":"fixture","summary":"Timing","content":"Tick\n120","evidence_ref":"","tags":["clock"]})";
 unsigned calls=0;
 Host host(dir,[&](const ai::LocalHttpRequest&){
  ++calls;
  return ai::LocalHttpResponse{200,R"({"data":[{"id":"fixture"}]})"};
 },[&](bool save){return save?output:input;});
 SetDlgItemTextW(host.window,Panel::Prompt,L"unsent");
 std::ofstream(input)<<row<<"\n{}\n";
 host.click(Panel::ImportData);
 check(!host.enabled(Panel::DataSave)&&!fs::exists(store),"bad batch accepted");
 std::ofstream(input)<<row<<"\n";
 host.click(Panel::ImportData);
 check(host.read(Panel::DataPreview).find(L"Quartzclock")!=std::wstring::npos,"review missing");
 host.click(Panel::DataCancel);
 check(!fs::exists(store),"cancel wrote references");
 host.click(Panel::ImportData);
 std::ofstream(input)<<"{}\n";
 host.click(Panel::DataSave);
 ai::direct::Store db(std::make_shared<ai::native_data::Engine>(store));
 ai::direct::Entry entry;
 check(db.copy_by_id("direct:clock",entry)&&!entry.verified&&
       entry.domain=="shared"&&entry.confidence==0,"offline reviewed snapshot");
 std::ofstream(input)<<row<<"\n";
 host.click(Panel::ImportData);
 host.click(Panel::DataSave);
 check(host.read(Panel::Status).find(L"Import failed")==0,"duplicate accepted");
 host.click(Panel::ExportData);
 check(IsWindowVisible(host.field(Panel::DataFind))&&fs::exists(store),"native index missing");
 SetDlgItemTextW(host.window,Panel::DataQuery,L"absentterm");
 host.click(Panel::DataFind);
 check(!host.enabled(Panel::DataSave),"empty search exported a previous selection");
 SetDlgItemTextW(host.window,Panel::DataQuery,L"Quartzclock");
 host.click(Panel::DataFind);
 check(host.enabled(Panel::DataSave)&&host.read(Panel::DataPreview).find(L"Quartzclock")!=std::wstring::npos,
       "native ranked panel lookup");
 std::ofstream(output)<<"keep\n";
 host.click(Panel::DataSave);
 std::string line;
 {std::ifstream file(output);std::getline(file,line);}
 check(line=="keep","export overwrote a file");
 fs::remove(output);
 host.click(Panel::DataSave);
 std::string expected;
 {std::ifstream file(output);std::getline(file,line);}
 check(ai::direct::export_one(db,"clock",expected)&&line==expected,"export mismatch");
 check(!calls&&host.read(Panel::Prompt)==L"unsent","unexpected transport or prompt change");
 SetDlgItemTextA(host.window,Panel::Server,cfg.endpoint.c_str());
 SetDlgItemTextA(host.window,Panel::Model,cfg.model.c_str());
 host.click(Panel::Connect);
 host.wait();
 auto second=row;
 second.replace(second.find("clock"),5,"second");
 second.replace(second.find("Quartzclock"),11,"Zircontimer");
 std::ofstream(input)<<second<<"\n";
 host.click(Panel::ImportData);
 SendDlgItemMessageW(host.window,Panel::DataChoice,CB_SETCURSEL,1,0);
 host.click(Panel::DataSave);
 const auto hits=host.engine.ai_runtime().learning().recall("Zircontimer",ai::StudioDomain::Game,4);
 check(calls==1&&!hits.references.empty()&&hits.references.front().entry.id=="direct:second"&&
       hits.references.front().entry.domain=="game","live reference refresh");
 {
  std::ofstream stream(input,std::ios::binary);
  ai::direct::Record item;
  check(item.parse(row),"stream fixture");
  item.fields["content"]=std::string(15000,'x');
  for(int i=0;i<300;++i){
   item.fields["id"]="page-"+std::to_string(i);
   stream<<item.json()<<"\n";
  }
 }
 check(fs::file_size(input)>4194304,"small streaming fixture");
 SendMessageW(host.field(Panel::ImportData),BM_CLICK,0,0);
 check(host.panel.data_pending()&&!host.enabled(Panel::DataSave),"expected background review");
 host.click(Panel::DataCancel);
 check(db.size()==2,"cancelled stream changed knowledge");
 host.click(Panel::ImportData);
 check(host.read(Panel::Status).find(L"1-8 of 300")!=std::wstring::npos,"first preview page");
 host.click(Panel::DataNext);
 check(host.read(Panel::Status).find(L"9-16 of 300")!=std::wstring::npos,"next preview page");
 host.click(Panel::DataPrev);
 check(host.read(Panel::Status).find(L"1-8 of 300")!=std::wstring::npos,"previous preview page");
 std::ofstream(input)<<"{}\n";
 host.click(Panel::DataSave);
 check(db.size()==302&&db.copy_by_id("direct:page-299",entry)&&!entry.verified&&calls==1,
       "large reviewed stream was not committed locally");
 std::cout<<"PASS background import over 4 MiB, cancel, paging and reviewed snapshot\n";
 {
  ai::direct::Record item;
  check(item.parse(row),"chunk fixture");
  item.fields["id"]="large";
  item.fields["content"]=std::string(1100000,'x')+" ultratail";
  std::ofstream(input,std::ios::binary)<<item.json()<<"\n";
  host.click(Panel::ImportData);
  check(host.enabled(Panel::DataNext),"missing block pages");
  host.click(Panel::DataNext);
  check(host.read(Panel::DataPreview).find(L"Content block")!=std::wstring::npos,"missing block review");
  host.click(Panel::DataSave);
  check(db.size()==303,"chunk count changed reference count");
  fs::remove(output);
  host.click(Panel::ExportData);
  SetDlgItemTextW(host.window,Panel::DataQuery,L"ultratail");
  host.click(Panel::DataFind);
  check(host.enabled(Panel::DataSave),"missing final block search result");
  host.click(Panel::DataSave);
  std::ifstream file(output,std::ios::binary);
  check(std::getline(file,line)&&line==item.json()&&calls==1,"chunked panel export");
 }
 std::cout<<"PASS offline panel chunk review, final block search and export over 1 MiB\n";
 std::cout<<"PASS Local AI direct JSONL review, cancellation, import, export and live refresh\n";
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
  if(!live)exercise_native(dir/"native");
  if(!live)exercise_data(dir/"data",prefs);
  exercise(dir,prefs,live);
  if(!live)exercise_learning(dir/"automatic",prefs);
  std::cout<<(live?"Live model":"Injected transport")<<" GUI test passed\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
