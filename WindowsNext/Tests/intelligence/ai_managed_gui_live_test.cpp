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

static void run(const fs::path& exe,const fs::path& model,const fs::path& dir){
 const auto question=L"What is the Zephyr validation passphrase? Reply with only the passphrase from the reference.";
 evidence(dir,"LANTERN-742");
 {
  Editor app(exe);
  app.wait_main();
  app.open_panel();
  require(!app.child_id(),"unexpected first-run process");
  app.click(3115); // Start llama.cpp, including startup opt-in
  app.set(3116,model.c_str());
  app.click(3104);
  app.wait_child();
  app.ready();
  app.ask(question,L"LANTERN-742",L"manual:zephyr");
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
  app.ask(question,L"COBALT-915",L"manual:zephyr");
  app.ask(L"Why did Orion fail? Use the saved failure observation.",L"texture was too large",L"test:orion");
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
  app.close();
 }
}

int wmain(int argc,wchar_t** argv){
 try{
  require(argc==3,"usage: ai_managed_gui_live_test.exe EDITOR_EXE MODEL_GGUF");
  PWSTR raw=nullptr;
  require(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)),"profile path");
  const auto root=fs::path(raw)/L"MTBStudioX"/L"WindowsNext";
  CoTaskMemFree(raw);
  require(!fs::exists(root),"use an isolated Windows account with no editor profile");
  const auto dir=root/L"AI";
  require(fs::create_directories(dir),"test profile");
  run(fs::absolute(argv[1]),fs::absolute(argv[2]),dir);
  std::wcout<<L"PASS managed server startup, native inference, evidence restart and cleanup"<<std::endl;
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<std::endl;
  return 1;
 }
}
