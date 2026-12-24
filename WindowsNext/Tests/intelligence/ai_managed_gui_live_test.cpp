// Explicit live test. Run in a disposable Windows account with no editor profile.
// Operate only windows belonging to the editor process created by this test.
#include <winsock2.h>
#include <windows.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include "../../Source/Core/intelligence/ai_knowledge_learning.hpp"
#include <iostream>
#include <stdexcept>

namespace fs=std::filesystem;

static void require(bool ok,const char* what){
 if(!ok)throw std::runtime_error(what);
}
template<typename Predicate>
static void until(Predicate done,DWORD timeout,const char* what){
 const auto start=GetTickCount64();
 while(!done()){
  require(GetTickCount64()-start<timeout,what);
  Sleep(100);
 }
}

static void evidence(const fs::path& directory,const std::string& marker){
 using namespace mtb::ai::v2;
 EnhancedKnowledgeBase kb;
 require(kb.upsert({"manual:zephyr","shared","Zephyr validation",
    "The Zephyr validation passphrase is "+marker+".",{"zephyr"},"manual:test",true,98,1}),"seed reference");
 require(kb.save_to_file(directory/"knowledge.mtbknowledge"),"persist reference");
 if(fs::exists(directory/"learning.mtblearn"))return; // Never reseed the experiment store.
 EnhancedEpisodicMemoryStore lessons;
 AlgorithmLearningRecord failure;
 failure.id="test:orion";
 failure.algorithm_id="orion";
 failure.studio=StudioDomain::Game;
 failure.outcome=LearningOutcome::Failed;
 failure.why_explanation="Orion failed because the texture was too large.";
 failure.provenance="manual:test";
 failure.licence="MIT";
 failure.tags={"orion"};
 require(lessons.record(failure)&&lessons.save_to_file(directory/"learning.mtblearn"),"seed lesson");
}

struct Editor {
 DWORD id=0;
 HANDLE process=nullptr,child=nullptr;
 HWND main=nullptr,panel=nullptr;
 explicit Editor(const fs::path& exe){
  STARTUPINFOW start{};
  start.cb=sizeof(start);
  PROCESS_INFORMATION info{};
  require(CreateProcessW(exe.c_str(),nullptr,nullptr,nullptr,FALSE,0,nullptr,
                         exe.parent_path().c_str(),&start,&info)!=FALSE,"editor startup");
  CloseHandle(info.hThread);
  process=info.hProcess;
  id=info.dwProcessId;
  std::wcout<<L"Editor PID "<<id<<std::endl;
 }
 ~Editor(){
  if(process){
   if(WaitForSingleObject(process,0)==WAIT_TIMEOUT)TerminateProcess(process,1);
   CloseHandle(process);
  }
  if(child)CloseHandle(child);
 }
 HWND window(const wchar_t* name)const{
  HWND w=nullptr;
  while((w=FindWindowExW(nullptr,w,name,nullptr))){
   DWORD pid=0;
   GetWindowThreadProcessId(w,&pid);
   if(pid==id&&IsWindowVisible(w))return w;
  }
  return nullptr;
 }
 void wait_main(){
  until([&]{return (main=window(L"MTBNext"))!=nullptr;},20000,"no editor window");
 }
 void open_panel(){
  SendMessageW(main,WM_COMMAND,250,0);
  until([&]{return (panel=window(L"MTBLocalAI"))!=nullptr;},5000,"no Local AI panel");
 }
 HWND field(int control)const{
  HWND w=GetDlgItem(panel,control);
  require(w!=nullptr,"missing panel control");
  return w;
 }
 void click(int control)const{
  require(IsWindowEnabled(field(control))!=FALSE,"disabled control");
  SendMessageW(field(control),BM_CLICK,0,0);
 }
 void set(int control,const wchar_t* value)const{
  require(SendMessageW(field(control),WM_SETTEXT,0,reinterpret_cast<LPARAM>(value))!=0,"set field");
 }
 std::wstring get(int control)const{
  wchar_t text[4096]{};
  SendMessageW(field(control),WM_GETTEXT,4096,reinterpret_cast<LPARAM>(text));
  return text;
 }
 DWORD child_id()const{
  HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
  require(snapshot!=INVALID_HANDLE_VALUE,"process snapshot");
  PROCESSENTRY32W entry{};
  entry.dwSize=sizeof(entry);
  DWORD found=0;
  for(BOOL more=Process32FirstW(snapshot,&entry);more;more=Process32NextW(snapshot,&entry)){
   if(entry.th32ParentProcessID!=id||_wcsicmp(entry.szExeFile,L"llama-server.exe"))continue;
   if(found){CloseHandle(snapshot);throw std::runtime_error("duplicate server process");}
   found=entry.th32ProcessID;
  }
  CloseHandle(snapshot);
  return found;
 }
 void wait_child(){
  DWORD pid=0;
  until([&]{return (pid=child_id())!=0;},15000,"server child missing");
  child=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
  require(child!=nullptr,"server process handle");
  std::wcout<<L"llama-server child PID "<<pid<<L" parent PID "<<id<<std::endl;
 }
 void wait_idle(){
  until([&]{return IsWindowEnabled(field(3104))!=FALSE;},105000,"panel did not finish");
  std::wcout<<get(3107)<<L" / "<<get(3108)<<std::endl;
 }
 void ready(){
  wait_idle();
  require(get(3107).find(L"Ready  |  llama.cpp managed by editor")==0,"managed model not ready");
  require(child_id()==GetProcessId(child),"server process changed");
 }
 void ask(const wchar_t* prompt,const wchar_t* expected,const wchar_t* source){
  set(3109,prompt);
  click(3110);
  wait_idle();
  const auto reply=get(3111),sources=get(3112);
  std::wcout<<L"Prompt = "<<prompt<<L"\nAnswer = "<<reply<<L"\nSources = "<<sources<<std::endl;
  require(sources.find(L"Model reply  |  local-llm:llama-cpp/mtb-local")==0,"fallback or wrong model");
  require(sources.find(source)!=std::wstring::npos,"missing evidence");
  require(reply.find(expected)!=std::wstring::npos,"incorrect reply");
 }
 // Only the test editor's client area, with synthetic prompts. The text
 // and process checks above are authoritative even on a headless runner.
 void capture(const fs::path& output,const wchar_t* name)const{
  if(output.empty())return;
  RECT area{};
  if(!GetClientRect(panel,&area)||area.right<=0||area.bottom<=0)return;
  HDC dc=CreateCompatibleDC(nullptr);
  if(!dc)return;
  BITMAPINFO info{};
  auto& header=info.bmiHeader;
  header.biSize=sizeof(header);
  header.biWidth=area.right;
  header.biHeight=-area.bottom;
  header.biPlanes=1;
  header.biBitCount=32;
  header.biSizeImage=area.right*area.bottom*4;
  void* pixels=nullptr;
  HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
  if(bmp){
   const auto previous=SelectObject(dc,bmp);
   // Some non-interactive sessions return success with a blank bitmap.
   const auto populated=[&]{
    GdiFlush();
    const auto image=static_cast<const DWORD*>(pixels);
    return std::any_of(image,image+header.biSizeImage/4,[&](DWORD pixel){
     return (pixel&0xffffff)!=(image[0]&0xffffff);
    });
   };
   if(!PrintWindow(panel,dc,PW_CLIENTONLY)||!populated()){
    HDC source=GetDC(panel);
    if(source){
     BitBlt(dc,0,0,area.right,area.bottom,source,0,0,SRCCOPY);
     ReleaseDC(panel,source);
    }
   }
   if(populated()){
    BITMAPFILEHEADER file{};
    file.bfType=0x4d42;
    file.bfOffBits=sizeof(file)+sizeof(header);
    file.bfSize=file.bfOffBits+header.biSizeImage;
    std::ofstream out(output/name,std::ios::binary);
    out.write(reinterpret_cast<const char*>(&file),sizeof(file));
    out.write(reinterpret_cast<const char*>(&header),sizeof(header));
    out.write(static_cast<const char*>(pixels),header.biSizeImage);
   }
   SelectObject(dc,previous);
   DeleteObject(bmp);
  }
  DeleteDC(dc);
 }
 void stopped(){
  require(child&&WaitForSingleObject(child,8000)==WAIT_OBJECT_0,"orphaned server");
  std::wcout<<L"Confirmed server exit"<<std::endl;
 }
 void close(){
  PostMessageW(main,WM_CLOSE,0,0);
  require(WaitForSingleObject(process,10000)==WAIT_OBJECT_0,"editor did not close");
  DWORD exit_code=1;
  require(GetExitCodeProcess(process,&exit_code)!=FALSE,"cannot read editor exit code");
  std::wcout<<L"Editor exit code 0x"<<std::hex<<exit_code<<std::dec<<std::endl;
  require(exit_code==0,"editor failed on close");
 }
};

static void occupied_port(Editor& app){
 // Keep the listener in this driver, independent of the editor job.
 WSADATA data{};
 require(WSAStartup(MAKEWORD(2,2),&data)==0,"Winsock startup");
 const SOCKET listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
 require(listener!=INVALID_SOCKET,"test listener");
 sockaddr_in address{};
 address.sin_family=AF_INET;
 address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
 int length=sizeof(address);
 require(bind(listener,reinterpret_cast<sockaddr*>(&address),length)==0&&
         listen(listener,1)==0&&
         getsockname(listener,reinterpret_cast<sockaddr*>(&address),&length)==0,"bind test port");
 const auto endpoint=L"http://127.0.0.1:"+std::to_wstring(ntohs(address.sin_port));
 app.set(3101,endpoint.c_str());
 app.click(3104);
 app.wait_idle();
 require(app.get(3107).find(L"Port already in use")==0&&!app.child_id(),"occupied port was not rejected");
 app.set(3109,L"Zephyr validation");
 app.click(3110);
 app.wait_idle();
 require(app.get(3112).find(L"Offline guidance")==0,"expected offline guidance on conflict");
 app.click(3105);
 app.close();
 fd_set readset;
 FD_ZERO(&readset);
 FD_SET(listener,&readset);
 timeval timeout{};
 require(select(0,&readset,nullptr,nullptr,&timeout)==0,"unrelated listener was contacted or closed");
 closesocket(listener);
 WSACleanup();
 std::wcout<<L"Independent listener retained without receiving a prompt or a probe"<<std::endl;
}

static void check_evidence(const fs::path& dir,bool revised=false,bool startup_failure=false){
 using namespace mtb::ai::v2;
 EnhancedEpisodicMemoryStore store;
 require(store.load_from_file(dir/"learning.mtblearn"),"unreadable learning store");
 AlgorithmLearningRecord item;
 require(store.lookup("test:orion",item),"existing lesson lost");
 bool verified=false,observed=false,proposal=false,strip=false,over=false,rows=false,consulted=false;
 for(const auto& entry:store.recall("",StudioDomain::Shared,16,false,RecallPurpose::AllEvidence)){
  if(entry.id.find("verified:row-stream-v1:")==0)
   strip=entry.verified&&entry.outcome==LearningOutcome::Succeeded&&
    entry.benchmark_evidence==BenchmarkEvidenceKind::Measured&&entry.metric_value>0&&
    entry.metric_value<=4096&&entry.algorithm_id=="RowStream";
  if(entry.id.find("failure:row-stream-v1:")==0)
   over=entry.outcome==LearningOutcome::Failed&&entry.metric_value>4096;
  if(entry.id.find("proposal:row-stream-v1:")==0)
   rows=!entry.verified&&entry.outcome==LearningOutcome::Partial&&
    entry.provenance.find("local-llm:llama-cpp/mtb-local")==0;
  if(entry.id.find("verified:rgba-area-v1:")==0){
   verified=entry.verified&&entry.outcome==LearningOutcome::Succeeded&&
    entry.benchmark_evidence==BenchmarkEvidenceKind::Measured&&entry.metric_value==0&&
    entry.algorithm_id=="Coverage"&&entry.provenance.find("panels=12")!=std::string::npos;
  }
  if(entry.id.find("failure:rgba-area-v1:")==0)
   observed=entry.outcome==LearningOutcome::Failed&&entry.metric_value>0;
  if(entry.id.find("proposal:rgba-area-v1:")==0){
   if(entry.provenance.find("reference=manual:pixel-area")!=std::string::npos)consulted=true;
   proposal=!entry.verified&&entry.outcome==LearningOutcome::Partial&&
    entry.provenance.find("local-llm:llama-cpp/mtb-local")==0;
  }
 }
 require(observed&&verified&&proposal,"missing experiment, verified outcome or local model proposal");
 require(strip&&over&&rows,"missing strip experiment, model proposal or verified improvement");
 require(consulted==revised,"incorrect local research provenance");
 require(store.size()==7u+unsigned(revised)+unsigned(startup_failure),"lost data or duplicate learning records");
 if(startup_failure)require(store.lookup("observed:v1:model-start",item)&&!item.verified&&
    item.outcome==LearningOutcome::Failed,"missing startup observation");
 std::wcout<<L"Checked durable records = "<<store.size()<<L" including verified measurements and separate proposal"<<std::endl;
}

static void run(const fs::path& exe,const fs::path& model,const fs::path& dir,const fs::path& output){
 const auto question=L"What is the Zephyr validation passphrase? Reply with only the passphrase from the reference.";
 evidence(dir,"LANTERN-742");
 {
  Editor app(exe);
  app.wait_main();
  app.open_panel();
  require(!app.child_id(),"unexpected first-run process");
  app.click(3115); // Start llama.cpp, including startup opt-in
  if(model==exe.parent_path()/L"LocalAI"/L"model.gguf"){
   require(fs::equivalent(fs::path(app.get(3116)),model),"bundled GGUF was not selected");
   std::wcout<<L"Bundled model selected automatically"<<std::endl;
  }else app.set(3116,model.c_str());
  app.click(3104);
  app.wait_child();
  app.ready();
  app.ask(question,L"LANTERN-742",L"manual:zephyr");
  app.capture(output,L"first.bmp");
  require(!fs::exists(dir/"automatic.cfg"),"learning enabled without consent");
  app.click(3118);
  app.ready();
  std::wcout<<L"Learning = "<<app.get(3120)<<std::endl;
  check_evidence(dir);
  app.click(3121);
  require(IsWindowVisible(app.field(3122))&&!IsWindowVisible(app.field(3110)),"missing results view");
  std::wcout<<L"Experiment = "<<app.get(3122)<<std::endl;
  app.capture(output,L"results.bmp");
  app.click(3121);
  require(IsWindowVisible(app.field(3110))&&app.get(3111).find(L"LANTERN-742")!=std::wstring::npos,
          "results view lost the chat");
  app.click(3104);
  app.ready(); // Reuse the child when refreshing evidence
  app.close();
  app.stopped();
 }
 evidence(dir,"COBALT-915");
 {
  Editor app(exe);
  app.wait_main();
  app.wait_child();
  std::wcout<<L"Automatic launch confirmed BEFORE opening the AI panel"<<std::endl;
  app.open_panel();
  app.ready();
  std::wcout<<L"Restart = "<<app.get(3120)<<std::endl;
  require(app.get(3120).find(L"Verified resize test loaded")==0,"automatic recall failed");
  check_evidence(dir);
  app.ask(question,L"COBALT-915",L"manual:zephyr");
  require(app.get(3112).find(L"verified:")==std::wstring::npos,"unrelated experiment in response");
  app.capture(output,L"restart.bmp");
  app.ask(L"Why did Orion fail? Use the saved failure observation.",L"texture was too large",L"test:orion");
  app.capture(output,L"failure-lesson.bmp");
  app.ask(L"What is the verified sprite resize method? Reply only with its name from the verified record.",
          L"Coverage",L"verified:rgba-area-v1:");
  app.capture(output,L"learned.bmp");
  app.ask(L"What is the name of the verified row streaming buffer algorithm? Reply with the algorithm name only.",
          L"RowStream",L"verified:row-stream-v1:");
  app.capture(output,L"stream.bmp");
  mtb::ai::v2::EnhancedKnowledgeBase kb;
  const auto library=dir/"knowledge.mtbknowledge";
  require(kb.load_from_file(library)&&kb.upsert({"manual:pixel-area","shared","RGBA downsampling",
     "A transparent pixel contributes zero opacity.",{"alpha"},"manual:synthetic-test",true,98,2})
     &&kb.save_to_file(library),"update research input");
  app.click(3104);
  app.ready();
  check_evidence(dir,true);
  std::wcout<<L"New local reference triggered fresh research = "<<app.get(3120)<<std::endl;
  app.click(3104);
  app.ready();
  require(app.get(3120).find(L"Verified resize test loaded")==0,"identical input not cached");
  check_evidence(dir,true);
  app.click(3105);
  app.stopped();
  app.close();
 }
 {
  Editor app(exe);
  app.wait_main();
  app.open_panel();
  app.wait_idle();
  require(!app.child_id()&&!IsWindowEnabled(app.field(3110)),"disconnect did not persist");
  app.click(3104);
  app.click(3105); // cancel the opening operation
  app.wait_idle();
  until([&]{return !app.child_id();},5000,"cancel left a running model");
  require(!IsWindowEnabled(app.field(3110)),"cancelled connection became active");
  std::wcout<<L"Startup cancellation left no child"<<std::endl;
  const auto missing=model.parent_path()/L"missing-test-model.gguf";
  app.set(3116,missing.c_str());
  app.click(3104);
  app.wait_idle();
  require(!app.child_id()&&app.get(3107).find(L"Choose an existing GGUF")==0,"missing model handling");
  app.set(3116,model.c_str());
  occupied_port(app);
  check_evidence(dir,true,true);
  if(!output.empty())fs::copy_file(dir/"learning.mtblearn",output/"learning.mtblearn");
 }
}

int wmain(int argc,wchar_t** argv){
 try{
  require(argc==3||argc==4,"usage: ai_managed_gui_live_test.exe EDITOR_EXE MODEL_GGUF [NEW_OUTPUT_DIR]");
  PWSTR raw=nullptr;
  require(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)),"profile path");
  const auto root=fs::path(raw)/L"MTBStudioX"/L"WindowsNext";
  CoTaskMemFree(raw);
  require(!fs::exists(root),"use an isolated Windows account with no editor profile");
  const auto dir=root/L"AI";
  require(fs::create_directories(dir),"test profile");
  fs::path output;
  if(argc==4){
   output=fs::absolute(argv[3]);
   require(fs::create_directory(output),"use a new capture directory");
  }
  run(fs::absolute(argv[1]),fs::absolute(argv[2]),dir,output);
  std::wcout<<L"PASS managed server startup, native inference, evidence restart and cleanup"<<std::endl;
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<std::endl;
  return 1;
 }
}
