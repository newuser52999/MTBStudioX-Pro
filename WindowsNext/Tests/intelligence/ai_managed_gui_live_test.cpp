// Explicit live test. Run in a disposable Windows account with no editor profile.
// Operate only windows belonging to the editor process created by this test.
#include <winsock2.h>
#include <windows.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include "../../Source/Core/local_ai_startup.hpp"
#include "measurement_questions.hpp"
#include "../../Source/Core/intelligence/automatic_learning.hpp"
#include "../../Source/Core/image_wic.hpp"
#include "../../Source/Core/intelligence/render_validation.hpp"
#include "../../Source/Core/intelligence/enlargement_validation.hpp"
#include <iostream>
#include <fstream>
#include <cmath>
#include <chrono>
#include <iomanip>
#include <stdexcept>
#include <set>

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

static bool warp=false,hardware=false,interrupt_server=false;
struct Editor {
 DWORD id=0;
 HANDLE process=nullptr,child=nullptr;
 HWND main=nullptr,panel=nullptr;
 fs::path app_directory;
 explicit Editor(const fs::path& exe):app_directory(exe.parent_path()){
  STARTUPINFOW start{};
  start.cb=sizeof(start);
  PROCESS_INFORMATION info{};
  std::wstring command=L"\""+exe.wstring()+L"\" --verify-dx12-warp";
  require(CreateProcessW(exe.c_str(),warp?command.data():nullptr,nullptr,nullptr,FALSE,0,nullptr,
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
 void select(int control,int choice)const{
  const auto item=GetDlgItem(main,control);
  require(item&&SendMessageW(item,CB_SETCURSEL,choice,0)==choice,"select editor option");
  SendMessageW(main,WM_COMMAND,MAKEWPARAM(control,CBN_SELCHANGE),reinterpret_cast<LPARAM>(item));
 }
 // Sample the responsiveness of a real child control across processes.
 // This measures the time for a synchronous UI query, not display latency.
 void probe_playback(const fs::path& output,const fs::path& profile){
  using Clock=std::chrono::steady_clock;
  using Ms=std::chrono::duration<double,std::milli>;
  const auto label=GetDlgItem(main,123);
  require(label!=nullptr,"playback label");
  for(const auto* file:{L"performance.csv",L"performance-stages.csv",L"performance-cadence.csv"}){
   const auto path=profile/file;
   if(fs::exists(path)){
    const auto first=profile/(std::wstring(file)+L".first");
    require(!fs::exists(first),"prior test capture");
    fs::rename(path,first);
   }
  }
  select(119,4); // 4x on the standard 80 ms, two-column fixture.
  Sleep(500);
  for(unsigned i=0;i<2;++i)SendMessageW(GetDlgItem(main,101),BM_CLICK,0,0);
  require(IsDlgButtonChecked(main,101)==BST_CHECKED,"monitor reset");
  // Optional contention test. Use the same Ask button and managed model
  // as a user, without a second server or a separate HTTP client.
  wchar_t busy[2]{};
  const bool concurrent=GetEnvironmentVariableW(L"MTB_DX12_BUSY_QWEN",busy,2)==1&&busy[0]==L'1';
  const auto cpu=[&]{
   FILETIME created{},exited{},kernel{},user{};
   require(child&&GetProcessTimes(child,&created,&exited,&kernel,&user),"server CPU time unavailable");
   auto ticks=[](FILETIME t){return (std::uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
   return ticks(kernel)+ticks(user);
  };
  unsigned pending=0,pending_changes=0;
  std::uint64_t cpu_start=0;
  if(concurrent){
   ready();
   if(IsWindowVisible(field(3122)))click(3121);
   set(3109,L"Write a detailed explanation in 150 words of how to time a walk cycle in a sprite animation.");
   cpu_start=cpu();
   click(3110);
   require(!IsWindowEnabled(field(3110)),"missing concurrent inference");
  }
  std::ostringstream probes;
  probes.imbue(std::locale::classic());
  probes<<"sample,start_ms,response_ms,frame_label\n"<<std::setprecision(10);
  unsigned count=0,changes=0,previous=0;
  const auto start=Clock::now();
  while(Clock::now()-start<std::chrono::seconds(10)){
   wchar_t caption[64]{};
   DWORD_PTR copied=0;
   const auto before=Clock::now();
   const auto ok=SendMessageTimeoutW(label,WM_GETTEXT,std::size(caption),reinterpret_cast<LPARAM>(caption),
                                    SMTO_ABORTIFHUNG|SMTO_BLOCK,2000,&copied);
   const auto end=Clock::now();
   require(ok&&copied,"unresponsive playback label");
   const auto frame=std::wcscmp(caption,L"Frame: 1 / 2")==0?1u:
                    std::wcscmp(caption,L"Frame: 2 / 2")==0?2u:0u;
   require(frame!=0,"unexpected animation frame");
   if(concurrent&&!IsWindowEnabled(field(3110))){
    ++pending;
    if(previous&&previous!=frame)++pending_changes;
   }
   if(previous&&previous!=frame)++changes;
   previous=frame;
   probes<<++count<<','<<Ms(before-start).count()<<','<<Ms(end-before).count()<<','<<frame<<'\n';
   Sleep(7);
  }
  const auto cpu_end=concurrent?cpu():0;
  require(count>100&&changes>20,"animation stopped during responsiveness test");
  wchar_t raw[4096]{};
  SendMessageW(GetDlgItem(main,3221),WM_GETTEXT,std::size(raw),reinterpret_cast<LPARAM>(raw));
  const std::wstring status(raw);
  const auto timing=status.find(L"DXGI pacing ");
  if(timing!=std::wstring::npos)
   std::wcout<<L"Playback timing = "<<status.substr(timing,status.find(L'\n',timing)-timing)<<std::endl;
  require(PostMessageW(main,WM_COMMAND,103,0)!=FALSE,"export stress command");
  dialog_result(L"performance.csv");
  for(const auto* file:{L"performance.csv",L"performance-stages.csv",L"performance-cadence.csv"}){
   const auto path=profile/file;
   if(!fs::exists(path)&&std::wstring(file)==L"performance-cadence.csv")continue; // older comparison editor
   fs::copy_file(path,output/(std::wstring(L"playback-")+file));
  }
  std::ofstream log(output/L"playback-ui.csv");
  log<<probes.str();
  log.close();
  require(bool(log),"playback probe export");
  if(concurrent){
   // The export is already complete. Waiting for a long reply here cannot
   // extend the measured ten seconds or add frames to the captured CSV.
   ready();
   const auto reply=get(3111);
   require(!reply.empty()&&get(3112).find(L"Model reply  |  local-llm:llama-cpp/mtb-local")==0,
           "no real model reply during playback");
   require(cpu_end>cpu_start&&pending_changes&&pending>1,"no inference and playback overlap");
   std::wcout<<L"PASS concurrent Qwen playback, server CPU ms "<<(cpu_end-cpu_start)/10000.0
             <<L", pending probes "<<pending<<L", pending label changes "<<pending_changes
             <<L", reply characters "<<reply.size()<<std::endl;
  }
  select(119,2);
  std::wcout<<L"PASS 10 second playback at 4x, UI queries "<<count<<L", observed label changes "<<changes<<std::endl;
 }
 void live_preview(const fs::path& output,const fs::path& profile){
  const auto read=[&]{
   wchar_t text[2048]{};
   SendMessageW(GetDlgItem(main,3221),WM_GETTEXT,std::size(text),reinterpret_cast<LPARAM>(text));
   return std::wstring(text);
  };
  const auto counter=[](const std::wstring& line,const std::wstring& label){
   auto pos=line.find(label);
   return pos==std::wstring::npos?0ul:std::wcstoul(line.c_str()+pos+label.size(),nullptr,10);
  };
  if(IsDlgButtonChecked(main,101)!=BST_CHECKED)SendMessageW(GetDlgItem(main,101),BM_CLICK,0,0);
  select(102,0);
  const auto wait=[&](const auto& predicate,const char* reason){
   try{until([&]{return predicate(read());},12000,reason);}
   catch(...){std::wcout<<L"Preview diagnostics = "<<read()<<std::endl;throw;}
   std::wcout<<L"Preview counters = "<<read().substr(0,230)<<std::endl;
  };
  wait([&](const auto& line){return counter(line,L"AI live image held ")>0;},"no retained still preview");
  const auto status=read();
  const auto uma=status.find(L"Radeon 890M UMA ");
  if(warp)require(uma==std::wstring::npos,"software adapter enabled Radeon tuning");
  if(uma!=std::wstring::npos){
   std::wcout<<L"Editor memory policy = "<<status.substr(uma, status.find(L'\n',uma)-uma)<<std::endl;
   require(counter(status,L"RAM available MiB ")>0&&counter(status,L"DXGI free MiB ")>0,
           "missing shared memory telemetry");
  }
  // The current source is the 28 x 22 export. Animate its two columns.
  for(auto [id,value]:{std::pair<int,unsigned>{113,2},{114,1},{115,80}}){
   const auto text=std::to_wstring(value);
   require(SendMessageW(GetDlgItem(main,id),WM_SETTEXT,0,reinterpret_cast<LPARAM>(text.c_str()))!=0,"atlas field");
  }
  SendMessageW(GetDlgItem(main,112),BM_CLICK,0,0);
  require(IsDlgButtonChecked(main,112)==BST_CHECKED,"character preview unavailable");
  wait([&](const auto& line){return counter(line,L" rounds ")>=1&&counter(line,L" reused ")>0&&
                                     counter(line,L" held ")>0;},"real-time upload and hold counters");
  wait_idle();
  require(get(3126).find(L"Live DX12")==0&&get(3126).find(L"uploads reused")!=std::wstring::npos,
          "live preview metrics hidden");
  capture(output,L"live-preview.bmp");
  // The driver already requires an empty WindowsNext profile. Refuse to
  // confirm any overwrite if a report has appeared since startup.
  const auto csv=profile/L"performance.csv";
  const auto stages=profile/L"performance-stages.csv";
  const auto cadence=profile/L"performance-cadence.csv";
  require(!fs::exists(csv)&&!fs::exists(stages)&&!fs::exists(cadence),"unexpected prior frame export");
  const auto line=read();
  const auto shown=counter(line,L"Frame samples ");
  const auto timed=counter(line,L"GPU samples ");
  require(shown>0&&shown<=240&&timed<=shown,"invalid live timing counters");
  require(PostMessageW(main,WM_COMMAND,103,0)!=FALSE,"export timing command");
  dialog_result(L"performance.csv");
  std::ifstream stream(csv),detail(stages);
  std::string split;
  require(std::getline(detail,split)&&split=="frame,frame_ms,gpu_ms,present_ms,fence_ms,other_ms",
          "frame stage header");
  std::string row;
  require(std::getline(stream,row)&&row=="frame,frame_ms,gpu_ms","timing header");
  unsigned rows=0,measurements=0;
  auto positive=[](const std::string& field){
   std::size_t end=0;
   const auto value=std::stod(field,&end);
   return end==field.size()&&std::isfinite(value)&&value>0;
  };
  double slow=0,slow_present=0,slow_fence=0,slow_other=0;
  while(std::getline(stream,row)){
   const auto first=row.find(','),second=row.find(',',first+1);
   require(first!=std::string::npos&&second!=std::string::npos&&
           row.substr(0,first)==std::to_string(++rows)&&
           positive(row.substr(first+1,second-first-1)),"invalid frame duration");
   require(std::getline(detail,split)&&split.find(row+",")==0,"mismatched frame exports");
   std::size_t start=row.size()+1;
   auto interval=[&](bool last){
    const auto end=split.find(',',start);
    require(last==(end==std::string::npos),"invalid stage column count");
    const auto field=split.substr(start,end-start);
    std::size_t used=0;
    const double ms=std::stod(field,&used);
    require(used==field.size()&&std::isfinite(ms)&&ms>=0,"invalid stage duration");
    if(!last)start=end+1;
    return ms;
   };
   const auto frame=std::stod(row.substr(first+1,second-first-1));
   const double present=interval(false),fence=interval(false),other=interval(true);
   require(std::abs(present+fence+other-frame)<=1e-7*(1+frame),"frame stages do not sum to elapsed time");
   if(frame>slow){slow=frame;slow_present=present;slow_fence=fence;slow_other=other;}
   if(second+1<row.size()){
    require(positive(row.substr(second+1)),"invalid GPU duration");
    ++measurements;
   }
  }
  require(stream.eof()&&rows>=shown&&rows<=240&&(!timed||measurements),"incomplete timing export");
  require(!std::getline(detail,split)&&detail.eof(),"unexpected extra frame stages");
  // Windows will refuse to archive the first capture for the second
  // playback pass while this driver still has the CSVs open.
  stream.close();
  detail.close();
  fs::copy_file(csv,output/L"performance.csv");
  fs::copy_file(stages,output/L"performance-stages.csv");
  if(fs::exists(cadence)){
   fs::copy_file(cadence,output/L"performance-cadence.csv");
   const auto pos=line.find(L"DXGI pacing ");
   require(pos!=std::wstring::npos,"missing pacing status");
   std::wcout<<L"Preview pacing = "<<line.substr(pos,line.find(L'\n',pos)-pos)<<std::endl;
  }
  wchar_t probe[2]{};
  if(GetEnvironmentVariableW(L"MTB_DX12_PACING_TEST",probe,2)==1&&probe[0]==L'1')
   probe_playback(output,profile);
  std::wcout<<L"PASS editor frame stages, rows "<<rows<<L", slowest ms "<<slow
            <<L", present "<<slow_present<<L", fence "<<slow_fence<<L", other "<<slow_other<<std::endl;
  std::wcout<<L"PASS editor performance CSV, frames "<<rows<<L", valid GPU timings "<<measurements
            <<L", missing "<<rows-measurements<<std::endl;
  SendMessageW(GetDlgItem(main,112),BM_CLICK,0,0);
  require(IsDlgButtonChecked(main,112)!=BST_CHECKED,"character preview still enabled");
  wait_idle();
  std::wcout<<L"PASS live Windows image and animated sprite preview"<<std::endl;
 }
 void dialog_result(const wchar_t* expected)const{
  HWND dialog=nullptr;
  until([&]{return (dialog=window(L"#32770"))!=nullptr;},15000,"no result dialog");
  std::wstring report;
  for(HWND line=nullptr;(line=FindWindowExW(dialog,line,L"Static",nullptr));){
   wchar_t text[1024]{};
   SendMessageW(line,WM_GETTEXT,1024,reinterpret_cast<LPARAM>(text));
   report+=text;
  }
  std::wcout<<L"Editor command: "<<report<<std::endl;
  require(report.find(expected)!=std::wstring::npos,"unexpected editor command result");
  // A single-button MessageBox can expose IDCANCEL for the OK button.
  const auto ok=FindWindowExW(dialog,nullptr,L"Button",nullptr);
  if(ok)PostMessageW(ok,BM_CLICK,0,0);
  else PostMessageW(dialog,WM_CLOSE,0,0);
  const auto start=GetTickCount64();
  until([&]{
   if(!IsWindow(dialog))return true;
   if(GetTickCount64()-start>1000)PostMessageW(dialog,WM_CLOSE,0,0);
   return false;
  },6000,"result dialog did not close");
 }
 void file_command(int control,const fs::path& path)const{
  require(PostMessageW(main,WM_COMMAND,control,0)!=FALSE,"file command");
  HWND dialog=nullptr;
  struct Fields {HWND filename=nullptr;bool trace=false;} fields;
  const auto start=GetTickCount64();
  bool logged=false;
  until([&]{
   dialog=window(L"#32770");
   if(!dialog)return false;
   // Explorer and classic dialogs nest the file name edit differently.
   fields.trace=!logged&&GetTickCount64()-start>2000;
   EnumChildWindows(dialog,[](HWND child,LPARAM arg)->BOOL{
    auto& found=*reinterpret_cast<Fields*>(arg);
    if(!IsWindowVisible(child))return TRUE;
    wchar_t name[64]{},parent[64]{};
    GetClassNameW(child,name,64);
    GetClassNameW(GetParent(child),parent,64);
    const auto id=GetDlgCtrlID(child);
    if(found.trace)std::wcout<<L"Dialog control "<<name<<L" "<<id<<L" in "<<parent<<std::endl;
    if(lstrcmpiW(name,L"Edit")!=0)return TRUE;
    if(id==0x480||id==0x47c||GetDlgCtrlID(GetParent(child))==0x47c||
       (id==1001&&lstrcmpiW(parent,L"ComboBox")==0))found.filename=child;
    return TRUE;
   },reinterpret_cast<LPARAM>(&fields));
   logged|=fields.trace;
   return fields.filename!=nullptr;
  },12000,"file dialog missing filename field");
  const auto edit=fields.filename;
  // Explorer populates its suggested name asynchronously. Wait for the
  // edit to retain the chosen absolute path before accepting the dialog.
  Sleep(500);
  until([&]{
   if(control==108){
    // EM_REPLACESEL sends the edit notification used by the shell to
    // update the suggested file name in the Save As dialog.
    SendMessageW(edit,EM_SETSEL,0,-1);
    SendMessageW(edit,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(path.c_str()));
   }else require(SendMessageW(edit,WM_SETTEXT,0,reinterpret_cast<LPARAM>(path.c_str()))!=0,"file path");
   Sleep(250);
   wchar_t text[2048]{};
   SendMessageW(edit,WM_GETTEXT,std::size(text),reinterpret_cast<LPARAM>(text));
   return path.native()==text;
  },5000,"filename changed during navigation");
  PostMessageW(GetDlgItem(dialog,IDOK),BM_CLICK,0,0);
  until([&]{return !IsWindow(dialog);},12000,"file dialog did not close");
  dialog_result(control==105?L"Imported ":L"PNG exported.");
 }
 mtb::RgbaImage render(IWICImagingFactory* factory,const fs::path& path,const mtb::RgbaImage& expected,const wchar_t* status)const{
  select(106,7);
  const auto dimension=[&](int id,unsigned value){
   const auto edit=GetDlgItem(main,id);
   const auto text=std::to_wstring(value);
   require(IsWindowEnabled(edit)&&SendMessageW(edit,WM_SETTEXT,0,reinterpret_cast<LPARAM>(text.c_str())),
           "custom output dimensions");
   wchar_t result[32]{};
   SendMessageW(edit,WM_GETTEXT,32,reinterpret_cast<LPARAM>(result));
   require(text==result,"output dimension did not persist");
  };
  dimension(3201,expected.width);
  dimension(3202,expected.height);
  const auto button=[&](int id){
   const auto h=GetDlgItem(main,id);
   wchar_t kind[32]{};
   require(h&&GetClassNameW(h,kind,32)&&!lstrcmpiW(kind,L"Button"),"resize or project control ID collision");
   return h;
  };
  for(int id:{104,105,107,108,160,161,162})require(IsWindowEnabled(button(id)),"control disabled before resize");
  for(int id=3260;id<3276;++id){
   wchar_t kind[32]{};
   require(GetClassNameW(GetDlgItem(main,id),kind,32)&&!lstrcmpiW(kind,L"Edit"),"animation clip edit missing");
  }
  DWORD_PTR response=0;
  require(SendMessageTimeoutW(main,WM_COMMAND,107,0,SMTO_ABORTIFHUNG,5000,&response)!=0,"resize command");
  // A timer collects completion. If the test host was descheduled during
  // that interval, do not mistake a completed job for a live one.
  const bool guarded=!IsWindowEnabled(button(161))&&!IsWindowEnabled(button(162))&&
                     !IsWindowEnabled(button(105))&&IsWindowEnabled(button(160));
  require(guarded||IsWindowEnabled(button(107)),"source replacement enabled during resize");
  dialog_result(status);
  for(int id:{104,105,107,108,161,162})require(IsWindowEnabled(button(id)),"control stayed disabled after resize");
  if(guarded)std::wcout<<L"PASS project load and autosave restore guarded during resize, controls restored"<<std::endl;
  // Some Windows shells retain the editor's proposed name. Only collect
  // a new export in the disposable fixture directories, never an old file.
  const fs::path defaults[]={path.parent_path()/L"MTB-LSR.png",app_directory/L"MTB-LSR.png"};
  require(!fs::exists(path),"capture already exists");
  for(const auto& file:defaults)require(!fs::exists(file),"use clean export directories");
  file_command(108,path);
  for(const auto& file:defaults){
   if(!fs::exists(path)&&fs::is_regular_file(file)&&!fs::is_symlink(file)){
    std::wcout<<L"Collecting default export as "<<path.filename().wstring()<<std::endl;
    fs::rename(file,path);
   }
  }
  mtb::RgbaImage image;
  until([&]{return fs::is_regular_file(path);},4000,"exported PNG not at selected path");
  require(mtb::load_image(factory,path.c_str(),image),"decode editor PNG");
  require(image.width==expected.width&&image.height==expected.height&&
          (expected.pixels.empty()||image.pixels==expected.pixels),
          "rendered PNG differs from reference");
  if(expected.pixels.empty())std::wcout<<L"Captured original DX12 output"<<std::endl;
  else std::wcout<<path.filename().wstring()<<L" verified all "<<image.pixels.size()<<L" RGBA channels"<<std::endl;
  return image;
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
 // Only requested by the disposable offline WARP job. Keep the original
 // process handle open throughout identity checks to prevent PID reuse.
 void interrupt_inference(){
  require(warp&&interrupt_server&&child&&WaitForSingleObject(child,0)==WAIT_TIMEOUT,
          "no private test server to interrupt");
  const DWORD pid=GetProcessId(child);
  wchar_t path[32768]{};
  DWORD length=static_cast<DWORD>(std::size(path));
  require(pid&&child_id()==pid&&QueryFullProcessImageNameW(child,0,path,&length)&&
          fs::equivalent(path,app_directory/L"LocalAI"/L"llama-server.exe"),
          "only the editor's bundled test server can be interrupted");
  set(3109,L"Write a detailed paragraph describing sprite playback and frame timing.");
  click(3110);
  require(!IsWindowEnabled(field(3110)),"no inference in progress");
  const HANDLE target=OpenProcess(PROCESS_TERMINATE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
  require(target!=nullptr,"test server interrupt handle");
  const bool stopped=GetProcessId(target)==pid&&WaitForSingleObject(child,0)==WAIT_TIMEOUT&&
                     TerminateProcess(target,42);
  CloseHandle(target);
  require(stopped&&WaitForSingleObject(child,8000)==WAIT_OBJECT_0,"test server interruption");
  CloseHandle(child);
  child=nullptr;
  until([&]{return get(3107).find(L"llama.cpp stopped")==0;},30000,"missing offline transition");
  wait_idle();
  require(!child_id()&&get(3108).find(L"Offline guidance only")!=std::wstring::npos&&
          get(3112).find(L"Model reply")==std::wstring::npos,"stale response after server exit");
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
  Sleep(120); // allow the newly visible controls to paint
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

static void check_evidence(const fs::path& dir,bool revised=false,bool startup_failure=false,unsigned extra=0,bool online=false){
 using namespace mtb::ai::v2;
 EnhancedEpisodicMemoryStore store;
 require(store.load_from_file(dir/"learning.mtblearn"),"unreadable learning store");
 AlgorithmLearningRecord item;
 require(store.lookup("test:orion",item),"existing lesson lost");
 bool verified=false,observed=false,proposal=false,strip=false,over=false,rows=false,consulted=false;
 std::set<std::string> row_notes,resize_notes;
 for(const auto& entry:store.recall("",StudioDomain::Shared,64,false,RecallPurpose::AllEvidence)){
  const bool row_note=entry.id.find("proposal:row-stream-v1:")==0;
  if(row_note||entry.id.find("proposal:rgba-area-v2:")==0){
   const auto key=learning_detail::hex64(learning_detail::fnv1a64(
       entry.parameters_summary+entry.provenance+entry.why_explanation));
   require(entry.id.size()>=key.size()&&entry.id.substr(entry.id.size()-key.size())==key&&
           !entry.verified&&entry.outcome==LearningOutcome::Partial&&
           entry.provenance.find("local-llm:llama-cpp/mtb-local")==0&&
           (row_note?row_notes:resize_notes).insert(key).second,"invalid or duplicate CPU research record");
  }
  if(entry.id.find("verified:row-stream-v1:")==0)
   strip=entry.verified&&entry.outcome==LearningOutcome::Succeeded&&
    entry.benchmark_evidence==BenchmarkEvidenceKind::Measured&&entry.metric_value>0&&
    entry.metric_value<=4096&&entry.algorithm_id=="RowStream";
  if(entry.id.find("failure:row-stream-v1:")==0)
   over=entry.outcome==LearningOutcome::Failed&&entry.metric_value>4096;
  if(entry.id.find("proposal:row-stream-v1:")==0)
   rows=!entry.verified&&entry.outcome==LearningOutcome::Partial&&
    entry.provenance.find("local-llm:llama-cpp/mtb-local")==0;
  if(entry.id.find("verified:rgba-area-v2:")==0){
   verified=entry.verified&&entry.outcome==LearningOutcome::Succeeded&&
    entry.benchmark_evidence==BenchmarkEvidenceKind::Measured&&entry.metric_value==0&&
    entry.algorithm_id=="Coverage"&&entry.provenance.find("panels=12")!=std::string::npos;
  }
  if(entry.id.find("failure:rgba-area-v2:")==0)
   observed=entry.outcome==LearningOutcome::Failed&&entry.metric_value>0;
  if(entry.id.find("proposal:rgba-area-v2:")==0){
   if(entry.provenance.find("reference=manual:pixel-area")!=std::string::npos)consulted=true;
   proposal=!entry.verified&&entry.outcome==LearningOutcome::Partial&&
    entry.provenance.find("local-llm:llama-cpp/mtb-local")==0;
  }
 }
 require(observed&&verified&&proposal,"missing experiment, verified outcome or local model proposal");
 require(strip&&over&&rows,"missing strip experiment, model proposal or verified improvement");
 require(consulted==revised,"incorrect local research provenance");
 // Retest also asks the CPU studies to reconsider the revised reference
 // library. There can be one additional distinct reply per CPU study.
 if(startup_failure&&(hardware||warp)){
  const unsigned initial=online?3u:2u;
  require(row_notes.size()>=1&&row_notes.size()<=2&&resize_notes.size()>=initial&&resize_notes.size()<=initial+1,
          "unexpected number of CPU proposals after explicit retest");
  std::wcout<<L"CPU research notes after Retest, row "<<row_notes.size()<<L", resize "<<resize_notes.size()<<std::endl;
  extra+=static_cast<unsigned>(row_notes.size()+resize_notes.size()-initial-1);
 }
 require(store.size()==7u+extra+unsigned(revised)+unsigned(startup_failure),"lost data or duplicate learning records");
 if(startup_failure)require(store.lookup("observed:v1:model-start",item)&&!item.verified&&
    item.outcome==LearningOutcome::Failed,"missing startup observation");
 std::wcout<<L"Checked durable records = "<<store.size()<<L" including verified measurements and separate proposal"<<std::endl;
}

// The editor is closed. Record a synthetic dispatch failure through the
// production guard and event writer. No driver reset or forced timeout.
static std::string simulate_failure(const fs::path& dir){
 using namespace mtb::ai::v2;
 automatic::Store store;
 require(store.load_from_file(dir/"learning.mtblearn"),"read adapter from study");
 std::string identity;
 for(const auto& r:store.recall("",StudioDomain::Shared,64,false,RecallPurpose::AllEvidence))
  if(r.id.find("dx12-time:v1:")==0)identity=r.hardware_runtime_version;
 require(!identity.empty(),"missing test adapter");
 automatic::Request event;
 event.gpu_event={gpu::Fault::Dispatch,gpu::Method::Half,0,identity};
 require(automatic::protect(dir,event.gpu_event),"save simulated fault");
 mtb::sim_make::AiPolicy policy;
 require(policy.configure(mtb::sim_make::AiProvider::Local,true,false)&&policy.set_research_enabled(true),
         "fixture policy");
 mtb::ai::LocalLlmProvider offline;
 std::atomic<bool> cancel{false};
 auto result=automatic::run(dir,policy,offline,nullptr,event,cancel);
 require(result.snapshot&&result.changed==1,"GPU incident audit");
 event.gpu_event={gpu::Fault::VertexStream,gpu::Method::Original,0,identity};
 require(automatic::protect(dir,event.gpu_event),"save simulated vertex failure");
 result=automatic::run(dir,policy,offline,nullptr,event,cancel);
 require(result.snapshot&&result.changed==1,"vertex incident audit");
 const auto before=gpu::Health::load(dir,identity);
 require(automatic::protect(dir,{gpu::Fault::Budget,gpu::Method::Area,0,identity})&&
         automatic::protect(dir,{gpu::Fault::Allocation,gpu::Method::Area,0,identity})&&
         gpu::load_pressure(dir,identity).strikes==2&&gpu::Health::load(dir,identity).same(before),
         "simulated pressure changed a shader exclusion");
 std::wcout<<L"SIMULATED budget and allocation failures saved separately from shader exclusions"<<std::endl;
 std::wcout<<L"SIMULATED HalfCS and vertex streaming failures saved while editor closed"<<std::endl;
 return identity;
}

static unsigned check_gpu_evidence(const fs::path& dir,bool online,bool restarted=false,bool recovered=false){
 using namespace mtb::ai::v2;
 EnhancedEpisodicMemoryStore store;
 require(store.load_from_file(dir/"learning.mtblearn"),"load GPU evidence");
 bool dispatch_fault=false,stream_fault=false,informed=false,proposal=false,area=false,direct=false,tiled=false,half=false,quad=false;
 unsigned records=0,comparisons=0,benchmarks=0,vertices=0,incidents=0;
 bool vertex_proposal=false,live_recalled=false,model_layout=false;
 unsigned live=0;
 for(const auto& r:store.recall("",StudioDomain::Shared,64,false,RecallPurpose::AllEvidence)){
  if(r.id.find("dx12-live:v1:")==0){
   ++records;++live;
   require(r.outcome==LearningOutcome::Partial&&!r.verified&&r.metric_value>0&&
           r.benchmark_evidence==BenchmarkEvidenceKind::Measured&&
           !automatic::live_advice(store,r.hardware_runtime_version).empty(),"invalid live upload window");
   std::wcout<<L"Observed in editor = "<<std::wstring(r.why_explanation.begin(),r.why_explanation.end())<<std::endl;
  }
  if(r.id.find("dx12-vertices:v1:")==0){
   ++records;++vertices;
   require(r.verified&&r.metric_name=="stream_over_fresh_cpu_upload_time"&&r.metric_value>0&&
           r.why_explanation.find("GPU checks 16")!=std::string::npos&&
           r.benchmark_evidence==BenchmarkEvidenceKind::Measured,"invalid live vertex evidence");
  }
  if(r.id.find("gpu-fault:v1:")==0){
   ++incidents;
   ++records;
   require(!r.verified&&r.outcome==LearningOutcome::Failed&&
           r.benchmark_evidence==BenchmarkEvidenceKind::NotRecorded,"promoted GPU failure");
   const auto identity=r.hardware_runtime_version;
   require(!identity.empty()&&r.provenance==identity,"missing incident adapter");
   dispatch_fault|=r.id==automatic::gpu_failure({gpu::Fault::Dispatch,gpu::Method::Half,0,identity}).id;
   stream_fault|=r.id==automatic::gpu_failure({gpu::Fault::VertexStream,gpu::Method::Original,0,identity}).id;
  }
  if(r.id.find("proposal:dx12-v2:")==0){
   live_recalled|=r.provenance.find("prior live preview=")!=std::string::npos&&
                  r.provenance.find("vertices=local-llm:llama-cpp/mtb-local")!=std::string::npos;
   vertex_proposal|=r.provenance.find("vertices=local-llm:llama-cpp/mtb-local")!=std::string::npos;
   informed|=r.provenance.find("prior memory pressure=repeated")!=std::string::npos&&
             r.provenance.find("prior fault context=Paused until Retest: HalfCS vertex streaming")!=std::string::npos&&
             r.provenance.find("local-llm:llama-cpp/mtb-local")==0;
   ++records;
   require(!r.verified&&r.outcome==LearningOutcome::Partial,"promoted model proposal");
   const bool model=r.provenance.find("local-llm:llama-cpp/mtb-local")==0&&
       r.provenance.find("layout=local-llm:")!=std::string::npos;
   const bool referenced=r.provenance.find("reference=web:microsoft:")!=std::string::npos;
   require(online||!referenced,"unexpected Microsoft HLSL reference in offline DX12 study");
   model_layout|=model;
   proposal|=model&&referenced==online;
  }
  if(r.id.find("dx12-bench:v1:")==0){
   ++records;
   ++benchmarks;
   require(r.verified&&r.metric_name=="median_dispatch_us"&&r.metric_value>0&&
           r.benchmark_evidence==BenchmarkEvidenceKind::Measured,"invalid dispatch measurement");
  }
  if(r.id.find("dx12-time:v1:")==0){
   ++records;
   ++comparisons;
   require(r.verified&&r.metric_name=="tiled_over_direct_dispatch_time"&&r.metric_value>0&&
           r.benchmark_evidence==BenchmarkEvidenceKind::Measured,"invalid tile comparison");
  }
  if(r.id.find("dx12:v1:")!=0)continue;
  ++records;
  require(r.hardware_backend==(warp?"WARP software":"DirectX 12")&&r.verified&&
          r.benchmark_evidence==BenchmarkEvidenceKind::Measured&&r.metric_value==0&&
          r.provenance.find("shader ")!=std::string::npos,"missing measured GPU result");
  area|=r.algorithm_id=="AreaCS";
  direct|=r.algorithm_id=="DirectCS";
  tiled|=r.algorithm_id=="TiledCS";
  half|=r.algorithm_id=="HalfCS";
  quad|=r.algorithm_id=="QuadCS";
 }
 require(live==unsigned(restarted)&&(!recovered||live_recalled),"live measurements or Qwen recall missing");
 require(vertex_proposal&&vertices==1&&incidents==(restarted?2u:0u),"missing live GPU research, evidence or incident");
 require(comparisons==(restarted?2u:1u),"missing device-bound comparison");
 std::wcout<<L"Verified tile configurations = "<<comparisons<<std::endl;
 require(dispatch_fault==restarted&&stream_fault==restarted&&informed==restarted,"missing local model failure research");
 require(benchmarks==comparisons*4,"missing per-workload evidence");
 require(area&&direct&&tiled&&half&&quad,"missing verified DX12 shader measurements");
 require(model_layout,"missing local model DX12 shader or tile layout proposal");
 require(proposal,"online DX12 research missing Microsoft HLSL attribution. Check public sources and Retest.");
 std::wcout<<L"PASS verified DX12 shaders and local layout proposal, Microsoft HLSL reference "
           <<(online?L"attributed":L"disabled")<<std::endl;
 return records;
}

static void check_render_evidence(const fs::path& dir,bool online){
 using namespace mtb::ai::v2;
 EnhancedEpisodicMemoryStore store;
 require(store.load_from_file(dir/"learning.mtblearn"),"load render evidence");
 bool measured=false,researched=false,linear=false;
 for(const auto& r:store.recall("",StudioDomain::Shared,32,false,RecallPurpose::AllEvidence)){
  if(r.id.find("render:alpha-linear-v1:")==0)
   linear=r.verified&&r.benchmark_evidence==BenchmarkEvidenceKind::Measured&&r.metric_value==0&&
          r.algorithm_id=="AlphaLinear";
  if(r.id.find("render:rgba-area-v2:")==0)
   measured=r.verified&&r.benchmark_evidence==BenchmarkEvidenceKind::Measured&&r.metric_value==0&&
            r.algorithm_id=="Coverage"&&r.provenance.find("31x29")!=std::string::npos;
  if(r.id.find("proposal:rgba-area-v2:")==0 && !r.verified &&
     r.provenance.find("local-llm:llama-cpp/mtb-local")==0 &&
     r.provenance.find("reference=web:opencv:")!=std::string::npos &&
     r.provenance.find("reference=web:w3c:")!=std::string::npos)researched=true;
 }
 require(measured&&linear&&researched==online,"missing measurement or real model web proposal");
}

struct RenderFixture {
 Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
 mtb::RgbaImage source{61,53,{}},baseline{23,19,{}},coverage{23,19,{}};
 explicit RenderFixture(const fs::path& output){
  require(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&factory))),"WIC factory");
  for(int y=0;y<53;++y)for(int x=0;x<61;++x){
   const int r=(x-30)*(x-30)+(y-26)*(y-26);
   using Pixel=std::array<std::uint8_t,4>;
   const auto p=r>500 ? Pixel{247,0,120,0} : r>410 ? Pixel{255,178,35,160} :
      (x+y)%3==0 ? Pixel{0,89,120,255} : Pixel{12,210,174,255};
   source.pixels.insert(source.pixels.end(),p.begin(),p.end());
  }
  require(mtb::save_png(factory.Get(),(output/L"source.png").c_str(),source),"save input PNG");
  require(mtb::upscale::resize_rgba(source.pixels,61,53,23,19,baseline.pixels),"bilinear baseline");
  coverage.pixels=mtb::ai::v2::resize_lab::reference_grid(source.pixels,61,53,23,19);
  unsigned changed=0;
  for(std::size_t i=0;i<coverage.pixels.size();++i)changed+=coverage.pixels[i]!=baseline.pixels[i];
  require(changed>0,"trivial input");
  std::wcout<<L"Independent 61x53 to 23x19 oracle: "<<changed<<L" different channels from bilinear"<<std::endl;
 }
};

static void run(const fs::path& exe,const fs::path& model,const fs::path& dir,const fs::path& output,bool online){
 mtb::RgbaImage original_gpu;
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
  unsigned checked=0;
  for(const auto& q:measurement_tests::questions){
   auto wide=[](const char* ascii){const std::string value(ascii);return std::wstring(value.begin(),value.end());};
   app.set(3109,wide(q.prompt).c_str());
   app.click(3110);
   app.wait_idle();
   const auto answer=app.get(3111),source=app.get(3112);
   std::wcout<<L"Measured = "<<answer<<L" / "<<source<<std::endl;
   require(source.find(L"Verified measurement  |  CPU replay, ")==0&&
           source.find(wide(q.source))!=std::wstring::npos,"wrong CPU measurement source");
   require(answer==wide(q.expected),"wrong CPU measurement answer");
   if(++checked==1)app.capture(output,L"learned.bmp");
   if(checked==2)app.capture(output,L"stream.bmp");
  }
  app.ready();
  std::wcout<<L"PASS "<<checked<<L" direct CPU measurement answers after restart, managed server still ready"<<std::endl;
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
  if(!output.empty()){
   RenderFixture test(output);
   if(warp||hardware){
    wchar_t text[2048]{};
    unsigned long held=0,ticks=0;
    until([&]{
     SendMessageW(GetDlgItem(app.main,3221),WM_GETTEXT,std::size(text),reinterpret_cast<LPARAM>(text));
     const auto* start=std::wcsstr(text,L"Idle redraws saved ");
     return start&&std::swscanf(start,L"Idle redraws saved %lu of %lu",&held,&ticks)==2&&held>0;
    },12000,"no idle DX12 holds");
    require(held<ticks,"missing initial empty presentation");
    std::wcout<<L"PASS editor idle skipped "<<held<<L" of "<<ticks<<L" empty redraws"<<std::endl;
   }
   app.select(3204,1); // deterministic CPU comparison even if a GPU is present
   app.file_command(105,output/L"source.png");
   require(!fs::exists(dir/"render.cfg")&&!fs::exists(dir/"opencv.excerpt"),"unexpected web access");
   if(online){
    require(!IsWindowEnabled(app.field(3127)),"web enabled while offline");
    app.select(3203,1); // Online optional on the current untitled project.
    app.click(3127);
    app.ready();
    std::wcout<<L"Web study = "<<app.get(3129)<<L" / "<<app.get(3120)<<std::endl;
    require(app.get(3129).find(L"2 downloaded")!=std::wstring::npos,"expected two live sources");
    require(app.get(3129).find(L"Original renderer")==0,"web research enabled rendering");
    app.capture(output,L"web.bmp");
   }
   app.render(test.factory.Get(),output/L"baseline.png",test.baseline,L"CPU resize completed.");
   if(warp||hardware){
    app.select(3204,2);
    original_gpu=app.render(test.factory.Get(),output/L"gpu-baseline.png",{23,19,{}},L"GPU resize completed.");
    require(original_gpu.pixels!=test.coverage.pixels,"inconclusive GPU baseline");
    app.select(3204,1);
   }
   app.click(3128);
   app.ready();
   std::wcout<<L"Verification = "<<app.get(3129)<<std::endl;
   require(app.get(3129).find(L"Coverage + AlphaLinear")==0,"render checks failed");
   app.click(3121);
   std::wcout<<L"Render results = "<<app.get(3122)<<std::endl;
   app.capture(output,L"render.bmp");
   check_render_evidence(dir,online);
   app.render(test.factory.Get(),output/L"verified.png",test.coverage,L"Verified Coverage");
   mtb::RgbaImage detailImage{14,11,{}};
   std::mt19937 rng(772);
   for(unsigned i=0;i<14*11*4;++i)detailImage.pixels.push_back(static_cast<std::uint8_t>(rng()));
   const auto enlarged=mtb::ai::v2::resize_lab::tent_reference(detailImage.pixels,14,11);
   const auto file=output/L"detail.png";
   require(mtb::save_png(test.factory.Get(),file.c_str(),detailImage),"save enlargement source");
   app.file_command(105,file);
   app.render(test.factory.Get(),output/L"enlarged.png",{28,22,enlarged},L"Verified AlphaLinear");
   if(warp||hardware){
    app.click(3130);
    app.ready();
    std::wcout<<L"DX12 study = "<<app.get(3131)<<L" / "<<app.get(3120)<<L" / "<<app.get(3129)<<std::endl;
    require(app.get(3131).find(L"Active   AreaCS")==0,"GPU checks not active");
    require(app.get(3131).find(warp?L"WARP software":L"DX12 /")!=std::wstring::npos,"wrong adapter");
    app.click(3121);
    std::wcout<<L"DX12 report = "<<app.get(3122)<<std::endl;
    app.capture(output,L"gpu.bmp");
    check_gpu_evidence(dir,online);
    app.select(3204,2);
    app.render(test.factory.Get(),output/L"gpu-enlarged.png",{28,22,enlarged},L"GPU resize completed. Verified");
    app.file_command(105,output/L"enlarged.png");
    const auto reduced=mtb::ai::v2::resize_lab::reference_grid(enlarged,28,22,14,11);
    app.live_preview(output,dir.parent_path());
    app.render(test.factory.Get(),output/L"gpu-half.png",{14,11,reduced},L"GPU resize completed. Verified");
    app.file_command(105,output/L"source.png");
    app.render(test.factory.Get(),output/L"gpu-reduction.png",test.coverage,L"GPU resize completed. Verified AreaCS");
   }
  }else app.click(3105);
  app.close();
  app.stopped();
 }
 if(!output.empty()){
  const auto identity=(warp||hardware)?simulate_failure(dir):std::string{};
  Editor app(exe);
  app.wait_main();
  app.wait_child();
  app.open_panel();
  app.ready();
  std::wcout<<L"Render restart = "<<app.get(3129)<<std::endl;
  require(app.get(3129).find(L"Coverage + AlphaLinear")==0,"render improvement lost on restart");
  if(online)require(app.get(3129).find((warp||hardware)?L"3 cached":L"2 cached")!=std::wstring::npos,"missing research cache");
  if(warp||hardware){
   check_gpu_evidence(dir,online,true);
   app.click(3121);
   std::wcout<<L"DX12 restart = "<<app.get(3122)<<std::endl;
   require(app.get(3122).find(L"other tile layout")!=std::wstring::npos,"missing adaptive tile study");
   app.capture(output,L"gpu-restart.bmp");
   const auto restricted=app.get(3122);
   require(restricted.find(L"Recent GPU memory pressure.")!=std::wstring::npos,
           "missing recent memory pressure in local model study");
   std::wcout<<L"PASS local Qwen restart study included simulated memory pressure and shader history"<<std::endl;
   require(restricted.find(L"Paused until Retest: HalfCS vertex streaming")!=std::wstring::npos&&
           restricted.find(L"Live preview CPU upload")==std::wstring::npos&&
           restricted.find(L"\r\nHalfCS ")==std::wstring::npos,"failed shader was retried at startup");
   RenderFixture test(output);
   app.select(3204,2);
   app.file_command(105,output/L"enlarged.png");
   mtb::RgbaImage detail;
   require(mtb::load_image(test.factory.Get(),(output/L"enlarged.png").c_str(),detail),"reload detail");
   const auto half=mtb::ai::v2::resize_lab::reference_grid(detail.pixels,28,22,14,11);
   app.render(test.factory.Get(),output/L"gpu-fallback.png",{14,11,half},L"Verified AreaCS");
   app.click(3119);
   app.ready();
   const auto recovered=app.get(3122);
   std::wcout<<L"DX12 recovery = "<<recovered<<std::endl;
   require(recovered.find(L"Retest passed. GPU restrictions cleared.")!=std::wstring::npos&&
           recovered.find(L"Live preview CPU upload")!=std::wstring::npos&&
           recovered.find(L"HalfCS ")!=std::wstring::npos,"explicit GPU recovery");
   const auto health=mtb::ai::v2::gpu::Health::load(dir,identity);
   require(!health.mask&&!health.damaged,"persistent recovery");
   app.capture(output,L"gpu-recovery.bmp");
   app.render(test.factory.Get(),output/L"gpu-recovered.png",{14,11,half},L"GPU resize completed. Verified");
   std::wcout<<L"PASS simulated fault, native fallback, explicit retest and restored eligibility"<<std::endl;
  }
  RenderFixture test(output);
  app.select(3204,0);
  app.file_command(105,output/L"source.png");
  app.render(test.factory.Get(),output/L"restart.png",test.coverage,(warp||hardware)?L"Verified AreaCS":L"Verified Coverage");
  app.click(3128);
  app.ready();
  require(app.get(3129).find(L"Original renderer")==0,"rollback unavailable");
  if(warp||hardware){
   require(app.get(3131).find(L"Study only")==0,"GPU path still enabled");
   app.select(3204,2);
   app.render(test.factory.Get(),output/L"gpu-rollback.png",original_gpu,L"GPU resize completed.");
   if(online)fs::copy_file(dir/"microsoft.excerpt",output/"microsoft.excerpt");
   app.click(3130);
   app.ready();
   require(app.get(3131).find(L"GPU tests off")==0,"GPU opt-out failed");
  }
  app.select(3204,1);
  app.render(test.factory.Get(),output/L"rollback.png",test.baseline,L"CPU resize completed.");
  if(online){
   app.click(3127);
   app.ready();
   for(const auto* name:{"opencv.excerpt","w3c.excerpt"})fs::copy_file(dir/name,output/name);
  }
  if(interrupt_server){
   app.interrupt_inference();
   app.click(3104);
   app.wait_child();
   app.ready();
   app.ask(question,L"COBALT-915",L"manual:zephyr");
  }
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
  const unsigned renderer=output.empty()?0:online?3:2;
  const unsigned graphics=(warp||hardware)?check_gpu_evidence(dir,online,true,true):0;
  check_evidence(dir,true,true,renderer+graphics+(interrupt_server?2u:0u),online);
  if(interrupt_server){
   using namespace mtb::ai::v2;
   automatic::Store store;
   require(store.load_from_file(dir/"learning.mtblearn"),"read interrupted inference records");
   for(const auto kind:{automatic::Failure::ModelExit,automatic::Failure::Inference}){
    const auto expected=automatic::observation(kind);
    automatic::Record saved;
    require(store.lookup(expected.id,saved)&&!saved.verified&&saved.outcome==LearningOutcome::Failed&&
            saved.provenance==expected.provenance&&saved.algorithm_id==expected.algorithm_id,
            "invalid model interruption evidence");
   }
   std::wcout<<L"PASS interrupted local inference, offline transition, explicit reconnect and two durable unverified observations"<<std::endl;
  }
  if(!online&&(warp||hardware)){
   for(const auto* file:{"opencv.excerpt","w3c.excerpt","microsoft.excerpt"})
    require(!fs::exists(dir/file),"web excerpt during offline run");
   using namespace mtb::ai::v2;
   automatic::Store store;
   require(!render_research::options(dir).online&&store.load_from_file(dir/"learning.mtblearn"),"offline options");
   for(const auto& record:store.recall("",StudioDomain::Shared,64,false,RecallPurpose::AllEvidence))
    require(record.provenance.find("reference=web:")==std::string::npos,"offline study attributed to web");
   std::wcout<<L"PASS offline DX12 and local Qwen, no web excerpts or web references"<<std::endl;
  }
  if(!output.empty())fs::copy_file(dir/"learning.mtblearn",output/"learning.mtblearn");
 }
}

int wmain(int argc,wchar_t** argv){
 try{
  warp=(argc==6||argc==7)&&std::wstring(argv[5])==L"--warp";
  hardware=argc==6&&std::wstring(argv[5])==L"--hardware";
  const bool online=argc>=5&&std::wstring(argv[4])==L"--online";
  const bool offline=argc>=5&&std::wstring(argv[4])==L"--offline";
  interrupt_server=argc==7&&warp&&offline&&std::wstring(argv[6])==L"--interrupt-server";
  require(argc==3||argc==4||((online||offline)&&(argc==5||(argc==6&&(warp||hardware))))||interrupt_server,
          "usage: ai_managed_gui_live_test.exe EDITOR_EXE MODEL_GGUF [NEW_OUTPUT_DIR [--online|--offline [--warp|--hardware]]]");
  PWSTR raw=nullptr;
  require(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)),"profile path");
  const auto root=fs::path(raw)/L"MTBStudioX"/L"WindowsNext";
  CoTaskMemFree(raw);
  require(!fs::exists(root),"use an isolated Windows account with no editor profile");
  const auto dir=root/L"AI";
  require(fs::create_directories(dir),"test profile");
  fs::path output;
  if(argc>=4){
   output=fs::absolute(argv[3]);
   require(fs::create_directory(output),"use a new capture directory");
  }
  require(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"initialize COM");
  run(fs::absolute(argv[1]),fs::absolute(argv[2]),dir,output,online);
  CoUninitialize();
  std::wcout<<L"PASS managed server startup, native inference, evidence restart and cleanup"<<std::endl;
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<std::endl;
  return 1;
 }
}
