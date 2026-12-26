#pragma once
#include "../Core/hybrid_engine.hpp"
#include "../Core/managed_llama_server.hpp"
#include "../Core/intelligence/automatic_learning.hpp"
#include "../Core/intelligence/gpu_latency.hpp"
#include "../Core/intelligence/direct_data.hpp"
#include <cstdio>
#include <functional>
#include <commdlg.h>
#include <chrono>
#include <future>
#include <stdexcept>
#include <shellapi.h>

namespace mtb::shell {
namespace automatic=ai::v2::automatic;

class LocalAiPanel {
 using Connection=ai::startup::Connection;
 using Preferences=ai::startup::Preferences;
 using StoreStatus=ai::startup::StoreStatus;
public:
 enum Control : int {
  Server=3101, Model, Remember, Connect, Disconnect, Folder,
  Status, Stores, Prompt, Ask, Answer, Sources, EnableProject, Discover, Managed, ModelFile, Browse,
  Learn, Retest, Learning, Findings, Report, QuestionLabel, AnswerLabel, SourcesLabel, ReportLabel,
  Online, Apply, RenderStatus, GpuTests, GpuStatus,
  ImportData, ExportData, DataLabel, DataChoice, DataPreview, DataSave, DataCancel, DataQuery, DataFind, DataNext, DataPrev
 };
 using DataPicker=std::function<std::filesystem::path(bool)>;
private:
 hybrid::HybridEngine& engine_;
 ai::LocalHttpExchangeFn exchange_;
 HWND owner_=nullptr,window_=nullptr;
 HFONT font_=nullptr;
 std::filesystem::path directory_;
 Preferences profile_;
 std::shared_ptr<Connection> connection_;
 std::shared_ptr<ai::startup::ManagedLlamaServer> server_;
 bool cancel_open_=false;
 std::future<std::shared_ptr<Connection>> opening_;
 std::future<ai::AiTaskResponse> answering_;
 std::future<ai::LocalModelProbeResult> listing_;
 std::wstring status_=L"Select Start llama.cpp and choose a GGUF, or connect to a running server.";
 std::wstring stores_;
 bool initial_project_=true;
 bool discard_reply_=false;
 bool reply_failed_=false;
 bool automatic_enabled_=false,show_results_=false;
 ai::v2::render_research::Options options_;
 upscale::RenderPlan plan_;
 bool gpu_enabled_=false,health_unsaved_=false;
 ai::v2::gpu::Evaluate evaluator_;
 std::string gpu_device_;
 ai::v2::gpu::LatencyWatch latency_;
 ai::v2::gpu::UmaStudyRecovery recovery_;
 bool live_observed_=false;
 std::shared_ptr<const GpuFilters> gpu_filters_;
 std::wstring gpu_status_,preview_metrics_;
 std::wstring research_status_,render_report_;
 bool online_allowed()const{
  return studying_allowed()&&engine_.preferences().online&&engine_.project().setup().online_enabled&&
         (initial_project_||engine_.project().ai().online_enabled());
 }
 automatic::Request pending_;
 std::future<automatic::Result> studying_;
 std::shared_ptr<std::atomic<bool>> cancel_study_;
 std::wstring study_status_,findings_;
 DataPicker pick_data_;
 bool reviewing_=false;
 static constexpr UINT_PTR DataTimer=52;
 std::shared_ptr<ai::direct::Review> batch_;
 long long first_row_=0;
 std::shared_ptr<std::atomic<bool>> cancel_data_;
 std::future<std::shared_ptr<ai::direct::Review>> staging_;
 std::future<std::shared_ptr<ai::direct::Store>> saving_;
 std::shared_ptr<ai::native_data::Engine> native_data_;
 bool more_data_=false;
 std::vector<std::string> data_ids_;
 std::string selected_json_;
 bool busy()const{return reviewing_||opening_.valid()||answering_.valid()||listing_.valid()||studying_.valid();}
 bool studying_allowed()const{
  return automatic_enabled_&&local_project()&&automatic::permitted(engine_.project().ai());
 }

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
 bool managed()const{return IsDlgButtonChecked(window_,Managed)==BST_CHECKED;}
 bool matches_files(const Preferences& value)const {
  return value.managed()==managed()&&(!managed()||value.gguf==read(ModelFile));
 }
 bool matches_connection()const {
  return connection_&&matches_files(connection_->preferences)&&read(Server)==connection_->preferences.endpoint&&
         read(Model)==connection_->preferences.model;
 }
 void fields_changed() {
  if(!window_||busy()||!connection_)return;
  const bool current=matches_connection();
  enable(Ask,current&&local_project());
  enable(Retest,current&&studying_allowed()&&connection_->provider.ready());
  set(Status,current?status_:L"Press Reconnect to use the edited settings.");
 }
 void refresh() {
  const bool connected=connection_!=nullptr;
  const bool project_ok=local_project();
  const auto label=studying_.valid()?L"Local AI  (learning)":listing_.valid()?L"Local AI  (finding models)":opening_.valid()?L"Local AI  (connecting)":answering_.valid()?L"Local AI  (working)":
      !connected?L"&Local AI":!project_ok?L"Local AI  (project off)":
      connection_->provider.ready()&&!reply_failed_?L"&Local AI  (ready)":L"&Local AI  (offline)";
  if(const auto menu=GetMenu(owner_)){
   ModifyMenuW(menu,Menu,MF_BYCOMMAND|MF_STRING,Menu,label);
   DrawMenuBar(owner_);
  }
  if(!window_)return;
  for(int id:{Server,Model,Remember,Connect,Managed})enable(id,!busy());
  enable(Discover,!busy()&&!managed());
  enable(ModelFile,!busy()&&managed());
  enable(Browse,!busy()&&managed());
  const bool cancellable=server_&&opening_.valid()&&!cancel_open_;
  enable(Disconnect,cancellable||(!busy()&&(connected||profile_.connect_on_start)));
  set(Disconnect,cancellable?L"Cancel":L"Disconnect");
  enable(Ask,!busy()&&project_ok&&matches_connection());
  enable(Prompt,!busy());
  CheckDlgButton(window_,Learn,studying_allowed()?BST_CHECKED:BST_UNCHECKED);
  enable(Learn,connected&&project_ok&&(!busy()||studying_.valid()));
  CheckDlgButton(window_,Online,options_.online&&online_allowed()?BST_CHECKED:BST_UNCHECKED);
  CheckDlgButton(window_,Apply,options_.apply&&studying_allowed()?BST_CHECKED:BST_UNCHECKED);
  enable(Online,connected&&studying_allowed()&&(!busy()||studying_.valid())&&
         (online_allowed()||(engine_.preferences().online&&engine_.project().setup().online_enabled)));
  enable(Apply,connected&&studying_allowed()&&(!busy()||studying_.valid()));
  const auto plan=render_plan();
  std::wstring render=plan.coverage ? (plan.alpha_linear ? L"Coverage + AlphaLinear" : L"Coverage active") :
    plan.alpha_linear ? L"AlphaLinear active" : L"Original renderer";
  if(studying_allowed()){
   if(!engine_.preferences().online)render+=L"   |   Web off. Choose Online optional in Connectivity.";
   else if(!engine_.project().setup().online_enabled)render+=L"   |   Web off for this project. Start a new project.";
   else if(options_.online&&online_allowed())render+=L"   |   "+(research_status_.empty()?std::wstring(L"Checking sources..."):research_status_);
   else render+=L"   |   Web sources off (OpenCV and W3C)";
  }
  set(RenderStatus,render);
  CheckDlgButton(window_,GpuTests,gpu_enabled_&&studying_allowed()?BST_CHECKED:BST_UNCHECKED);
  enable(GpuTests,connected&&studying_allowed()&&(!busy()||studying_.valid()));
  set(GpuStatus,!gpu_enabled_||!studying_allowed()?L"GPU tests off. Enable to verify DirectX 12 shaders on this device.":
      !gpu_status_.empty()?gpu_status_:studying_.valid()?L"Checking DirectX 12 shaders...":L"No active shader study.");
  enable(Retest,!busy()&&studying_allowed()&&matches_connection()&&connection_->provider.ready());
  enable(Findings,!busy()&&project_ok&&!findings_.empty());
  if(!project_ok||findings_.empty())show_results_=false;
  set(Findings,show_results_?L"Chat":L"Results");
  for(int id:{QuestionLabel,Prompt,AnswerLabel,Ask,Answer,SourcesLabel,Sources})
   ShowWindow(GetDlgItem(window_,id),show_results_||reviewing_?SW_HIDE:SW_SHOWNA);
  for(int id:{Report,ReportLabel})
   ShowWindow(GetDlgItem(window_,id),show_results_&&!reviewing_?SW_SHOWNA:SW_HIDE);
  for(int id:{DataLabel,DataChoice,DataPreview,DataSave,DataCancel})
   ShowWindow(GetDlgItem(window_,id),reviewing_?SW_SHOWNA:SW_HIDE);
  for(int id:{DataQuery,DataFind})
   ShowWindow(GetDlgItem(window_,id),reviewing_&&native_data_?SW_SHOWNA:SW_HIDE);
  ShowWindow(GetDlgItem(window_,DataNext),reviewing_&&(native_data_||batch_)?SW_SHOWNA:SW_HIDE);
  ShowWindow(GetDlgItem(window_,DataPrev),reviewing_&&batch_?SW_SHOWNA:SW_HIDE);
  enable(DataChoice,!data_pending());
  enable(DataPrev,batch_&&!data_pending()&&first_row_>0);
  enable(DataNext,!data_pending()&&(more_data_||(batch_&&first_row_+ai::direct::Review::page_size<batch_->size())));
  enable(DataSave,reviewing_&&!data_pending()&&(batch_||!selected_json_.empty()));
  enable(ImportData,!busy());
  enable(ExportData,!busy());
  if(!gpu_filters())preview_metrics_.clear();
  set(ReportLabel,preview_metrics_.empty()?L"Local experiments   /   learning.mtblearn":preview_metrics_);
  if(show_results_)set(Report,findings_);
  set(Learning,study_status_.empty()?L"Optional. Test resize methods and save evidence locally across projects.":study_status_);
  ShowWindow(GetDlgItem(window_,EnableProject),
             !reviewing_&&connected&&!project_ok&&engine_.project().open()?SW_SHOWNA:SW_HIDE);
  enable(EnableProject,!busy()&&connected&&!project_ok&&engine_.project().open());
  set(Connect,connected?L"Reconnect":managed()?L"Start":L"Connect");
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
 void stop_server() {
  if(server_)server_->stop();
  server_.reset();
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
 void choose_model() {
  std::wstring path(32768,L'\0');
  OPENFILENAMEW dialog{};
  dialog.lStructSize=sizeof(dialog);
  dialog.hwndOwner=window_;
  dialog.lpstrFilter=L"GGUF model (*.gguf)\0*.gguf\0";
  dialog.lpstrFile=path.data();
  dialog.nMaxFile=static_cast<DWORD>(path.size());
  dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
  if(GetOpenFileNameW(&dialog)){
   path.resize(std::wcslen(path.c_str()));
   set(ModelFile,path);
   fields_changed();
  }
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
 void update_counts() {
  stores_=L"References: "+describe(connection_->references,connection_->reference_count)+
          L"     Learning records: "+describe(connection_->lessons,connection_->lesson_count);
  if(!connection_->provider.ready())stores_+=L"     Offline guidance only";
 }
 void stop_study() {
  recovery_.cancel();
  latency_.reset_series();
  preview_metrics_.clear();
  if(cancel_study_)cancel_study_->store(true);
  pending_={};
  study_status_.clear();
  findings_.clear();
  set(Report,L"");
  show_results_=false;
  plan_={};gpu_filters_.reset();gpu_status_.clear();
  render_report_.clear();
  research_status_.clear();
 }
 void launch_study() {
  if(pending_.empty()||busy()||!connection_||!studying_allowed())return;
  if(!SetTimer(owner_,Timer,100,nullptr)){
   study_status_=L"Could not start the learning timer.";
   return;
  }
  cancel_study_=std::make_shared<std::atomic<bool>>(false);
  pending_.options=options_;
  pending_.options.online=options_.online&&online_allowed();
  auto policy=engine_.project().ai();
  // Public documentation is a separate permission from remote inference.
  // The untitled project uses the account's explicit Web sources choice.
  policy.configure(sim_make::AiProvider::Local,true,pending_.options.online);
  if(pending_.benchmark){
   recovery_.cancel();
   if(pending_.slowdown==ai::v2::gpu::Method::Original){
    plan_={};gpu_filters_.reset();gpu_status_.clear();
   }
   if(gpu_enabled_&&(!health_unsaved_||pending_.explicit_retest)){
    pending_.evaluate_gpu=evaluator_;pending_.device=gpu_device_;
   }
  }
  studying_=std::async(std::launch::async,
   [connection=connection_,path=directory_,policy,
    work=pending_,cancel=cancel_study_]{
    return automatic::run(path,policy,connection->provider,connection->knowledge.get(),work,*cancel);
   });
  study_status_=pending_.slowdown!=ai::v2::gpu::Method::Original?
     L"Repeated slow jobs. Rechecking DirectX 12 performance...":
     pending_.live?L"Saving live preview timings...":
     pending_.benchmark&&pending_.options.online?L"Checking public references, then testing local filters...":
     (pending_.benchmark||pending_.memory)?L"Researching and testing resize methods locally...":L"Saving a failure observation...";
  pending_={};
  refresh();
 }
 void schedule_study(bool repeat=false) {
  if(!connection_||!studying_allowed())return;
  if(connection_->provider.ready()){
   pending_.benchmark=pending_.memory=true;
   pending_.repeat|=repeat;
   pending_.explicit_retest|=repeat;
  }else pending_.observe(automatic::Failure::ModelStart);
  launch_study();
 }
 void finish_study() {
  auto result=studying_.get();
  if(*cancel_study_||!connection_||!studying_allowed())return;
  if(!result.error.empty()){
   plan_={};gpu_filters_.reset();gpu_status_.clear();
   research_status_=L"Study interrupted";
   study_status_=wide(result.error);return;
  }
  if(result.checked_render||!result.gpu_message.empty()){
   plan_=result.plan;
   render_report_.clear();
   if(gpu_enabled_&&!result.gpu_message.empty()){
    const auto& study=result.shader;
    latency_.reset_series();
    gpu_filters_=study.filters;
    if(result.retry_when_ready)recovery_.arm(std::chrono::steady_clock::now(),result.retry_delay);
    gpu_status_=gpu_filters_?L"Active   ":!options_.apply?L"Study only   ":L"Inactive   ";
    if(!study.device_lost&&!study.setup_failed&&!study.memory_deferred&&result.checked_gpu&&!result.after.paused()&&(study.area.passed||study.direct.passed||study.tiled.passed||study.half.passed||study.quad.passed))health_unsaved_=false;
    if(study.adapter.empty())gpu_status_=!result.health_message.empty()?wide(result.health_message):
      health_unsaved_?L"Could not save GPU failure. Retest required.":L"DX12 unavailable. See Results.";
    else{
     if(study.setup_failed)gpu_status_=L"DX12 setup failed. Retest required.   |   ";
     else if(study.memory_deferred)gpu_status_=result.retry_when_ready?
       L"Waiting for free memory   |   ":L"Memory check deferred. Retest required.   |   ";
     else if(study.area.passed)gpu_status_+=L"AreaCS   ";
     if(!study.setup_failed&&!study.memory_deferred&&study.enlargement!=ai::v2::gpu::Method::Original)
      gpu_status_+=wide(ai::v2::gpu::name(study.enlargement))+L"   ";
     gpu_status_+=wide(study.adapter);
     if(!result.health_message.empty())gpu_status_=L"Restricted   |   "+wide(result.health_message);

    }
    render_report_=L"DirectX 12   /   "+gpu_status_+L"\r\n"+wide(result.gpu_message)+L"\r\n\r\n";
   }
   if(result.checked_render)render_report_+=L"CPU render checks\r\n"+wide(result.render_message);
   if(options_.online&&online_allowed()){
    research_status_=wide(result.web.summary());
    render_report_+=L"\r\n\r\nPublic sources    /    Unverified\r\n"+wide(result.web.audit);
   }
   render_report_+=L"\r\n\r\n";
  }
  connection_->refresh_lessons(result.snapshot);
  engine_.ai_runtime().learning()=connection_->learning;
  update_counts();
  study_status_=wide(result.detail);
  if(result.tested) {
   study_status_+=result.proposal.choice?
    L" | Model: "+wide(ai::v2::resize_lab::name(*result.proposal.choice)):
    result.proposal.replied?L"  |  Unrecognized proposal":L"  |  Built-in search";
  }
  if(result.rows)study_status_+=(result.tested?L", ":L" | Model: ")+std::to_wstring(result.rows)+L" rows";
  if(result.tested||result.cached||result.stream_verified){
   automatic::Record failure,win;
   findings_=render_report_;
   if(result.snapshot->lookup(automatic::failure_id(),failure))
    findings_+=L"Sprite color and transparency\r\n"+wide(failure.why_explanation);
   if(result.snapshot->lookup(automatic::win_id(),win)&&win.verified){
    findings_+=L"\r\n"+wide(win.why_explanation)+L"\r\n"+wide(win.formula);
   }
   if(result.snapshot->lookup("verified:"+automatic::strip_id(),win)&&win.verified){
    findings_+=L"\r\n\r\n02    Output buffer memory\r\n"+wide(win.why_explanation)+L"\r\n"+wide(win.formula);
   }
  }
 }
 void toggle_render(int id) {
  if(!connection_||!studying_allowed())return;
  auto next=options_;
  const bool on=IsDlgButtonChecked(window_,id)==BST_CHECKED;
  if(id==GpuTests){
   if(ai::v2::render_research::save_gpu(directory_,on)){
    gpu_enabled_=on;
    stop_study();schedule_study();
   }else study_status_=L"Could not save GPU preference.";
   refresh();return;
  }
  if(id==Online){
   if(on&&(!engine_.preferences().online||!engine_.project().setup().online_enabled)){refresh();return;}
   next.online=on;
  }else next.apply=on;
  if(!ai::v2::render_research::save(directory_,next)){
   study_status_=L"Could not save the rendering preference.";
   refresh();return;
  }
  if(id==Online&&!initial_project_)
   engine_.project().configure_ai(sim_make::AiProvider::Local,true,on);
  options_=next;
  stop_study();
  schedule_study();
  refresh();
 }
 void toggle_learning() {
  if(!connection_||!local_project())return;
  const bool on=IsDlgButtonChecked(window_,Learn)==BST_CHECKED;
  if(!automatic::enable(directory_,on)){
   study_status_=L"Could not save the learning preference.";
   refresh();return;
  }
  automatic_enabled_=on;
  if(on){
   engine_.project().ai().set_research_enabled(true);
   schedule_study();
  }else{
   // Preserve the project's separately registered research sources.
   stop_study();
   study_status_=L"Automatic learning is off. Existing evidence is retained.";
  }
  refresh();
 }
 void start_connect() {
  if(busy())return;
  if(!SetTimer(owner_,Timer,100,nullptr))throw std::runtime_error("Local AI timer");
  cancel_open_=false;
  stop_study();
  if(server_&&!server_->matches(profile_))stop_server();
  if(profile_.managed()&&!server_)server_=std::make_shared<ai::startup::ManagedLlamaServer>(profile_);
  opening_=std::async(std::launch::async,[profile=profile_,path=directory_,exchange=exchange_,server=server_] ()mutable{
   if(server){
    server->start();
    exchange=[server](const ai::LocalHttpRequest& request){return server->exchange(request);};
   }
   auto next=std::make_shared<Connection>(profile,std::move(exchange));
   next->open(path);
   return next;
  });
  status_=server_?L"Starting llama.cpp and waiting for the model to load...":
                  L"Checking local models and loading saved evidence...";
  stores_.clear();
  set(Answer,L"");set(Sources,L"");
  refresh();
 }
 void finish_connect() {
  auto next=opening_.get();
  if(cancel_open_)return;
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
   case ai::LocalModelProbeStatus::Ready:
    status_=ready_status();break;
   case ai::LocalModelProbeStatus::ModelUnavailable:
    status_=L"Model ID not listed by this server. Check the ID and reconnect.";break;
   case ai::LocalModelProbeStatus::InvalidResponse:
    status_=L"Invalid model list. Check the server and reconnect.";break;
   default:status_=L"Server unavailable. Start it and reconnect to use the model.";break;
  }
  if(server_&&!server_->error().empty())status_=server_->error();
  update_counts();
  if(initial_project_&&automatic_enabled_&&local_project())
   engine_.project().ai().set_research_enabled(true);
  schedule_study();
 }
 std::wstring ready_status()const {
  return (server_?L"Ready  |  llama.cpp managed by editor  |  ":L"Ready  |  ")+
         wide(connection_->preferences.model);
 }
 void ask() {
  if(busy()||show_results_||!local_project()||!matches_connection())return;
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
  if(!answer.used_verified_measurement&&connection_->provider.ready()){
   reply_failed_=!answer.ok||answer.used_offline_fallback;
   if(reply_failed_&&studying_allowed())pending_.observe(automatic::Failure::Inference);
   status_=reply_failed_?L"No model reply. Check the server or try again.":
                         ready_status();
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
  std::wstring sources=answer.used_verified_measurement?L"Verified measurement  |  ":
                        answer.used_offline_fallback?L"Offline guidance  |  ":L"Model reply  |  ";
  sources+=wide(answer.provenance);
  for(const auto& id:answer.local_evidence_ids)sources+=L"  |  "+wide(id);
  for(const auto& hit:answer.context_hits)sources+=L"  |  "+wide(hit.entry.id);
  set(Sources,sources);
 }
 void disconnect(bool clear_managed=false) {
  stop_study();
  auto disabled=profile_;
  disabled.connect_on_start=false;
  if(clear_managed)disabled.gguf.clear();
  const bool saved=ai::startup::save_profile(directory_,disabled);
  stop_server();
  release_connection();
  clear_conversation();
  if(saved)profile_=std::move(disabled);
  CheckDlgButton(window_,Remember,profile_.connect_on_start?BST_CHECKED:BST_UNCHECKED);
  CheckDlgButton(window_,Managed,profile_.managed()?BST_CHECKED:BST_UNCHECKED);
  status_=saved?L"Disconnected. Automatic connection is off.":
     L"Disconnected for this session. Could not update the startup preference.";
  stores_.clear();
  refresh();
 }
 std::filesystem::path data_path(bool save) const {
  if(pick_data_)return pick_data_(save);
  std::wstring name(32768,L'\0');
  OPENFILENAMEW dialog{};
  dialog.lStructSize=sizeof(dialog);
  dialog.hwndOwner=window_;
  dialog.lpstrFilter=L"MTB AI references (*.jsonl)\0*.jsonl\0\0";
  dialog.lpstrTitle=save?L"Export to a new JSONL file":L"Review local JSONL references";
  dialog.lpstrDefExt=L"jsonl";
  dialog.lpstrFile=name.data();
  dialog.nMaxFile=static_cast<DWORD>(name.size());
  dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_HIDEREADONLY;
  if(!save)dialog.Flags|=OFN_FILEMUSTEXIST;
  if(save?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog))return name.c_str();
  if(CommDlgExtendedError())throw std::runtime_error("File dialog failed");
  return {};
 }
 void end_review(const std::wstring& message){
  reviewing_=false;
  KillTimer(window_,DataTimer);
  batch_.reset();
  cancel_data_.reset();
  native_data_.reset();
  set(DataQuery,L"");
  more_data_=false;
  data_ids_.clear();
  selected_json_.clear();
  SendDlgItemMessageW(window_,DataChoice,CB_RESETCONTENT,0,0);
  set(DataPreview,L"");
  status_=message;
  refresh();
 }
 void select_reference(){
  selected_json_.clear();
  const auto i=static_cast<std::size_t>(SendDlgItemMessageW(window_,DataChoice,CB_GETCURSEL,0,0));
  std::string json;
  if(i<data_ids_.size()&&native_data_&&native_data_->get(data_ids_[i].substr(7),json))
   selected_json_=std::move(json);
  set(DataPreview,selected_json_.empty()?L"This entry has no valid direct import metadata.":wide(selected_json_));
  enable(DataSave,!selected_json_.empty());
 }
 void load_page(const std::string& after){
  data_ids_=native_data_->page(after);
  more_data_=data_ids_.size()>100;
  if(more_data_)data_ids_.resize(100);
  enable(DataNext,more_data_);
 }
 void find_data(bool next=false){
  if(!native_data_)return;
  const auto query=read(DataQuery);
  if(next&&!query.empty()){set(Status,L"Press Find to search, or clear the query to browse.");return;}
  const auto cursor=next&&!data_ids_.empty()?data_ids_.back():std::string{};
  data_ids_.clear();
  more_data_=false;
  enable(DataNext,false);
  if(query.empty())load_page(cursor);
  else for(const auto& id:native_data_->search(query))data_ids_.push_back("direct:"+id);
  SendDlgItemMessageW(window_,DataChoice,CB_RESETCONTENT,0,0);
  for(const auto& id:data_ids_){
   const auto label=wide(id.substr(7));
   if(SendDlgItemMessageW(window_,DataChoice,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()))<0)
    throw std::runtime_error("Cannot list native matches");
  }
  SendDlgItemMessageW(window_,DataChoice,CB_SETCURSEL,0,0);
  select_reference();
  if(data_ids_.empty())set(DataPreview,L"No matches. Clear the search and press Find to list all references.");
  set(Status,L"MTB Native Data Engine | "+std::to_wstring(data_ids_.size())+L" local results");
 }
 void preview_import(){
  using Review=ai::direct::Review;
  const auto last=std::min(batch_->size(),first_row_+Review::page_size);
  set(DataPreview,wide(batch_->page(first_row_)));
  status_=L"Review "+std::to_wstring(first_row_+1)+L"-"+std::to_wstring(last)+
          L" of "+std::to_wstring(batch_->size())+L" unverified references. Import all saves every page.";
  refresh();
 }
 void cancel_data(){
  if(data_pending()){
   cancel_data_->store(true);
   status_=L"Stopping import...";
   refresh();
  }else end_review(L"Cancelled. No changes saved.");
 }
 void finish_data(){
  using namespace std::chrono_literals;
  if(staging_.valid()){
   if(staging_.wait_for(0ms)!=std::future_status::ready)return;
   KillTimer(window_,DataTimer);
   batch_=staging_.get();
   if(cancel_data_->load())return end_review(L"Import cancelled.");
   if(!batch_)return end_review(L"Check file access, disk space, JSONL records and duplicate IDs.");
   first_row_=0;
   preview_import();
   SetFocus(GetDlgItem(window_,DataChoice));
   return;
  }
  if(!saving_.valid()||saving_.wait_for(0ms)!=std::future_status::ready)return;
  KillTimer(window_,DataTimer);
  auto db=saving_.get();
  if(!db&&cancel_data_->load())return end_review(L"Import cancelled. No changes saved.");
  if(!db)return end_review(L"Import failed. Check IDs, disk space, folder lock and store health.");
  if(connection_){
   connection_->knowledge=db;
   connection_->references=StoreStatus::Loaded;
   connection_->reference_count=db->size();
   connection_->learning.replace_references(db);
   engine_.ai_runtime().learning()=connection_->learning;
   update_counts();
  }
  end_review(L"Imported "+std::to_wstring(batch_->size())+L" unverified local reference(s).");
 }
 void review_data(int id){
  if(directory_.empty()){set(Status,L"Local AI folder unavailable.");return;}
  reviewing_=true;
  refresh();
  const auto add=[&](const std::wstring& option){
   if(SendDlgItemMessageW(window_,DataChoice,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(option.c_str()))<0)
    throw std::runtime_error("Cannot list references");
  };
  if(id==ImportData){
   const auto path=data_path(false);
   if(path.empty())return end_review(L"Import cancelled.");
   for(auto domain:{L"shared",L"game",L"asset3d",L"animation",L"movie",L"simulation"})add(domain);
   SendDlgItemMessageW(window_,DataChoice,CB_SETCURSEL,0,0);
   set(DataLabel,L"Import into");
   set(DataSave,L"Import all");
   status_=L"Checking local records. Cancel to stop.";
   cancel_data_=std::make_shared<std::atomic<bool>>(false);
   if(!SetTimer(window_,DataTimer,40,nullptr))return end_review(L"Could not start import timer.");
   staging_=std::async(std::launch::async,[path,cancel=cancel_data_]{
    std::ifstream file(path,std::ios::binary);
    return ai::direct::Review::stage(file,cancel.get());
   });
   refresh();
   return;
  }else{
   native_data_=ai::native_data::Engine::browse(directory_);
   load_page({});
   if(data_ids_.empty())return end_review(L"No direct references to export.");
   for(const auto& key:data_ids_)add(wide(key.substr(7)));
   set(DataLabel,L"Reference ID");
   set(DataSave,L"Save copy...");
   status_=L"MTB Native Data Engine | Find searches all pages. Clear and Find to restart.";
  }
  SendDlgItemMessageW(window_,DataChoice,CB_SETCURSEL,0,0);
  if(native_data_)select_reference();
  refresh();
  SetFocus(GetDlgItem(window_,DataChoice));
 }
 void save_data(){
  if(native_data_){
   if(selected_json_.empty())return;
   const auto path=data_path(true);
   if(path.empty())return;
   if(_wcsicmp(path.extension().c_str(),L".jsonl")!=0){set(Status,L"Choose a new .jsonl file.");return;}
   const auto bytes=selected_json_+"\n";
   FILE* out=nullptr;
   if(_wfopen_s(&out,path.c_str(),L"wbx")!=0){set(Status,L"Choose a new, writable filename. Existing files are protected.");return;}
   const auto count=std::fwrite(bytes.data(),1,bytes.size(),out);
   if(std::fclose(out)!=0||count!=bytes.size()){
    set(Status,L"Export incomplete. Check disk space and discard the partial file.");return;
   }
   return end_review(L"Exported one local reference.");
  }
  if(!batch_||data_pending())return;
  status_=L"Saving reviewed references locally...";
  if(!SetTimer(window_,DataTimer,40,nullptr))return end_review(L"Could not start import timer.");
  saving_=std::async(std::launch::async,[dir=directory_,domain=read(DataChoice),rows=batch_,cancel=cancel_data_]{
   return ai::direct::save_reviewed(dir,domain,*rows,cancel.get());
  });
  refresh();
 }
 void command(int id) {
  if(reviewing_){
   if(id==DataCancel||id==IDCANCEL)cancel_data();
   else if(data_pending())return;
   else if(batch_&&id==DataNext&&first_row_+ai::direct::Review::page_size<batch_->size()){
    first_row_+=ai::direct::Review::page_size;
    preview_import();
   }else if(batch_&&id==DataPrev&&first_row_>0){
    first_row_-=ai::direct::Review::page_size;
    preview_import();
   }
   else if(id==DataSave)save_data();
   else if(id==DataFind)find_data();
   else if(id==DataNext)find_data(true);
   return;
  }
  if((id==ImportData||id==ExportData)&&!busy()){review_data(id);return;}
  if(id==IDCANCEL){ShowWindow(window_,SW_HIDE);return;}
  if(id==Folder){
   std::error_code ec;
   if(!directory_.empty())std::filesystem::create_directories(directory_,ec);
   if(directory_.empty()||ec||reinterpret_cast<INT_PTR>(ShellExecuteW(window_,L"open",directory_.c_str(),
        nullptr,nullptr,SW_SHOWNORMAL))<=32)set(Status,L"Could not open the local AI folder.");
   return;
  }
  if((id==Online||id==Apply||id==GpuTests)&&(!busy()||studying_.valid())){toggle_render(id);return;}
  if(id==Learn&&(!busy()||studying_.valid())){toggle_learning();return;}
  if(id==Disconnect&&server_&&opening_.valid()){
   cancel_open_=true;
   stop_server();
  }else if(busy())return;
  if(id==Retest){
   if(matches_connection()&&connection_->provider.ready())schedule_study(true);
   return;
  }
  if(id==Findings&&local_project()&&!findings_.empty()){
   show_results_=!show_results_;
   refresh();
   return;
  }
  if(id==Managed){
   if(!managed()&&profile_.managed()){
    disconnect(true);
    return;
   }
   if(managed()){
    if(read(Server)=="http://127.0.0.1:8080")set(Server,L"http://127.0.0.1:18080");
    if(read(Model).empty())set(Model,L"mtb-local");
    if(read(ModelFile).empty())set(ModelFile,ai::startup::ManagedLlamaServer::bundled_model());
    CheckDlgButton(window_,Remember,BST_CHECKED);
   }
   refresh();
   fields_changed();
   if(managed())set(Status,read(ModelFile).empty()?L"Choose a GGUF file, then start the local server.":
                               L"Press Start or Reconnect to apply the selected model.");
   return;
  }
  if(id==Browse){if(managed())choose_model();return;}
  if(id==Discover){if(!managed())discover();return;}
  if(id==Remember){
   const bool checked=IsDlgButtonChecked(window_,Remember)==BST_CHECKED;
   if(checked&&(!matches_files(profile_)||profile_.endpoint!=read(Server)||profile_.model!=read(Model)||!connection_)){
    set(Status,managed()?L"Press Start or Reconnect to save the startup settings.":
                         L"Press Connect or Reconnect to save the startup settings.");return;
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
   if(managed()){
    value.gguf=read(ModelFile);
    if(!value.managed()||!value.valid()){
     set(Status,L"Use 127.0.0.1, port 1024-65535, a simple model ID and a local GGUF.");return;
    }
    while(value.endpoint.back()=='/')value.endpoint.pop_back();
    set(Server,wide(value.endpoint));
   }
   if(!value.valid()){
    set(Status,L"Use a loopback HTTP address with a port and a model ID. Omit /v1.");return;
   }
   if(!ai::startup::save_profile(directory_,value)){
    set(Status,L"Could not save connection settings. Check the local AI folder.");return;
   }
   profile_=std::move(value);
   start_connect();
  }else if(id==Disconnect){
   disconnect();
  }else if(id==EnableProject&&connection_&&!local_project()){
   if(!engine_.project().configure_ai(sim_make::AiProvider::Local,true,false))
    status_=L"The project did not allow local AI.";
   schedule_study();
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
  control(L"BUTTON",L"Start llama.cpp",Managed,WS_TABSTOP|BS_AUTOCHECKBOX,18,80,172,30);
  CheckDlgButton(window_,Managed,profile_.managed()?BST_CHECKED:BST_UNCHECKED);
  auto file=control(L"EDIT",wide(profile_.gguf).c_str(),ModelFile,edit,192,80,336,30);
  SendMessageW(file,EM_SETLIMITTEXT,3072,0);
  control(L"BUTTON",L"Browse GGUF...",Browse,button,538,80,144,30);
  control(L"BUTTON",L"Connect on startup",Remember,WS_TABSTOP|BS_AUTOCHECKBOX,18,120,204,32);
  CheckDlgButton(window_,Remember,profile_.connect_on_start?BST_CHECKED:BST_UNCHECKED);
  control(L"BUTTON",L"Connect",Connect,button,230,120,122,32);
  control(L"BUTTON",L"Disconnect",Disconnect,button,362,120,132,32);
  control(L"BUTTON",L"Open AI folder",Folder,button,504,120,178,32);
  control(L"STATIC",L"",Status,SS_NOPREFIX|SS_ENDELLIPSIS,18,164,664,25);
  control(L"STATIC",L"",Stores,SS_NOPREFIX|SS_ENDELLIPSIS,18,190,414,26);
  control(L"BUTTON",L"Import data...",ImportData,button,438,188,118,29);
  control(L"BUTTON",L"Export data...",ExportData,button,564,188,118,29);
  control(L"BUTTON",L"Auto-learn",Learn,WS_TABSTOP|BS_AUTOCHECKBOX,18,220,114,30);
  control(L"BUTTON",L"Web sources",Online,WS_TABSTOP|BS_AUTOCHECKBOX,134,220,132,30);
  control(L"BUTTON",L"GPU tests",GpuTests,WS_TABSTOP|BS_AUTOCHECKBOX,266,220,112,30);
  control(L"STATIC",L"",GpuStatus,SS_NOPREFIX|SS_ENDELLIPSIS,18,306,664,24);
  control(L"BUTTON",L"Apply verified",Apply,WS_TABSTOP|BS_AUTOCHECKBOX,380,220,135,30);
  control(L"STATIC",L"",RenderStatus,SS_NOPREFIX|SS_ENDELLIPSIS,18,281,664,24);
  control(L"BUTTON",L"Retest",Retest,button,518,220,76,30);
  control(L"BUTTON",L"Results",Findings,button,600,220,82,30);
  control(L"STATIC",L"",Learning,SS_NOPREFIX|SS_ENDELLIPSIS,18,255,664,24);
  control(L"STATIC",L"Question",QuestionLabel,0,18,335,150,24);
  control(L"BUTTON",L"Enable local AI for project",EnableProject,button,416,330,266,32);
  const auto prompt=control(L"EDIT",L"",Prompt,multi|ES_WANTRETURN,18,364,664,46);
  SendMessageW(prompt,EM_SETLIMITTEXT,16384,0);
  control(L"BUTTON",L"Ask",Ask,button,544,418,138,34);
  control(L"STATIC",L"Answer",AnswerLabel,0,18,429,150,24);
  control(L"EDIT",L"",Answer,multi|ES_READONLY,18,460,664,115);
  control(L"STATIC",L"Sources",SourcesLabel,0,18,580,150,24);
  control(L"EDIT",L"",Sources,multi|ES_READONLY,18,607,664,60);
  control(L"STATIC",L"Local experiments   /   Generated images   /   learning.mtblearn",
          ReportLabel,SS_NOPREFIX|SS_ENDELLIPSIS,18,335,664,24);
  control(L"EDIT",L"",Report,multi|ES_READONLY,18,364,664,303);
  control(L"STATIC",L"",DataLabel,0,18,336,122,25);
  control(L"COMBOBOX",L"",DataChoice,WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,142,332,540,220);
  control(L"EDIT",L"",DataPreview,multi|ES_READONLY,18,367,664,259);
  const auto query=control(L"EDIT",L"",DataQuery,edit,18,635,212,32);
  SendMessageW(query,EM_SETLIMITTEXT,256,0);
  control(L"BUTTON",L"Find",DataFind,button,236,635,78,32);
  control(L"BUTTON",L"Previous",DataPrev,button,18,635,120,32);
  control(L"BUTTON",L"Next",DataNext,button,320,635,80,32);
  control(L"BUTTON",L"Cancel",DataCancel,button,408,635,124,32);
  control(L"BUTTON",L"",DataSave,button,542,635,140,32);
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
   if(msg==WM_TIMER&&a==DataTimer){self->finish_data();return 0;}
   if(msg==WM_COMMAND&&(((LOWORD(a)==Server||LOWORD(a)==ModelFile)&&HIWORD(a)==EN_CHANGE)||
      (LOWORD(a)==Model&&(HIWORD(a)==CBN_EDITCHANGE||HIWORD(a)==CBN_SELCHANGE)))){
    // The combo edit text is updated after CBN_SELCHANGE returns.
    PostMessageW(w,WM_APP+1,0,0);return 0;
   }
   if(msg==WM_APP+1){self->fields_changed();return 0;}
   if(msg==WM_COMMAND&&LOWORD(a)==DataChoice&&HIWORD(a)==CBN_SELCHANGE&&self->native_data_){
    self->select_reference();return 0;
   }
   if(msg==WM_COMMAND&&HIWORD(a)==BN_CLICKED){self->command(LOWORD(a));return 0;}
   if(msg==WM_CLOSE){if(self->reviewing_)self->cancel_data();ShowWindow(w,SW_HIDE);return 0;}
   if(msg==WM_NCDESTROY){
    self->window_=nullptr;
    if(self->font_)DeleteObject(self->font_);
    self->font_=nullptr;
   }
  }catch(...){
   if(msg==WM_CREATE)return -1;
   if(self->reviewing_){self->end_review(L"Local file operation failed. Check permissions.");return 0;}
   SetDlgItemTextW(w,Status,L"Local AI operation failed. Please reconnect.");
   return 0;
  }
  return DefWindowProcW(w,msg,a,b);
 }
public:
 static constexpr UINT Menu=250,Timer=51;
 bool data_pending()const{return staging_.valid()||saving_.valid();}
 explicit LocalAiPanel(hybrid::HybridEngine& engine,ai::LocalHttpExchangeFn exchange={},DataPicker picker={})
  :engine_(engine),exchange_(std::move(exchange)),pick_data_(std::move(picker)){}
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
  automatic_enabled_=automatic::enabled(directory_);
  options_=ai::v2::render_research::options(directory_);
  gpu_enabled_=ai::v2::render_research::gpu_enabled(directory_);
  if(ai::startup::read_profile(directory_,profile_)==ai::startup::ProfileStatus::Invalid){
   status_=L"Invalid or unavailable local settings. Automatic connection is off.";
  }else if(profile_.connect_on_start)start_connect();
  else if(profile_.managed())status_=L"Press Start to load the selected GGUF. Automatic startup is off.";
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
   RECT r{0,0,700,681};
   AdjustWindowRect(&r,style,FALSE);
   if(!CreateWindowW(wc.lpszClassName,L"MTBStudioX Pro - Local AI",style,
     CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,owner_,nullptr,wc.hInstance,this))return;
  }
  ShowWindow(window_,SW_RESTORE);
  SetForegroundWindow(window_);
  SetFocus(GetDlgItem(window_,show_results_?Report:connection_?Prompt:Model));
 }
 bool translate(MSG& message)const {
  return window_&&IsWindowVisible(window_)&&(window_==message.hwnd||IsChild(window_,message.hwnd))&&
         IsDialogMessageW(window_,&message);
 }
 bool study_in_flight()const{return studying_.valid();}
 // Chain flags are fixed before asynchronous local model startup completes.
 // Reserve the option only for an opted-in profile. The trial itself needs
 // a current, verified GPU plan and a healthy memory reading.
 bool allow_clock_probe(bool diagnostic=false)const noexcept{
  try{
   const bool opted=gpu_enabled_&&automatic_enabled_&&options_.apply&&
    (studying_allowed()||(initial_project_&&profile_.connect_on_start));
   return (diagnostic||opted)&&!health_unsaved_&&!gpu_device_.empty()&&
    !ai::v2::gpu::Health::load(directory_,gpu_device_).paused()&&
    !ai::v2::gpu::clock_blocked(directory_,gpu_device_);
  }catch(...){return false;}
 }
 bool remember_clock_failure(bool timer)const noexcept{
  try{
   if(!gpu_enabled_||!automatic_enabled_||!options_.apply||gpu_device_.empty()||
      (!studying_allowed()&&!(initial_project_&&profile_.connect_on_start)))return false;
   automatic::Writer lock(directory_/"preview-clock.lock");
   return lock.acquired()&&ai::v2::gpu::record_clock_failure(directory_,gpu_device_,timer);
  }catch(...){return false;}
 }
 void detach_gpu(bool removed){
  // The user can request recovery before the next preview timer observes
  // device removal. Persist the pause before losing the adapter identity.
  if(removed&&gpu_enabled_&&connection_&&studying_allowed()&&!gpu_device_.empty()){
   health_unsaved_=true;
   try{
    const auto state=ai::v2::gpu::Health::load(directory_,gpu_device_);
    if(state.paused()||automatic::protect(directory_,
       {ai::v2::gpu::Fault::DeviceLost,ai::v2::gpu::Method::Original,0,gpu_device_}))
     health_unsaved_=false;
   }catch(...){ /* Keep the explicit Retest requirement. */ }
  }
  bind_gpu({});
 }
 void bind_gpu(ai::v2::gpu::Evaluate evaluate,std::string device={}){
  if(!device.empty()&&!gpu_device_.empty()&&device!=gpu_device_)health_unsaved_=false;
  live_observed_=false;
  gpu_device_=std::move(device);
  const bool replace=bool(evaluator_);
  evaluator_=std::move(evaluate);
  if(gpu_enabled_&&(replace||connection_)){
   stop_study();
   if(evaluator_)schedule_study();
  }
 }
 template<class Read>
 void resume_gpu_study(std::chrono::steady_clock::time_point now,Read read)noexcept{
  if(!recovery_.waiting()||busy()||!pending_.empty())return;
  try{
   if(!connection_||!connection_->provider.ready()||!gpu_enabled_||!studying_allowed()||
      !evaluator_||health_unsaved_){recovery_.cancel();return;}
   if(!recovery_.ready(now,read))return;
   pending_.benchmark=pending_.memory_retry=true;
   launch_study();
  }catch(...){recovery_.cancel();}
 }
 std::shared_ptr<const GpuFilters> gpu_filters()const{
  return gpu_enabled_&&connection_&&studying_allowed()&&options_.apply?gpu_filters_:nullptr;
 }
 upscale::RenderPlan render_plan()const {
  return connection_&&studying_allowed()&&options_.apply ? plan_ : upscale::RenderPlan{};
 }
 // Only the compact metrics label changes during playback. Replacing the
 // report itself would move the user's selection or scroll position.
 void preview_metrics(std::wstring text){
  if(!gpu_filters())text.clear();
  if(text==preview_metrics_)return;
  preview_metrics_=std::move(text);
  if(show_results_)set(ReportLabel,preview_metrics_.empty()?L"Local experiments   /   learning.mtblearn":preview_metrics_);
 }
 void observe_live_window(const std::shared_ptr<const GpuFilters>& plan,const ai::v2::gpu::LiveWindow& window)noexcept{
  try{
   if(live_observed_||!plan||!window.valid()||busy()||!pending_.empty()||plan!=gpu_filters()||gpu_device_.empty())return;
   pending_.device=gpu_device_;
   pending_.live=window;
   launch_study();
   live_observed_=true;
  }catch(...){ /* A preview never depends on optional learning. */ }
 }
 void observe_gpu_job(const std::shared_ptr<const GpuFilters>& plan,ai::v2::gpu::Method shader,
                      ai::v2::gpu::Shape shape,double ms)noexcept{
  try{
   if(!plan||plan!=gpu_filters()||!connection_||!connection_->provider.ready()||studying_.valid())return;
   if(!latency_.observe(shader,shape,ms))return;
   pending_.benchmark=true;
   pending_.slowdown=shader;
   launch_study();
  }catch(...){ /* A completed job never depends on optional retuning. */ }
 }
 void observe_gpu_fault(ai::v2::gpu::Incident event) noexcept {
  if(!connection_||!gpu_enabled_||!studying_allowed())return;
  try{
   if(event.device.empty())event.device=gpu_device_;
   if(!event||event.device!=gpu_device_)return;
   latency_.reset_series();
   pending_.slowdown=ai::v2::gpu::Method::Original;
   if(!event.transient()){
    recovery_.cancel();
    // Drop the capability even if the model is busy or persistence fails.
    gpu_filters_.reset();
    health_unsaved_=true;
    if(cancel_study_)cancel_study_->store(true);
    if(!automatic::protect(directory_,event)){
     gpu_status_=L"GPU paused. Could not save the failure. Retest required.";
     refresh();
     return;
    }
    health_unsaved_=false;
    gpu_status_=wide(event.summary());
    pending_.benchmark=true;
    pending_.explicit_retest=false;
   }else{
    // The live guard already backs off. A busy store only prevents carryover
    // to a new plan. Never replace a pending hard fault with a shortage.
    automatic::protect(directory_,event);
    if(pending_.gpu_event&&!pending_.gpu_event.transient())return;
   }
   pending_.gpu_event=std::move(event);
   launch_study();
  }catch(...){ /* Leave affected pipelines disabled. */ }
 }
 void observe_failure(automatic::Failure failure) noexcept {
  try{
   if(!connection_||!studying_allowed())return;
   if(failure==automatic::Failure::Resize){
    gpu_filters_.reset();gpu_status_.clear();
   }
   pending_.observe(failure);
   launch_study();
  }catch(...){ /* Optional learning must not interrupt an editor job. */ }
 }
 void poll() {
  using namespace std::chrono_literals;
  try{
   if(!busy()&&server_&&connection_&&connection_->provider.ready()){
    if(server_->alive())return;
    // Clear discovery before showing offline guidance. Never adopt another
    // process that subsequently binds the same address.
    connection_->provider.configure(connection_->preferences.config());
    stop_server();
    plan_={};gpu_filters_.reset();gpu_status_.clear();
    status_=L"llama.cpp stopped. Press Reconnect to start it again.";
    stores_+=L"     Offline guidance only";
    if(studying_allowed())pending_.observe(automatic::Failure::ModelExit);
   }
   if(listing_.valid()&&listing_.wait_for(0ms)==std::future_status::ready){
    KillTimer(owner_,Timer);
    finish_discovery();
    launch_study();
    return;
   }
   if(opening_.valid()&&opening_.wait_for(0ms)==std::future_status::ready)finish_connect();
   else if(answering_.valid()&&answering_.wait_for(0ms)==std::future_status::ready)finish_answer();
   else if(studying_.valid()&&studying_.wait_for(0ms)==std::future_status::ready)finish_study();
   else if(busy())return;
   launch_study();
  }catch(...){
   stop_server();
   release_connection();
   status_=L"Local AI operation failed. Please reconnect.";
   set(Sources,L"");
  }
  if(!busy()){
   if(server_&&connection_&&connection_->provider.ready())SetTimer(owner_,Timer,1000,nullptr);
   else KillTimer(owner_,Timer);
  }
  refresh();
 }
 void clear_conversation() {
  discard_reply_=true;
  set(Prompt,L"");set(Answer,L"");set(Sources,L"");
 }
 // The initial untitled session follows the Connectivity control. Never
 // change a loaded project's network policy with an account preference.
 bool change_connectivity(bool online) {
  auto prefs=engine_.preferences();
  const bool previous=engine_.project().setup().online_enabled;
  prefs.online=online;
  if(initial_project_&&!engine_.project().set_connectivity(online))return false;
  if(!engine_.update_preferences(prefs)){
   if(initial_project_)engine_.project().set_connectivity(previous);
   return false;
  }
  if(options_.online){
   stop_study();
   schedule_study();
  }
  refresh();
  return true;
 }
 void project_changed() {
  initial_project_=false;
  stop_study();
  clear_conversation();
  schedule_study();
  refresh();
 }
 void shutdown() {
  if(cancel_data_)cancel_data_->store(true);
  if(staging_.valid())staging_.wait();
  if(saving_.valid())saving_.wait();
  if(window_)KillTimer(window_,DataTimer);
  stop_study();
  KillTimer(owner_,Timer);
  stop_server();
  release_connection();
 }
};

} // namespace mtb::shell
