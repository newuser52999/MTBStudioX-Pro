#pragma once
#include "../Core/hybrid_engine.hpp"
#include "../Core/local_ai_startup.hpp"
#include <chrono>
#include <future>
#include <stdexcept>
#include <shellapi.h>
#include "agent_lab.hpp"
#include "live_play.hpp"

namespace mtb::shell {

class LocalAiPanel {
 using Connection=ai::startup::Connection;
 using Preferences=ai::startup::Preferences;
 using StoreStatus=ai::startup::StoreStatus;
public:
 enum Control : int {
  Server=3101, Model, Remember, Connect, Disconnect, Folder,
  Status, Stores, Prompt, Ask, Answer, Sources, EnableProject, Discover, TrainAgent, ReplayAgent, RenderAgent, AgentRuns, Scenario, PlayLive
 };
private:
 hybrid::HybridEngine& engine_;
 ai::LocalHttpExchangeFn exchange_;
 HWND owner_=nullptr,window_=nullptr;
 HFONT font_=nullptr;
 std::filesystem::path directory_;
 AgentLab lab_;
 LivePlay live_;
 Preferences profile_;
 std::shared_ptr<Connection> connection_;
 std::future<std::shared_ptr<Connection>> opening_;
 std::future<ai::AiTaskResponse> answering_;
 std::future<ai::LocalModelProbeResult> listing_;
 std::wstring status_=L"Use Find models or enter @offline to search saved guidance without a server.";
 std::wstring stores_;
 bool initial_project_=true;
 bool discard_reply_=false;
 bool reply_failed_=false;
 bool busy()const{return lab_.running()||opening_.valid()||answering_.valid()||listing_.valid();}

 static std::wstring wide(const std::string& text) {
  if(text.empty())return {};
  const auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),
                                     static_cast<int>(text.size()),nullptr,0);
  if(!n)return L"[Invalid UTF-8]";
  std::wstring value(n,L'\0');
  MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),value.data(),n);
  return value;
 }
 std::string read(int id)const {
  const auto field=GetDlgItem(window_,id);
  std::wstring text(GetWindowTextLengthW(field)+1,L'\0');
  const int size=GetWindowTextW(field,text.data(),static_cast<int>(text.size()));
  const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),size,nullptr,0,nullptr,nullptr);
  if(n<=0)return {};
  std::string bytes(n,'\0');
  WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),size,bytes.data(),n,nullptr,nullptr);
  return bytes;
 }
 void set(int id,const std::wstring& value)const {
  if(window_)SetDlgItemTextW(window_,id,value.c_str());
 }
 void enable(int id,bool value)const {
  if(window_)EnableWindow(GetDlgItem(window_,id),value);
 }
 bool local_project()const {
  const auto& policy=engine_.project().ai();
  return engine_.project().open()&&policy.enabled()&&policy.provider()==sim_make::AiProvider::Local;
 }
 bool matches_connection()const {
  return connection_&&read(Server)==connection_->preferences.endpoint&&
         read(Model)==connection_->preferences.model;
 }
 void fields_changed() {
  if(!window_||busy()||!connection_)return;
  const bool current=matches_connection();
  enable(Ask,current&&local_project());
  set(Status,current?status_:L"Press Reconnect to use the edited settings.");
 }
 int scenario()const {
  return static_cast<int>(SendDlgItemMessageW(window_,Scenario,CB_GETCURSEL,0,0));
 }
 void refresh() {
  const bool connected=connection_!=nullptr;
  const bool project_ok=local_project();
  const auto label=listing_.valid()?L"Local AI  (finding models)":opening_.valid()?L"Local AI  (connecting)":answering_.valid()?L"Local AI  (working)":
      !connected?L"&Local AI":!project_ok?L"Local AI  (project off)":
      connection_->provider.ready()&&!reply_failed_?L"&Local AI  (ready)":L"&Local AI  (offline)";
  if(const auto menu=GetMenu(owner_)){
   ModifyMenuW(menu,Menu,MF_BYCOMMAND|MF_STRING,Menu,label);
   DrawMenuBar(owner_);
  }
  if(!window_)return;
  for(int id:{Server,Model,Remember,Connect,Discover,TrainAgent,ReplayAgent,Scenario,PlayLive})enable(id,!busy());
  enable(RenderAgent,!busy()&&scenario()==0);
  enable(Disconnect,!busy()&&(connected||profile_.connect_on_start));
  enable(Ask,!busy()&&project_ok&&matches_connection());
  enable(Prompt,!busy());
  ShowWindow(GetDlgItem(window_,EnableProject),
             connected&&!project_ok&&engine_.project().open()?SW_SHOWNA:SW_HIDE);
  enable(EnableProject,!busy()&&connected&&!project_ok&&engine_.project().open());
  set(Connect,connected?L"Reconnect":L"Connect");
  set(Ask,answering_.valid()?L"Working...":L"Ask");
  set(Status,listing_.valid()?L"Looking for models on the local server...":status_);
  set(Stores,connected&&!project_ok?L"This project has local AI turned off. Enable it to send a question.":stores_);
 }
 static std::wstring describe(StoreStatus state,std::size_t count) {
  switch(state){
   case StoreStatus::Missing:return L"no file";
   case StoreStatus::Invalid:return L"unreadable";
   case StoreStatus::Recovered:return std::to_wstring(count)+L" (backup)";
   default:return std::to_wstring(count);
  }
 }
 void release_connection() {
  if(!connection_)return;
  auto& runtime=engine_.ai_runtime();
  runtime.unregister_provider(&connection_->provider);
  runtime.learning().attach(nullptr);
  connection_.reset();
 }
 void update_models(const std::vector<std::string>& models,bool suggest) {
  if(!window_)return;
  const auto field=GetDlgItem(window_,Model);
  const auto previous=read(Model);
  SendMessageW(field,CB_RESETCONTENT,0,0);
  for(const auto& name:models){
   if(SendMessageW(field,CB_GETCOUNT,0,0)>=128)break;
   const auto text=wide(name);
   SendMessageW(field,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));
  }
  set(Model,wide(suggest&&models.size()==1?models.front():previous));
 }
 void discover() {
  Preferences input;
  input.endpoint=read(Server);
  if(!input.valid_endpoint()){
   set(Status,L"Enter a loopback HTTP address and port. Omit /v1.");return;
  }
  if(!SetTimer(owner_,Timer,100,nullptr))throw std::runtime_error("Local AI timer");
  listing_=std::async(std::launch::async,[config=input.config(),exchange=exchange_]{
   return ai::LocalLlmProvider(config,exchange).list_models();
  });
  refresh();
 }
 void finish_discovery() {
  const auto result=listing_.get();
  if(result.status==ai::LocalModelProbeStatus::Ready)update_models(result.models,true);
  refresh();
  if(result.status!=ai::LocalModelProbeStatus::Ready){
   set(Status,L"Could not list models. Check the address and local server.");return;
  }
  if(result.models.empty())set(Status,L"The server listed no models.");
  else if(result.models.size()==1)set(Status,L"Found one model. Press Connect or Reconnect to use it.");
  else{
   set(Status,result.models.size()>128?L"Choose from the first 128 models or type an ID.":
                                       L"Select a model ID and connect.");
   if(IsWindowVisible(window_))SendDlgItemMessageW(window_,Model,CB_SHOWDROPDOWN,TRUE,0);
  }
 }
 void start_connect() {
  if(busy())return;
  if(!SetTimer(owner_,Timer,100,nullptr))throw std::runtime_error("Local AI timer");
  opening_=std::async(std::launch::async,[profile=profile_,path=directory_,exchange=exchange_]{
   auto next=std::make_shared<Connection>(profile,exchange);
   next->open(path);
   return next;
  });
  status_=L"Checking local models and loading saved evidence...";
  stores_.clear();
  set(Answer,L"");set(Sources,L"");
  refresh();
 }
 void finish_connect() {
  auto next=opening_.get();
  release_connection();
  auto& runtime=engine_.ai_runtime();
  connection_=std::move(next);
  reply_failed_=false;
  runtime.learning()=connection_->learning;
  runtime.register_provider(&connection_->provider);
  update_models(connection_->provider.discovered_models(),false);
  if(initial_project_&&!engine_.project().ai().enabled())
   engine_.project().configure_ai(sim_make::AiProvider::Local,true,false);
  switch(connection_->status){
   case ai::LocalModelProbeStatus::Disabled:
    status_=L"Offline mode. Ask about a test name, file or compiler error.";break;
   case ai::LocalModelProbeStatus::Ready:
    status_=L"Ready  |  "+wide(connection_->preferences.model);break;
   case ai::LocalModelProbeStatus::ModelUnavailable:
    status_=L"Model ID not listed by this server. Check the ID and reconnect.";break;
   case ai::LocalModelProbeStatus::InvalidResponse:
    status_=L"Invalid model list. Check the server and reconnect.";break;
   default:status_=L"Server unavailable. Start it and reconnect to use the model.";break;
  }
  stores_=L"References: "+describe(connection_->references,connection_->reference_count)+
          L"     Learning records: "+describe(connection_->lessons,connection_->lesson_count);
  if(!connection_->provider.ready())stores_+=L"     Offline guidance only";
 }
 void ask() {
  if(busy()||!local_project()||!matches_connection())return;
  ai::AiTaskRequest request;
  request.prompt=read(Prompt);
  if(request.prompt.find_first_not_of(" \r\n\t")==std::string::npos||request.prompt.size()>16384){
   set(Sources,L"Enter a question of up to 16,384 UTF-8 bytes.");return;
  }
  const auto domain=ai::studio_from_engine(engine_.project().setup().engine);
  auto snapshot=engine_.ai_runtime();
  if(!SetTimer(owner_,Timer,100,nullptr))throw std::runtime_error("Local AI timer");
  discard_reply_=false;
  answering_=std::async(std::launch::async,
   [pinned=connection_,runtime=std::move(snapshot),question=std::move(request),domain]()mutable{
    return pinned->answer(std::move(runtime),question,domain);
   });
  set(Answer,L"");set(Sources,L"Looking up local evidence and preparing the answer...");
  refresh();
 }
 void finish_answer() {
  const auto answer=answering_.get();
  if(discard_reply_||!local_project())return;
  if(connection_->provider.ready()){
   reply_failed_=!answer.ok||answer.used_offline_fallback;
   status_=reply_failed_?L"No model reply. Check the server or try again.":
                         L"Ready  |  "+wide(connection_->preferences.model);
  }
  if(!answer.ok){
   set(Sources,L"No model reply or matching offline guidance. Check the server and reconnect.");
   if(!answer.warnings.empty())set(Answer,wide(answer.warnings.front()));
   return;
  }
  std::wstring body;
  for(wchar_t ch:wide(answer.text)){
   if(ch==L'\n'&&(body.empty()||body.back()!=L'\r'))body+=L'\r';
   body+=(ch==L'\0'?L'\ufffd':ch);
  }
  set(Answer,body);
  std::wstring sources=answer.used_offline_fallback?L"Offline guidance  |  ":L"Model reply  |  ";
  sources+=wide(answer.provenance);
  for(const auto& id:answer.local_evidence_ids)sources+=L"  |  "+wide(id);
  for(const auto& hit:answer.context_hits)sources+=L"  |  "+wide(hit.entry.id);
  set(Sources,sources);
 }
 void command(int id) {
  if(id==IDCANCEL){ShowWindow(window_,SW_HIDE);return;}
  if(id==Folder){
   std::error_code ec;
   if(!directory_.empty())std::filesystem::create_directories(directory_,ec);
   if(directory_.empty()||ec||reinterpret_cast<INT_PTR>(ShellExecuteW(window_,L"open",directory_.c_str(),
        nullptr,nullptr,SW_SHOWNORMAL))<=32)set(Status,L"Could not open the local AI folder.");
   return;
  }
  if(id==AgentRuns){
   const auto dir=lab_.run.empty()?directory_/L"Training":lab_.run;
   if(directory_.empty()||!is_directory(dir)||reinterpret_cast<INT_PTR>(
        ShellExecuteW(window_,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
    set(Status,L"Run the agent first to create a folder.");
   return;
  }
  if(busy())return;
  if(id==PlayLive){
   try{live_.open(window_,directory_,scenario());}
   catch(...){set(Answer,L"Cannot start live play. Check the active policy and AI folder.");}
   return;
  }
  if(id==TrainAgent||id==ReplayAgent||id==RenderAgent){
   try{
    if(!SetTimer(owner_,Timer,200,nullptr))throw std::runtime_error("timer");
    set(Answer,lab_.start(directory_,id==TrainAgent,id==RenderAgent,scenario()));
   }catch(...){
    set(Answer,L"Could not run the agent. Check the training folder, active policy and setup.");
   }
   if(!lab_.running())KillTimer(owner_,Timer);
   set(Sources,lab_.run.wstring());
   refresh();
   return;
  }
  if(id==Discover){discover();return;}
  if(id==Remember){
   const bool checked=IsDlgButtonChecked(window_,Remember)==BST_CHECKED;
   if(checked&&(profile_.endpoint!=read(Server)||profile_.model!=read(Model)||!connection_)){
    set(Status,L"Press Connect to save the startup settings.");return;
   }
   auto updated=profile_;
   updated.connect_on_start=checked;
   if(!profile_.valid()&&!checked){refresh();return;}
   if(ai::startup::save_profile(directory_,updated)){
    profile_=std::move(updated);
    refresh();
   }else{
    CheckDlgButton(window_,Remember,profile_.connect_on_start?BST_CHECKED:BST_UNCHECKED);
    set(Status,L"Could not save the startup preference.");
   }
  }else if(id==Connect){
   Preferences value;
   value.model=read(Model);
   value.endpoint=read(Server);
   value.connect_on_start=IsDlgButtonChecked(window_,Remember)==BST_CHECKED;
   if(!value.valid()){
    set(Status,L"Use a loopback HTTP address with a port and a model ID. Omit /v1.");return;
   }
   if(!ai::startup::save_profile(directory_,value)){
    set(Status,L"Could not save connection settings. Check the local AI folder.");return;
   }
   profile_=std::move(value);
   start_connect();
  }else if(id==Disconnect){
   auto disabled=profile_;
   disabled.connect_on_start=false;
   const bool saved=ai::startup::save_profile(directory_,disabled);
   release_connection();
   clear_conversation();
   if(saved)profile_=disabled;
   CheckDlgButton(window_,Remember,profile_.connect_on_start?BST_CHECKED:BST_UNCHECKED);
   status_=saved?L"Disconnected. Automatic connection is off.":
      L"Disconnected for this session. Could not update the startup preference.";
   stores_.clear();refresh();
  }else if(id==EnableProject&&connection_&&!local_project()){
   if(!engine_.project().configure_ai(sim_make::AiProvider::Local,true,false))
    status_=L"The project did not allow local AI.";
   refresh();
  }else if(id==Ask||id==IDOK)ask();
 }
 void build() {
  font_=CreateFontW(-17,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  const auto control=[&](LPCWSTR type,LPCWSTR text,int id,DWORD style,int x,int y,int w,int h){
   const auto child=CreateWindowExW(lstrcmpW(type,L"EDIT")==0?WS_EX_CLIENTEDGE:0,type,text,
    WS_CHILD|WS_VISIBLE|style,x,y,w,h,window_,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
    GetModuleHandleW(nullptr),nullptr);
   if(!child)throw std::runtime_error("Local AI control");
   SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font_?font_:GetStockObject(DEFAULT_GUI_FONT)),TRUE);
   return child;
  };
  constexpr DWORD edit=WS_TABSTOP|ES_AUTOHSCROLL;
  constexpr DWORD multi=WS_TABSTOP|ES_MULTILINE|WS_VSCROLL|ES_AUTOVSCROLL;
  constexpr DWORD button=WS_TABSTOP|BS_PUSHBUTTON;
  control(L"STATIC",L"Local server",0,0,18,14,214,24);
  control(L"STATIC",L"Model ID",0,0,396,14,286,24);
  const auto server=control(L"EDIT",wide(profile_.endpoint).c_str(),Server,edit,18,40,236,30);
  control(L"BUTTON",L"Find models",Discover,button,262,40,122,30);
  const auto model=control(L"COMBOBOX",L"",Model,WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWN|
                           CBS_AUTOHSCROLL,396,40,286,244);
  set(Model,wide(profile_.model));
  if(connection_)update_models(connection_->provider.discovered_models(),false);
  SendMessageW(server,EM_SETLIMITTEXT,128,0);
  SendMessageW(model,CB_LIMITTEXT,128,0);
  control(L"BUTTON",L"Connect on startup",Remember,WS_TABSTOP|BS_AUTOCHECKBOX,18,82,204,32);
  CheckDlgButton(window_,Remember,profile_.connect_on_start?BST_CHECKED:BST_UNCHECKED);
  control(L"BUTTON",L"Connect",Connect,button,230,82,122,32);
  control(L"BUTTON",L"Disconnect",Disconnect,button,362,82,132,32);
  control(L"BUTTON",L"Open AI folder",Folder,button,504,82,178,32);
  control(L"STATIC",L"",Status,SS_NOPREFIX|SS_ENDELLIPSIS,18,130,664,25);
  control(L"STATIC",L"",Stores,SS_NOPREFIX,18,158,664,42);
  control(L"STATIC",L"Question",0,0,18,205,104,24);
  control(L"STATIC",L"Agent",0,0,142,201,52,24);
  auto mode=control(L"COMBOBOX",L"",Scenario,WS_TABSTOP|CBS_DROPDOWNLIST,198,196,204,180);
  for(auto title:{L"Jump",L"Combat",L"Racing",L"NPC movement"})
   SendMessageW(mode,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(title));
  SendMessageW(mode,CB_SETCURSEL,0,0);
  control(L"BUTTON",L"Enable local AI for project",EnableProject,button,416,192,266,32);
  const auto prompt=control(L"EDIT",L"",Prompt,multi|ES_WANTRETURN,18,234,664,76);
  SendMessageW(prompt,EM_SETLIMITTEXT,16384,0);
  control(L"BUTTON",L"Live play",PlayLive,button,18,320,102,34);
  control(L"BUTTON",L"Train agent",TrainAgent,button,126,320,110,34);
  control(L"BUTTON",L"Replay agent",ReplayAgent,button,242,320,120,34);
  control(L"BUTTON",L"Make movie",RenderAgent,button,368,320,112,34);
  control(L"BUTTON",L"Run folder",AgentRuns,button,486,320,102,34);
  control(L"BUTTON",L"Ask",Ask,button,594,320,88,34);
  control(L"EDIT",L"",Answer,multi|ES_READONLY,18,362,664,172);
  control(L"STATIC",L"Sources",0,0,18,548,150,24);
  control(L"EDIT",L"",Sources,multi|ES_READONLY,18,574,664,62);
  refresh();
 }
 static LRESULT CALLBACK procedure(HWND w,UINT msg,WPARAM a,LPARAM b) {
  auto self=reinterpret_cast<LocalAiPanel*>(GetWindowLongPtrW(w,GWLP_USERDATA));
  if(msg==WM_NCCREATE){
   self=static_cast<LocalAiPanel*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);
   SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
   self->window_=w;
  }
  if(self)try{
   if(msg==WM_CREATE){self->build();return 0;}
   if(msg==WM_COMMAND&&((LOWORD(a)==Server&&HIWORD(a)==EN_CHANGE)||
      (LOWORD(a)==Model&&(HIWORD(a)==CBN_EDITCHANGE||HIWORD(a)==CBN_SELCHANGE)))){
    // The combo edit text is updated after CBN_SELCHANGE returns.
    PostMessageW(w,WM_APP+1,0,0);return 0;
   }
   if(msg==WM_COMMAND&&LOWORD(a)==Scenario&&HIWORD(a)==CBN_SELCHANGE){
    self->enable(RenderAgent,!self->busy()&&self->scenario()==0);
    return 0;
   }
   if(msg==WM_APP+1){self->fields_changed();return 0;}
   if(msg==WM_COMMAND&&HIWORD(a)==BN_CLICKED){self->command(LOWORD(a));return 0;}
   if(msg==WM_CLOSE){self->live_.close();ShowWindow(w,SW_HIDE);return 0;}
   if(msg==WM_NCDESTROY){
    self->window_=nullptr;
    if(self->font_)DeleteObject(self->font_);
    self->font_=nullptr;
   }
  }catch(...){
   if(msg==WM_CREATE)return -1;
   SetDlgItemTextW(w,Status,L"Local AI operation failed. Please reconnect.");
   return 0;
  }
  return DefWindowProcW(w,msg,a,b);
 }
public:
 static constexpr UINT Menu=250,Timer=51;
 explicit LocalAiPanel(hybrid::HybridEngine& engine,ai::LocalHttpExchangeFn exchange={})
  :engine_(engine),exchange_(std::move(exchange)){}
 LocalAiPanel(const LocalAiPanel&)=delete;
 LocalAiPanel& operator=(const LocalAiPanel&)=delete;
 void initialize(HWND owner,const std::filesystem::path& settings) {
  owner_=owner;
  const auto menu=CreateMenu();
  if(!menu)return;
  if(!AppendMenuW(menu,MF_STRING,Menu,L"&Local AI")||!SetMenu(owner_,menu)){
   DestroyMenu(menu);return;
  }
  if(!settings.empty())directory_=settings.parent_path()/L"AI";
  if(ai::startup::read_profile(directory_,profile_)==ai::startup::ProfileStatus::Invalid){
   status_=L"Invalid or unavailable local settings. Automatic connection is off.";
  }else if(profile_.connect_on_start)start_connect();
 }
 void show() {
  if(!window_){
   WNDCLASSW wc{};
   wc.hInstance=GetModuleHandleW(nullptr);
   wc.lpfnWndProc=procedure;
   wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
   wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);
   wc.lpszClassName=L"MTBLocalAI";
   if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
   constexpr DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
   RECT r{0,0,700,654};
   AdjustWindowRect(&r,style,FALSE);
   if(!CreateWindowW(wc.lpszClassName,L"MTBStudioX Pro - Local AI",style,
     CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,owner_,nullptr,wc.hInstance,this))return;
  }
  ShowWindow(window_,SW_RESTORE);
  SetForegroundWindow(window_);
  SetFocus(GetDlgItem(window_,connection_?Prompt:Model));
 }
 bool translate(MSG& message)const {
  return window_&&IsWindowVisible(window_)&&(window_==message.hwnd||IsChild(window_,message.hwnd))&&
         IsDialogMessageW(window_,&message);
 }
 void poll() {
  using namespace std::chrono_literals;
  try{
   if(lab_.running()){
    auto result=lab_.poll();
    if(result.empty())return;
    set(Answer,result);
    set(Sources,lab_.run.wstring());
   }
   if(listing_.valid()&&listing_.wait_for(0ms)==std::future_status::ready){
    KillTimer(owner_,Timer);
    finish_discovery();
    return;
   }
   if(opening_.valid()&&opening_.wait_for(0ms)==std::future_status::ready)finish_connect();
   else if(answering_.valid()&&answering_.wait_for(0ms)==std::future_status::ready)finish_answer();
   else if(busy())return;
  }catch(...){
   status_=L"Local AI operation failed. Please reconnect.";
   set(Sources,L"");
  }
  if(!busy())KillTimer(owner_,Timer);
  refresh();
 }
 void clear_conversation() {
  discard_reply_=true;
  set(Prompt,L"");set(Answer,L"");set(Sources,L"");
 }
 void project_changed() {
  initial_project_=false;
  clear_conversation();
  refresh();
 }
 void shutdown() {
  live_.close();
  KillTimer(owner_,Timer);
  release_connection();
 }
};

} // namespace mtb::shell
