#include <windows.h>
#include "../Core/cpp20_check.hpp"
#include "../Core/utf8_path.hpp"
#include <shellapi.h>
#include <future>
#include <dbghelp.h>
#include <cstdlib>
#include "../Core/persistence.hpp"
#include "../Core/windows_hid_discovery.hpp"
#include "../Core/windows_hid_input.hpp"
#include "../Core/windows_gamepad.hpp"
#include "../Core/input_providers.hpp"
#include "../Core/controller_profiles.hpp"
#include "../Core/fighting_stage_runtime.hpp"
#include "../Core/fighting_knockback.hpp"
#include "../Core/fighting_preview_moves.hpp"
#include "character_window.hpp"
#include "theme.hpp"
#include "panel_sections.hpp"
#include "dialogue_edit.hpp"
#include "windows_speech_provider.hpp"
#include "dialogue_voice.hpp"
#include <mmsystem.h>
#include "media_import_job.hpp"
#include "import_outcome.hpp"
#include "av_drift_monitor.hpp"
#include "subtitle_overlay.hpp"
#include "timeline_edit.hpp"
#include "long_wav_import.hpp"
#include "atomic_file.hpp"
#include "autosave.hpp"
#include "stage_play_window.hpp"
#include "crash_report.hpp"
#include "build_info.hpp"
#include "window_self_test.hpp"
#include "studio_layout.hpp"
#include "../Core/sprite_facing.hpp"
#include "survival_play_window.hpp"
#include "fps_play_window.hpp"
#include "timeline_audio.hpp"
#include "stage_object_editor.hpp"
#include "stage_view_window.hpp"
#include "clone_mode_window.hpp"
#include "windows_timeline_media_source.hpp"
#include "timeline_mp4.hpp"
#include "../Core/sim_make_engine_registry.hpp"
#include "../Core/hybrid_project_session.hpp"
#include "../Core/hybrid_engine.hpp"
#include "../Core/media_timeline_viewport.hpp"
#include "../Core/media_timeline_drag_controller.hpp"
#include "../Core/media_timeline_edit_history.hpp"
#include "../Core/media_timeline_waveform.hpp"
#include "../Core/windows_wasapi_backend.hpp"
#include "../Core/fighting_animation_config.hpp"
#include "../Core/fighting_roster_config.hpp"
#include "../Core/stage_config.hpp"
#include "../Core/stage_editor_document.hpp"
#include "../Core/stage_package.hpp"
#include "../Core/stage_zip.hpp"
#include "../Core/utf8_text_file.hpp"
#include <sstream>
#include "../Core/asset_decode_queue.hpp"
#include <set>
#include <stdexcept>
#include <locale>
#include "../Core/fighting_dynamic_hitboxes.hpp"
#include "../Core/sdl_gamepads.hpp"
#include "../Core/windows_detection.hpp"
#include "../Core/npu_detection.hpp"
static mtb::NpuStatus npu_status=mtb::NpuStatus::Unknown;
// Full hardware detection (system_info.hpp) runs once on a worker thread at
// startup; refresh_status() picks the result up. Only detected hardware counts.
static std::future<mtb::system::SystemInfo> hardware_detection;
static mtb::system::SystemInfo system_info;
static bool hardware_ready=false;
static std::wstring hardware_line;
#include "../Core/dx12_viewport.hpp"
#include "../Core/dx12_image_preview.hpp"
#include "../Core/dx12_character_preview.hpp"
#include "../Core/dx12_resize_pipeline.hpp"
#include "../Core/dx12_resize_resources.hpp"
#include "../Core/dx12_resize_transfer.hpp"
#include "../Core/dx12_resize_execute.hpp"
#include "../Core/dx12_upscale_provider.hpp"
#include "../Core/image_wic.hpp"
#include "../Core/image_budget.hpp"
#include "../Core/processing_stats.hpp"
#include "../Core/lsr_graphics_diagnostics.hpp"
#include "../Core/speech_generation_service.hpp"
#include "../Core/kokoro_async_synthesis_job.hpp"
#include "../Core/generated_audio_asset_commit.hpp"
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#include <commctrl.h>
#include <memory>
static std::shared_ptr<mtb::audio::kokoro::KokoroWorkerProcess> kokoro_worker;
static mtb::audio::kokoro::KokoroAsyncSynthesisJob kokoro_async_job;
static std::vector<std::uint8_t> kokoro_last_wav;
static mtb::ProcessingStats processing_stats;
#include <commdlg.h>
#include <cwchar>
#include <algorithm>
static mtb::RgbaImage imported_image, resized_image;
#include "../Core/background_job.hpp"
struct ResizeResult {mtb::RgbaImage image;mtb::settings::Compute actual=mtb::settings::Compute::Automatic;bool ok=false;double elapsed_ms=0;};
static mtb::BackgroundJob<ResizeResult> resize_job;
static bool resizing=false;
static void record_resize(unsigned w,unsigned h,mtb::settings::Compute actual,double ms,bool ok);
static bool discard_resize=false;
static HWND image_preview=nullptr;
static HWND asset_thumbnail_window=nullptr;
static mtb::RgbaImage asset_browser_thumb;
static std::size_t asset_browser_offset=0;
static bool asset_browser_navigating=false;
static mtb::RgbaImage original_thumb,processed_thumb;
static void make_thumb(const mtb::RgbaImage& src,mtb::RgbaImage& dst){
 dst={};
 if(!src.width||!src.height)return;
 double scale=(std::min)(1.0,(std::min)(512.0/src.width,512.0/src.height));
 mtb::RgbaImage temp;
 temp.width=(std::max)(1u,unsigned(src.width*scale));temp.height=(std::max)(1u,unsigned(src.height*scale));
 if(mtb::upscale::resize_rgba(src.pixels,src.width,src.height,temp.width,temp.height,temp.pixels)){
 for(std::size_t i=0;i<temp.pixels.size();i+=4)std::swap(temp.pixels[i],temp.pixels[i+2]);
 dst=std::move(temp);
 }
}
static void paint_image(HDC dc,const RECT& rc,const mtb::RgbaImage& img){
 if(img.pixels.empty())return;
 int w=rc.right-rc.left,h=rc.bottom-rc.top;
 if(w<=0||h<=0)return;
 double scale=(std::min)(double(w)/img.width,double(h)/img.height);
 int dw=(std::max)(1,int(img.width*scale)),dh=(std::max)(1,int(img.height*scale));
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=img.width;info.bmiHeader.biHeight=-LONG(img.height);info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
 try{
 SetStretchBltMode(dc,HALFTONE);
 StretchDIBits(dc,rc.left+(w-dw)/2,rc.top+(h-dh)/2,dw,dh,0,0,img.width,img.height,img.pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
 }catch(...){}
}
static LRESULT CALLBACK image_preview_proc_impl(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_PAINT){PAINTSTRUCT ps{};auto dc=BeginPaint(w,&ps);RECT rc{};GetClientRect(w,&rc);FillRect(dc,&rc,GetSysColorBrush(COLOR_WINDOW));if(w==asset_thumbnail_window){TextOutW(dc,4,2,L"Selected asset thumbnail",24);paint_image(dc,rc,asset_browser_thumb);}else{RECT left=rc,right=rc;left.right=rc.right/2-2;right.left=rc.right/2+2;left.top+=22;right.top+=22;TextOutW(dc,4,2,L"Original",8);TextOutW(dc,right.left,2,L"Processed",9);paint_image(dc,left,original_thumb);paint_image(dc,right,processed_thumb);}EndPaint(w,&ps);return 0;}
 return DefWindowProcW(w,m,a,b);
}
static LRESULT CALLBACK image_preview_proc(HWND w,UINT m,WPARAM a,LPARAM b) noexcept {
 try { return image_preview_proc_impl(w,m,a,b); }
 catch(const std::exception& e) {
  OutputDebugStringA("image_preview_proc exception: ");OutputDebugStringA(e.what());OutputDebugStringA("\n");
  try { std::ofstream log(std::filesystem::temp_directory_path()/L"MTBStudioX-startup-error.txt",std::ios::app);log<<"image_preview_proc message="<<m<<" exception="<<e.what()<<"\n"; } catch(...) {}
  if(m==WM_CREATE)return -1;
  PostQuitMessage(1);return 0;
 } catch(...) {
  OutputDebugStringA("image_preview_proc: unknown exception\n");
  try { std::ofstream log(std::filesystem::temp_directory_path()/L"MTBStudioX-startup-error.txt",std::ios::app);log<<"image_preview_proc message="<<m<<" unknown exception\n"; } catch(...) {}
  if(m==WM_CREATE)return -1;
  PostQuitMessage(1);return 0;
 }
}

static HWND resolution_control=nullptr,width_control=nullptr,height_control=nullptr;
static constexpr unsigned sizes[][2]={{1280,720},{1920,1080},{2560,1440},{3840,2160},{7680,4320},{10240,5760},{11520,6480}};
static mtb::Dx12Viewport viewport;
static mtb::sprites::ImagePreview gpu_preview;
static mtb::sprites::ImagePreview timeline_preview; // timeline video and still clips
static std::uint64_t shown_timeline_revision=0;
// Subtitles and dialogue lines drawn on the timeline picture.
static mtb::app::SubtitleOverlay timeline_subtitles;
static mtb::sprites::CharacterPreview character_preview;
static mtb::sprites::Atlas preview_atlas, opponent_atlas;
static bool opponent_loaded=false;
static std::array<mtb::fighting::FighterAnimationClips,2> fighter_clips;
static std::array<bool,2> fighter_clips_ready{};
static mtb::fighting::AnimationConfig fighter_config{};
static mtb::fighting::RosterConfig roster_config{};
static mtb::stage::Background stage_background;
static unsigned stage_layers=0;
static mtb::stage::StageConfig stage_config{};
static std::array<bool,64> stage_slots{};
static mtb::parallax::Position stage_camera{};
static double stage_zoom=1;
static std::array<std::array<mtb::sprites::Atlas,6>,2> roster_atlases;
static std::array<std::array<bool,6>,2> roster_loaded{},roster_attempted{};
static mtb::assets::DecodeQueue<mtb::RgbaImage> roster_queue;
static std::uint64_t roster_generation=1,roster_job_generation=0;
static mtb::scene2d::Scene character_scene;
static std::vector<mtb::sprites::CharacterAnimation> preview_characters;
static bool character_mode=false;
static bool character_playing=true;
static double character_speed=1.0;
static bool character_loop=true;
static unsigned character_facings=1;
static unsigned selected_character_facing=0;
static auto character_tick=std::chrono::steady_clock::now();
static mtb::Dx12ResizePipeline resize_pipeline;
static HWND viewport_window=nullptr;
static bool frame_ok=false;
static mtb::Dx12Device dx12;
static mtb::hybrid::HybridEngine hybrid_engine;
static mtb::app::TimelineAudio timeline_audio(hybrid_engine.audio_mixer()); // destroyed before the mixer
static mtb::audio::WindowsWasapiBackend wasapi_audio_backend;
// --window-self-test (see window_self_test.hpp): timer 90 steps through it.
static bool window_self_test_active=false;
static mtb::app::window_self_test::Runner window_self_test_runner;
static std::uint64_t window_self_test_fighting_start=0;
static bool window_self_test_video=false;
// Where the self-test saves its project; removed again when the app exits.
// Self-test graph: On Start -> Print(2 + 3), On Tick -> Counter -> Print(count).
static bool write_self_test_blueprint(const std::filesystem::path& project){
 namespace nodes=mtb::app::blueprint_nodes;namespace rt=mtb::app::blueprint_runtime;
 mtb::blueprint::GraphDocument g;g.id=1;
 std::uint64_t id=0;
 for(const auto type:{nodes::OnStart,nodes::Integer,nodes::Integer,nodes::Add,nodes::Print,nodes::OnTick,nodes::Counter,nodes::Print,
                      nodes::PlayerPosition,nodes::Print}){
  mtb::blueprint::GraphNode n;n.id=++id;n.type_id=type;
  for(const auto& p:nodes::info(type)->pins)n.pins.push_back({p.id,p.dir,p.type,p.required});
  g.nodes.push_back(std::move(n));
 }
 g.connections={{{1,1},{5,1}},{{2,1},{4,1}},{{3,1},{4,2}},{{4,3},{5,3}},{{6,1},{7,1}},{{7,2},{8,1}},{{7,3},{8,3}},{{8,2},{10,1}},{{9,1},{10,3}}};   // the last prints the player's x from the real stage
 std::error_code error;
 const auto folder=project/rt::folder_name;
 std::filesystem::create_directories(folder,error);
 std::ofstream graph(folder/L"Self-test.mtbbp",std::ios::binary),values(folder/L"Self-test.mtbbp.values",std::ios::binary);
 return mtb::blueprint::save_graph_document(graph,g)&&rt::save_values(values,{{2,2},{3,3}});
}

static std::filesystem::path window_self_test_folder(){
 return std::filesystem::temp_directory_path()/L"MTBStudioX self-test \u00DCn\u00EFcode \u6D4B\u8BD5";
}
static HWND audio_device_control=nullptr;
static HWND audio_event_control=nullptr;
static mtb::EngineServices& engines=hybrid_engine.services();
static mtb::sim_make::EngineRegistry sim_make_engines;
static mtb::sim_make::HybridProjectSession& hybrid_project_session=hybrid_engine.project();
static HWND sim_make_engine_control=nullptr;
// An engine's display name from the registry (the names are plain ASCII), or
// "Unknown engine" for a value the registry does not list.
static std::wstring engine_name(mtb::sim_make::EngineId id){
 const auto* engine=mtb::sim_make::EngineRegistry{}.descriptor(id);
 if(!engine)return L"Unknown engine";
 std::wstring out;
 for(const char* c=engine->display_name;*c;++c)out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*c)));
 return out;
}
static constexpr int engine_count=static_cast<int>(mtb::sim_make::engines.size());
static HWND project_name_control=nullptr;
static std::filesystem::path active_project_file;
// Preserve both the primary and its autosave chain until an explicit save.
static bool recovered_unsaved=false;
static bool confirm_recovery_replacement(HWND owner,const wchar_t* action) {
 if(!recovered_unsaved)return true;
 const auto message=std::wstring(action)+
  L"\n\nThis will discard unsaved changes to the recovered project if it succeeds. "
  L"Choose Cancel to keep working or use Save Project first.";
 return MessageBoxW(owner,message.c_str(),L"Replace recovered project?",
                    MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)==IDOK;
}
static bool load_stage_image(const std::wstring& path,mtb::RgbaImage& image){
 if(!std::filesystem::path(path).is_absolute())return false;
 bool ok=false;
 if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))){
  {Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
   if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))ok=mtb::load_image(factory.Get(),path.c_str(),image);}
  CoUninitialize();
 }
 return ok;
}
// The stage view is the set of preview textures for stage_config. Clearing it
// leaves the stage itself in place.
static void clear_stage_view(){
 if(character_mode&&frame_ok)for(unsigned slot=0;slot<64;++slot)if(stage_slots[slot])character_preview.remove_texture(viewport,dx12,15+slot);
 stage_background={};stage_layers=0;stage_slots={};
}
// Loads every layer not yet shown; returns how many could not be shown.
static unsigned show_stage_view(){
 if(!character_mode||!frame_ok)return 0;
 unsigned failures=0;
 for(unsigned slot=0;slot<64;++slot){
  const auto& entry=stage_config.layers[slot];
  if(entry.path.empty()||stage_slots[slot])continue;
  mtb::RgbaImage image;const auto id=15+slot;
  const bool added=load_stage_image(entry.path,image)&&character_preview.add_texture(viewport,dx12,id,image);
  if(added&&stage_background.add({{id,entry.depth,entry.x,entry.y,entry.visible},id,image.width,image.height})){stage_slots[slot]=true;++stage_layers;}
  else{if(added)character_preview.remove_texture(viewport,dx12,id);++failures;}
 }
 return failures;
}
// The stage panels: what the editor is holding, and what a reopened project got
// back. A layer the preview could not show still keeps its slot and settings.
static void refresh_stage_layers(HWND w){
 const auto list=GetDlgItem(w,270);
 if(!list)return;
 SendMessageW(list,LB_RESETCONTENT,0,0);
 for(unsigned slot=0;slot<64;++slot){
  const auto& layer=stage_config.layers[slot];
  if(layer.path.empty())continue;
  auto text=std::to_wstring(slot+1)+L"  depth "+std::to_wstring(static_cast<int>(layer.depth*100))+
   L"%  x "+std::to_wstring(static_cast<int>(layer.x))+L"  y "+std::to_wstring(static_cast<int>(layer.y))+
   L"  "+(layer.visible?L"visible":L"hidden")+(stage_slots[slot]?L"":L"  (not shown)")+
   L"  "+std::filesystem::path(layer.path).filename().wstring();
  const auto index=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));
  if(index>=0)SendMessageW(list,LB_SETITEMDATA,static_cast<WPARAM>(index),static_cast<LPARAM>(slot+1));
 }
}
static void refresh_stage_objects(HWND w){
 mtb::app::stage_view_window::refresh();
 const auto list=GetDlgItem(w,269);
 if(!list)return;
 SendMessageW(list,LB_RESETCONTENT,0,0);
 if(!hybrid_project_session.open())return;
 const wchar_t* kinds[]={L"Ground",L"Pickup",L"Breakable",L"Platform",L"Door",L"Hazard"};
 for(const auto& object:hybrid_project_session.stage_objects().objects()){
  const auto& box=object.visual.bounds;
  auto text=std::to_wstring(object.visual.id)+L"  "+kinds[static_cast<unsigned>(object.kind)]+
   L"  x "+std::to_wstring(static_cast<int>(box.x))+L"  y "+std::to_wstring(static_cast<int>(box.y))+
   L"  "+std::to_wstring(static_cast<int>(box.width))+L" x "+std::to_wstring(static_cast<int>(box.height));
  const auto index=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));
  if(index>=0)SendMessageW(list,LB_SETITEMDATA,static_cast<WPARAM>(index),static_cast<LPARAM>(object.visual.id));
 }
 const auto check=mtb::app::stage_edit::check_stage(hybrid_project_session.stage_objects(),
      hybrid_project_session.stage_checkpoints(),mtb::stage::StagePlay::player_width,mtb::stage::StagePlay::player_height);
 auto summary=std::to_wstring(hybrid_project_session.stage_objects().objects().size())+L" objects, "+
  std::to_wstring(hybrid_project_session.stage_checkpoints().size())+L" start points. This stage "+
  mtb::app::stage_edit::problem_text(check.problem);
 if(check.id)summary+=L" (object "+std::to_wstring(check.id)+(check.other_id?L" and "+std::to_wstring(check.other_id):L"")+L")";
 SetDlgItemTextW(w,275,(summary+L".").c_str());
 for(const auto& point:hybrid_project_session.stage_checkpoints().snapshot()){
  auto text=std::wstring(point.active?L"start (active) ":L"start ")+std::to_wstring(point.id)+
   L"  x "+std::to_wstring(static_cast<int>(point.x))+L"  y "+std::to_wstring(static_cast<int>(point.y));
  const auto index=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));
  if(index>=0)SendMessageW(list,LB_SETITEMDATA,static_cast<WPARAM>(index),-static_cast<LPARAM>(point.id));
 }
}
using scene2d_bounds_t=mtb::scene2d::Bounds;
// Positive: an object id. Negative: a start point id. Zero: nothing selected.
static LPARAM selected_stage_item(HWND w){
 const auto list=GetDlgItem(w,269);
 const auto index=list?SendMessageW(list,LB_GETCURSEL,0,0):LB_ERR;
 if(index==LB_ERR)return 0;
 const auto data=SendMessageW(list,LB_GETITEMDATA,static_cast<WPARAM>(index),0);
 return data==LB_ERR?0:data;
}
static void refresh_object_detail_label(HWND w){
 const auto selected=SendDlgItemMessageW(w,261,CB_GETCURSEL,0,0);
 const wchar_t* label=selected>=0&&selected<=static_cast<int>(mtb::stage::ObjectKind::Hazard)
  ?mtb::app::stage_edit::detail_label(static_cast<mtb::stage::ObjectKind>(selected)):nullptr;
 const bool lift=selected==static_cast<int>(mtb::stage::ObjectKind::Platform);
 SetDlgItemTextW(w,274,lift?L"Lift speed, then where it goes (x, y)":label?label:L"This kind has no extra setting");
 EnableWindow(GetDlgItem(w,273),label!=nullptr);
 EnableWindow(GetDlgItem(w,291),lift);EnableWindow(GetDlgItem(w,292),lift);
}
// Reads the object fields, reporting what is wrong rather than failing quietly.
static mtb::app::stage_edit::LiftPath lift_path_field{};
// Undo and redo for stage objects and start points in the open project.
static mtb::app::stage_edit::EditHistory stage_history;
static mtb::app::stage_edit::StageSnapshot capture_stage(){
 return {hybrid_project_session.stage_objects(),hybrid_project_session.stage_checkpoints()};
}
// Selects the list row carrying this item (object id, or negative start point id).
static void select_stage_item(HWND w,LPARAM item){
 const auto list=GetDlgItem(w,269);
 if(!list||!item)return;
 const auto count=SendMessageW(list,LB_GETCOUNT,0,0);
 for(LRESULT i=0;i<count;++i)
  if(SendMessageW(list,LB_GETITEMDATA,static_cast<WPARAM>(i),0)==item){
   SendMessageW(list,LB_SETCURSEL,static_cast<WPARAM>(i),0);
   SendMessageW(w,WM_COMMAND,MAKEWPARAM(269,LBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
   return;
  }
}
static void refresh_stage_history_buttons(HWND w){
 EnableWindow(GetDlgItem(w,293),stage_history.can_undo());
 EnableWindow(GetDlgItem(w,294),stage_history.can_redo());
}
// Grid step for nudging and snapping; 1 when the field is empty or invalid.
static unsigned stage_grid_step(HWND w){
 BOOL ok=FALSE;const unsigned step=GetDlgItemInt(w,301,&ok,FALSE);
 return ok&&step>=1&&step<=1000?step:1;
}
static bool lift_path_given=false;
static bool read_stage_object_fields(HWND w,mtb::stage::ObjectKind& kind,scene2d_bounds_t& bounds,unsigned& detail){
 BOOL x_ok=FALSE,y_ok=FALSE,w_ok=FALSE,h_ok=FALSE,detail_ok=FALSE;
 const int x=static_cast<int>(GetDlgItemInt(w,262,&x_ok,TRUE)),y=static_cast<int>(GetDlgItemInt(w,263,&y_ok,TRUE));
 const unsigned width=GetDlgItemInt(w,264,&w_ok,FALSE),height=GetDlgItemInt(w,265,&h_ok,FALSE);
 const unsigned field=GetDlgItemInt(w,273,&detail_ok,FALSE);
 const auto selected=SendDlgItemMessageW(w,261,CB_GETCURSEL,0,0);
 if(selected<0||selected>static_cast<int>(mtb::stage::ObjectKind::Hazard))return false;
 if(!x_ok||!y_ok||x<-100000||x>100000||y<-100000||y>100000){
  MessageBoxW(w,L"Enter a position in stage units.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return false;
 }
 if(!w_ok||!h_ok||!width||!height||width>100000||height>100000){
  MessageBoxW(w,L"Enter a width and height above zero.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return false;
 }
 kind=static_cast<mtb::stage::ObjectKind>(selected);
 bounds={double(x),double(y),double(width),double(height)};
 detail=detail_ok?field:mtb::app::stage_edit::default_detail(kind);
 lift_path_given=false;
 if(kind==mtb::stage::ObjectKind::Platform&&detail){
  BOOL ex_ok=FALSE,ey_ok=FALSE;
  const int ex=static_cast<int>(GetDlgItemInt(w,291,&ex_ok,TRUE)),ey=static_cast<int>(GetDlgItemInt(w,292,&ey_ok,TRUE));
  if(!ex_ok||!ey_ok||ex<-100000||ex>100000||ey<-100000||ey>100000||(ex==x&&ey==y)){
   MessageBoxW(w,L"A lift needs the place it travels to: enter an x and y different from where it starts, or set its speed to 0.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return false;
  }
  lift_path_field={double(ex),double(ey)};lift_path_given=true;
 }
 if(!detail&&kind==mtb::stage::ObjectKind::Destructible){
  MessageBoxW(w,L"A breakable needs a strength above zero.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return false;
 }
 return true;
}
// Says why a checked stage edit was refused (the stage is unchanged); true when it was kept.
static bool stage_edit_kept(HWND w,mtb::app::stage_edit::PlaceRefusal why){
 if(why==mtb::app::stage_edit::PlaceRefusal::None)return true;
 const std::wstring text=std::wstring(L"Not changed: ")+mtb::app::stage_edit::place_refusal_text(why)+L".";
 // No modal box in the self-test: its message loop would run the same step
 // again from the timer, nesting without end.
 if(window_self_test_active){window_self_test_runner.note(mtb::text::wide_to_utf8(text));return false;}
 MessageBoxW(w,text.c_str(),L"Stage objects",MB_OK|MB_ICONINFORMATION);
 return false;
}
static void reset_stage_document(){stage_history.clear();clear_stage_view();stage_config={};stage_camera={};stage_zoom=1;}
// Replaces the editor stage with the one in the project that has just loaded.
static bool adopt_project_stage(){
 reset_stage_document();
 const bool resolved=mtb::stage::read_project_stage(hybrid_project_session,active_project_file,stage_config);
 stage_camera={stage_config.camera_x,stage_config.camera_y};stage_zoom=stage_config.zoom;
 return show_stage_view()==0&&resolved;
}
// Copies the editor stage into the project before it is written beside project_file.
static bool sync_project_stage(const std::filesystem::path& project_file){
 return mtb::stage::store_editor_stage(stage_config,stage_camera.x,stage_camera.y,stage_zoom,project_file,hybrid_project_session);
}
// Replacing a file in place, with the write reaching the disk before the old
// file goes.

// The window's dark finish. Brushes are made once and live as long as the
// window; buttons are drawn here because a classic button draws itself grey.
namespace app_theme {
inline COLORREF rgb(const mtb::app::theme::Colour& c){return RGB(c.r,c.g,c.b);}
inline HBRUSH brush(const mtb::app::theme::Colour& c){
 static std::vector<std::pair<COLORREF,HBRUSH>> made;
 const auto colour=rgb(c);
 for(const auto& item:made)if(item.first==colour)return item.second;
 HBRUSH created=CreateSolidBrush(colour);
 if(created)made.push_back({colour,created});
 return created;
}
// Gives every push button its own drawing, leaving checkboxes to Windows so
// they keep toggling themselves.
inline void own_buttons(const std::vector<HWND>& buttons){
 for(HWND button:buttons){
  const auto style=GetWindowLongPtrW(button,GWL_STYLE);
  const auto type=style&BS_TYPEMASK;
  if(type!=BS_PUSHBUTTON&&type!=BS_DEFPUSHBUTTON)continue;
  SetWindowLongPtrW(button,GWL_STYLE,(style&~BS_TYPEMASK)|BS_OWNERDRAW);
 }
}
inline void draw_button(const DRAWITEMSTRUCT& item){
 using namespace mtb::app::theme;
 const bool enabled=(item.itemState&ODS_DISABLED)==0;
 const auto colours=button_colours(enabled,(item.itemState&ODS_SELECTED)!=0,
                                   false,(item.itemState&ODS_FOCUS)!=0);
 RECT rc=item.rcItem;
 if(HBRUSH face=brush(colours.face))FillRect(item.hDC,&rc,face);
 if(HBRUSH edge=brush(colours.border))FrameRect(item.hDC,&rc,edge);
 wchar_t label[256]{};
 GetWindowTextW(item.hwndItem,label,255);
 SetBkMode(item.hDC,TRANSPARENT);
 SetTextColor(item.hDC,rgb(colours.label));
 DrawTextW(item.hDC,label,-1,&rc,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
}
// Windows 10 and later paint the title bar dark when asked; older ones ignore it.
inline void dark_title_bar(HWND window){
 if(HMODULE dwm=LoadLibraryW(L"dwmapi.dll")){
  using SetAttribute=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
  if(auto set=reinterpret_cast<SetAttribute>(GetProcAddress(dwm,"DwmSetWindowAttribute"))){
   const BOOL on=TRUE;
   if(FAILED(set(window,20,&on,sizeof(on))))set(window,19,&on,sizeof(on)); // older builds
  }
  FreeLibrary(dwm);
 }
}
}

static bool replace_file(const std::filesystem::path& temporary,const std::filesystem::path& target){
 return MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
}
static bool restore_project_image_preview(){
 if(active_project_file.empty()||!hybrid_project_session.open())return false;
 MEMORYSTATUSEX memory{};memory.dwLength=sizeof(memory);
 if(!GlobalMemoryStatusEx(&memory))return false;
 const auto hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(FAILED(hr)&&hr!=RPC_E_CHANGED_MODE)return false;
 bool restored=false;
 {
  Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
  if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))){
   for(const auto& asset:hybrid_project_session.assets().records()){
    if(asset.state!=mtb::sim_make::AssetState::Imported||asset.kind!=mtb::sim_make::AssetKind::Background)continue;
    const auto path=active_project_file.parent_path()/mtb::utf8_path(asset.relative_source);
    auto ext=path.extension().wstring();
    std::transform(ext.begin(),ext.end(),ext.begin(),[](wchar_t c){return c>=L'A'&&c<=L'Z'?c+32:c;});
    if(ext!=L".png"&&ext!=L".jpg"&&ext!=L".jpeg"&&ext!=L".bmp"&&ext!=L".tif"&&ext!=L".tiff")continue;
    mtb::RgbaImage decoded;
    if(!mtb::load_image_bounded(factory.Get(),path.c_str(),memory.ullAvailPhys,imported_image.pixels.size()+resized_image.pixels.size(),decoded))continue;
    imported_image=std::move(decoded);resized_image={};processed_thumb={};make_thumb(imported_image,original_thumb);
    restored=true;break;
   }
  }
 }
 if(SUCCEEDED(hr))CoUninitialize();
 if(restored&&image_preview)InvalidateRect(image_preview,nullptr,TRUE);
 return restored;
}

#include <string>
#include <chrono>
#include "../Core/frame_history.hpp"
static mtb::FrameHistory history;
static HWND graph_window=nullptr;
static LRESULT CALLBACK graph_proc_impl(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_PAINT){PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);RECT rc{};GetClientRect(w,&rc);FillRect(dc,&rc,GetSysColorBrush(COLOR_WINDOW));
 auto st=history.stats();if(st.count>1&&st.max_ms>0){double scale=st.max_ms>16.67?st.max_ms:16.67;HPEN pen=CreatePen(PS_SOLID,1,RGB(40,120,200));if(pen){auto old=SelectObject(dc,pen);for(std::size_t i=0;i<st.count;++i){int x=int(i*double(rc.right-1)/(st.count-1));int y=rc.bottom-1-int(history.at(i)/scale*(rc.bottom-1));if(i==0)MoveToEx(dc,x,y,nullptr);else LineTo(dc,x,y);}SelectObject(dc,old);DeleteObject(pen);}}
 EndPaint(w,&ps);return 0;}return DefWindowProcW(w,m,a,b);
}
static LRESULT CALLBACK graph_proc(HWND w,UINT m,WPARAM a,LPARAM b) noexcept {
 try { return graph_proc_impl(w,m,a,b); }
 catch(const std::exception& e) {
  OutputDebugStringA("graph_proc exception: ");OutputDebugStringA(e.what());OutputDebugStringA("\n");
  try { std::ofstream log(std::filesystem::temp_directory_path()/L"MTBStudioX-startup-error.txt",std::ios::app);log<<"graph_proc message="<<m<<" exception="<<e.what()<<"\n"; } catch(...) {}
  if(m==WM_CREATE)return -1;
  PostQuitMessage(1);return 0;
 } catch(...) {
  OutputDebugStringA("graph_proc: unknown exception\n");
  try { std::ofstream log(std::filesystem::temp_directory_path()/L"MTBStudioX-startup-error.txt",std::ios::app);log<<"graph_proc message="<<m<<" unknown exception\n"; } catch(...) {}
  if(m==WM_CREATE)return -1;
  PostQuitMessage(1);return 0;
 }
}

#include <psapi.h>
#include "../Core/cpu_monitor.hpp"
static mtb::CpuMonitor cpu_monitor;
static bool monitoring=true;
static double sample_seconds=1.0;
static HWND interval_control=nullptr;
static unsigned frames=0;
static auto sample_start=std::chrono::steady_clock::now();
static double fps=0,frame_ms=0;
// The one graphics quality governor, with the ray tracing policy and MTB LSR
// Pro behind it (Core/mtb_graphics_quality_session.hpp). It is updated exactly
// once per presented preview frame from graphics_quality_tick().
#include "../Core/dx12_adapter_facts.hpp"
#include "../Core/mtb_fidelityfx_upscaler.hpp"
#include "../Core/dx12_hdr_output_probe.hpp"
static mtb::graphics::GraphicsQualitySession graphics_quality;
#include "../Core/dx12_preview_output.hpp"
static mtb::hdr::PreviewOutput preview_output;
static bool hdr_opt_in=false;
static constexpr UINT hdr_menu_item=7101,ray_menu_item=7102;
static bool ray_shadows_requested=false;

// Read the actual linear reconstruction, before PQ encoding. Check a
// sprite interior and a background sample without assuming GPU timings.
static bool temporal_pixel_check(mtb::Dx12Device& device, ID3D12Resource* source){
 if(!source)return false;
 const auto desc=source->GetDesc();
 if(desc.Width!=96||desc.Height!=64||desc.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT)return false;
 auto* d=device.device();
 D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 bytes=0;
 d->GetCopyableFootprints(&desc,0,1,0,&fp,nullptr,nullptr,&bytes);
 D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_READBACK;
 D3D12_RESOURCE_DESC rd{};rd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;rd.Width=bytes;
 rd.Height=rd.DepthOrArraySize=rd.MipLevels=rd.SampleDesc.Count=1;rd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 Microsoft::WRL::ComPtr<ID3D12Resource> result;
 Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
 Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> list;
 mtb::Dx12Fence fence;
 if(!fence.start(device)||FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&rd,
     D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&result)))||
    FAILED(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)))||
    FAILED(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list))))return false;
 D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
 barrier.Transition={source,0,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE};
 list->ResourceBarrier(1,&barrier);
 D3D12_TEXTURE_COPY_LOCATION from{},to{};
 from.pResource=source;from.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
 to.pResource=result.Get();to.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;to.PlacedFootprint=fp;
 list->CopyTextureRegion(&to,0,0,0,&from,nullptr);
 std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
 list->ResourceBarrier(1,&barrier);
 if(FAILED(list->Close()))return false;
 ID3D12CommandList* commands[]={list.Get()};device.queue()->ExecuteCommandLists(1,commands);
 if(!fence.wait_idle(device))return false;
 void* raw=nullptr;D3D12_RANGE read{0,SIZE_T(bytes)};
 if(FAILED(result->Map(0,&read,&raw)))return false;
 auto red=[&](UINT x,UINT y){
  std::uint16_t half=0;
  std::memcpy(&half,static_cast<const unsigned char*>(raw)+fp.Offset+y*fp.Footprint.RowPitch+x*8,2);
  return half;
 };
 // Positive IEEE binary16 is monotonic. Red near 1 inside, below 1/16 outside.
 auto inside=red(24,20),outside=red(80,52);
 D3D12_RANGE none{};result->Unmap(0,&none);
 return inside>=0x3a00&&inside<=0x3d00&&outside<0x2c00;
}
// Window self-test only. Run a moving, half-resolution quad on WARP without
// changing the user's display colour space or touching the project.
static bool temporal_preview_self_test(){
 mtb::Dx12Device warp;
 if(!warp.start_warp())return false;
 HWND window=CreateWindowW(L"STATIC",L"Temporal check",WS_POPUP,0,0,96,64,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 if(!window)return false;
 mtb::Dx12Viewport view;
 mtb::sprites::CharacterPreview preview;
 mtb::stage::Background background;
 mtb::scene2d::Scene scene;
 mtb::RgbaImage tex{1,1,{255,120,40,255}};
 bool ok=view.start(warp,window,96,64,DXGI_FORMAT_R10G10B10A2_UNORM)&&
  preview.start_hdr(warp,96,64,{200.f,200.f,1000.f,.75f},4)&&preview.add_texture(view,warp,1,tex)&&
  preview.set_render_scale(.5f);
 for(unsigned i=0;ok&&i<4;++i){
  const std::vector<mtb::sprites::RenderSprite> overlay{{{1,{10.+i,8,32,32},{0,0,1,1,1,0}},1,0,0,1,1}};
  ok=preview.stage_frame(view,warp,background,{0,0},1.,scene,{},{},96,64,false,overlay)&&
     preview.temporal_active()&&preview.render_width()==48&&preview.render_height()==32;
 }
 if(ok)ok=temporal_pixel_check(warp,preview.resolved_after_fence());
 if(ok){
  // Retain the previous 48x32 target and sprite cache across a fresh, smaller chain.
  view.stop();
  const std::vector<mtb::sprites::RenderSprite> overlay{{{1,{1,1,16,16},{0,0,1,1,1,0}},1,0,0,1,1}};
  ok=view.start(warp,window,32,24,DXGI_FORMAT_R10G10B10A2_UNORM)&&!view.last_signal()&&
     preview.stage_frame(view,warp,background,{0,0},1.,scene,{},{},32,24,false,overlay)&&
     preview.temporal_active()&&preview.render_width()==16&&preview.render_height()==12&&
     view.last_signal()>=2&&view.last_signal()==view.completed_signal();
 }
 if(view.frame_ready()||!warp.active())preview.reset_after_fence();
 view.stop();DestroyWindow(window);return ok;
}
static ID3D12Device* graphics_quality_device=nullptr;
static std::uint64_t graphics_quality_frame=0;
// Latest measurements from refresh_status(), reused for every frame until the
// next sample (sampling the CPU monitor per frame would reset its interval).
static double graphics_cpu_pct=-1,graphics_p99_ms=0;
static mtb::settings::Capabilities hardware;
static HWND status_label=nullptr;
#include <fstream>
#include <vector>
#include <iterator>
#include <filesystem>
#include <shlobj.h>
static std::filesystem::path config_path(){
 PWSTR raw=nullptr;
 if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)))return {};
 std::filesystem::path p(raw);CoTaskMemFree(raw);return p/L"MTBStudioX"/L"WindowsNext"/L"settings.txt";
}
// Compiled Blueprints are the project's own native code, so playing a project
// that has some asks first. The answer covers exactly these files in exactly
// this project folder; opening a project never asks and never loads anything.
static std::function<bool(const std::string&)> compiled_blueprint_permission(HWND w){
 namespace trust=mtb::app::native_trust;
 if(active_project_file.empty())return {};
 static trust::Store store([]()->std::filesystem::path{
  wchar_t* raw=nullptr;std::filesystem::path folder;
  if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)))folder=std::filesystem::path(raw)/L"MTBStudioX Pro"/L"approved compiled Blueprints.txt";
  CoTaskMemFree(raw);return folder;}());
 static std::set<std::string> declined;   // not asked again until the app restarts
 const auto project=active_project_file.parent_path();
 const auto found=mtb::app::blueprint_runtime::compiled_digests(project);
 if(found.empty())return {};
 std::vector<std::string> ask;
 for(const auto& d:found)if(!store.approved(project,d)&&!declined.count(d+mtb::path_utf8(project)))ask.push_back(d);
 if(!ask.empty()&&!window_self_test_active){
  const auto text=L"This project contains "+std::to_wstring(ask.size())+(ask.size()==1?L" compiled Blueprint":L" compiled Blueprints")+
   L" that you have not approved on this PC.\n\n"+project.wstring()+
   L"\n\nCompiled Blueprints are programs. They can do anything on this PC that you can. Choose Yes only if you built them or trust whoever did."
   L"\n\nUse them? If you choose No, the stage still plays, with the same Blueprints run by the app itself.";
  if(MessageBoxW(w,text.c_str(),L"Compiled Blueprints",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES)(void)store.approve(project,ask);
  else for(const auto& d:ask)declined.insert(d+mtb::path_utf8(project));
 }
 return [project](const std::string& digest){return store.approved(project,digest);};
}
// The panel manager: which of the window's panels are shown. Each panel is a
// band of the window for now; hiding one closes its gap.
static mtb::character::CharacterModel character_model; // the builder edits this
// Long audio and video imports run on their own thread; the window polls them.
static mtb::app::ImportJob media_import;
static mtb::app::LongAudioMode media_import_mode=mtb::app::LongAudioMode::AppendRecording;
static std::filesystem::path open_without_dialog; // a project the Open handler should load directly
// Like open_without_dialog, for Save Project (used by --window-self-test).
static std::filesystem::path save_without_dialog;
// Likewise for Add video to timeline.
static std::filesystem::path video_without_dialog;
static std::filesystem::path character_folder;         // where it is saved
static constexpr int window_full_height=3980;
// The sixteen animation range fields. They used 160-175, which Save project,
// Load project, Recover autosave and both audio dropdowns also use.
static constexpr int animation_field_base=320; // IDs 320-335 for both teams, clear of stage controls 297-302.
static mtb::app::PanelLayout panel_layout;
static const auto panel_sections=mtb::app::window_sections();
static std::filesystem::path panel_layout_path(){
 const auto p=config_path();
 return p.empty()?std::filesystem::path{}:p.parent_path()/L"panels.cfg";
}
// Every control as the window first laid it out, so panels can be taken out and
// put back without the window forgetting where anything belongs.
struct ChildPlacement { HWND window=nullptr;int x=0,y=0,width=0,height=0; };
static std::vector<ChildPlacement> window_children;
static void snapshot_children(HWND w){
 window_children.clear();
 EnumChildWindows(w,[](HWND child,LPARAM state)->BOOL{
  auto* list=reinterpret_cast<std::vector<ChildPlacement>*>(state);
  RECT rc{};
  if(!GetWindowRect(child,&rc))return TRUE;
  POINT corner{rc.left,rc.top};
  if(!ScreenToClient(GetParent(child),&corner))return TRUE;
  list->push_back({child,corner.x,corner.y,rc.right-rc.left,rc.bottom-rc.top});
  return TRUE;
 },reinterpret_cast<LPARAM>(&window_children));
}
// ---- Studio layout (owner's GUI concepts): workspace list | page | inspector ----
static bool studio_mode=false;                   // View > Studio layout; off by default until the owner's designs are confirmed
static mtb::app::studio::Page studio_page{};     // Dashboard first
static int studio_scroll=0;
static std::vector<HWND> studio_nav,studio_tiles;
static HWND studio_brand=nullptr,studio_workspace_label=nullptr,studio_inspector_label=nullptr,studio_inspector=nullptr;
static constexpr int studio_nav_base=4000,studio_tile_base=4100,studio_inspector_id=4200;
static bool is_studio_static(HWND h){return h&&(h==studio_brand||h==studio_workspace_label||h==studio_inspector_label||h==studio_inspector);}
static std::wstring studio_inspector_text();     // defined once the project state is known
static void apply_studio_layout(HWND w){
 namespace studio=mtb::app::studio;
 RECT rc{};GetClientRect(w,&rc);
 const auto f=studio::frame(rc.right,rc.bottom);
 const int height=studio::content_height(studio_page,panel_sections,f);
 studio_scroll=(std::max)(0,(std::min)(studio_scroll,(std::max)(0,height-static_cast<int>(rc.bottom))));
 HDWP batch=BeginDeferWindowPos(static_cast<int>(window_children.size()+studio_nav.size()+studio_tiles.size()+4));
 auto put=[&](HWND h,bool shown,int x,int y,int width,int height_){
  if(!h||!IsWindow(h))return;
  if(batch)batch=DeferWindowPos(batch,h,nullptr,x,y,width,height_,SWP_NOZORDER|SWP_NOACTIVATE|(shown?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
  else SetWindowPos(h,nullptr,x,y,width,height_,SWP_NOZORDER|SWP_NOACTIVATE|(shown?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
 };
 for(const auto& child:window_children){
  const auto* section=studio::section_of(panel_sections,child.y);
  const auto at=studio::place(child.x,child.y,section,studio_page,f,studio_scroll);
  put(child.window,at.visible,at.x,at.y,child.width,child.height);
 }
 put(studio_brand,true,16,12,f.nav.width-24,28);
 put(studio_workspace_label,true,16,36,f.nav.width-24,18);
 for(std::size_t i=0;i<studio_nav.size();++i){const auto r=studio::nav_item(i);put(studio_nav[i],true,r.x,r.y,r.width,r.height);}
 for(std::size_t i=0;i<studio_tiles.size();++i){const auto r=studio::tile(f,i,studio_scroll);put(studio_tiles[i],studio_page.dashboard,r.x,r.y,r.width,r.height);}
 const bool inspector=f.inspector.width>0;
 put(studio_inspector_label,inspector,f.inspector.x+16,16,f.inspector.width-32,20);
 put(studio_inspector,inspector,f.inspector.x+16,44,f.inspector.width-32,(std::max)(0,f.inspector.height-60));
 if(batch)EndDeferWindowPos(batch);
 SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS,0,height,static_cast<UINT>((std::max)(0L,rc.bottom)),studio_scroll,0};
 SetScrollInfo(w,SB_VERT,&si,TRUE);
 if(studio_inspector)SetWindowTextW(studio_inspector,studio_inspector_text().c_str());
 for(HWND nav:studio_nav)InvalidateRect(nav,nullptr,FALSE);
 InvalidateRect(w,nullptr,TRUE);
}
static void refresh_menu(HWND w);
static void show_studio_page(HWND w,const mtb::app::studio::Page& page){
 studio_page=page;studio_scroll=0;apply_studio_layout(w);refresh_menu(w);
}
// Shows the panels the manager has on, and closes the gaps left by the rest.
static void apply_panel_layout(HWND w,int scroll_y){
 if(studio_mode){apply_studio_layout(w);return;}
 for(HWND h:studio_nav)ShowWindow(h,SW_HIDE);
 for(HWND h:studio_tiles)ShowWindow(h,SW_HIDE);
 for(HWND h:{studio_brand,studio_workspace_label,studio_inspector_label,studio_inspector})if(h)ShowWindow(h,SW_HIDE);
 const auto placements=mtb::app::place_sections(panel_layout,panel_sections);
 for(const auto& child:window_children){
  if(!IsWindow(child.window))continue;
  const auto* section=mtb::app::section_for(placements,child.y);
  const bool shown=!section||section->visible;
  ShowWindow(child.window,shown?SW_SHOWNA:SW_HIDE);
  if(shown)SetWindowPos(child.window,nullptr,child.x,child.y+(section?section->offset:0)-scroll_y,
                        child.width,child.height,SWP_NOZORDER|SWP_NOACTIVATE);
 }
 RECT rc{};GetClientRect(w,&rc);
 const int height=mtb::app::placed_height(placements,window_full_height);
 SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE,0,height,static_cast<UINT>((std::max)(0L,rc.bottom)),0,0};
 SetScrollInfo(w,SB_VERT,&si,TRUE);
 InvalidateRect(w,nullptr,TRUE);
}
static void save_panel_layout(){
 const auto path=panel_layout_path();
 if(path.empty())return;
 mtb::app::save_atomically(path,[](const std::filesystem::path& temporary){
  std::ofstream out(temporary);
  const bool written=panel_layout.save(out);out.close();
  return written&&bool(out);
 },replace_file);
}
// The screens as Windows reports them, so a panel remembered on a monitor that
// has gone comes back onto one that is here.
static std::vector<mtb::app::Screen> current_screens(){
 std::vector<mtb::app::Screen> screens;
 EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR monitor,HDC,LPRECT,LPARAM state)->BOOL{
  MONITORINFO info{};info.cbSize=sizeof(info);
  if(!GetMonitorInfoW(monitor,&info))return TRUE;
  const auto& work=info.rcWork;
  reinterpret_cast<std::vector<mtb::app::Screen>*>(state)->push_back(
   {{work.left,work.top,work.right-work.left,work.bottom-work.top},(info.dwFlags&MONITORINFOF_PRIMARY)!=0});
  return TRUE;
 },reinterpret_cast<LPARAM>(&screens));
 return screens;
}
static void load_panel_layout(){
 const auto path=panel_layout_path();
 if(path.empty())return;
 std::ifstream in(path);
 if(in)mtb::app::PanelLayout::load(in,panel_layout);
 panel_layout.fit_to_screens(current_screens());
}

// The View menu is the panel manager: every panel, whether it is on, and the
// three arrangements. Panels that have no controls in the window yet are listed
// but cannot be chosen.
static constexpr UINT panel_menu_base=400;
static constexpr UINT panel_menu_show_all=panel_menu_base+mtb::app::panel_count;
static constexpr UINT panel_menu_hide_all=panel_menu_show_all+1;
static constexpr UINT panel_menu_standard=panel_menu_show_all+2;
static constexpr UINT panel_menu_studio=panel_menu_show_all+3;
static bool panel_has_section(mtb::app::PanelId id){
 for(const auto& section:panel_sections)if(section.id==id)return true;
 return false;
}
static void build_menu(HWND w){
 HMENU bar=CreateMenu(),view=CreatePopupMenu();
 if(!bar||!view){if(bar)DestroyMenu(bar);if(view)DestroyMenu(view);return;}
 for(unsigned i=0;i<mtb::app::panel_count;++i){
  const auto id=static_cast<mtb::app::PanelId>(i);
  std::wstring label=mtb::app::panel_title(id);
  if(!panel_has_section(id))label+=L"  (no panel yet)";
  AppendMenuW(view,MF_STRING|(panel_has_section(id)?0u:MF_GRAYED),panel_menu_base+i,label.c_str());
 }
 AppendMenuW(view,MF_SEPARATOR,0,nullptr);
 AppendMenuW(view,MF_STRING,panel_menu_show_all,L"Show all panels");
 AppendMenuW(view,MF_STRING,panel_menu_hide_all,L"Hide all panels");
 AppendMenuW(view,MF_STRING,panel_menu_standard,L"Default layout");
 AppendMenuW(view,MF_SEPARATOR,0,nullptr);
 AppendMenuW(view,MF_STRING,panel_menu_studio,L"Studio layout (workspace, page, inspector)");
 AppendMenuW(view,MF_SEPARATOR,0,nullptr);
 AppendMenuW(view,MF_STRING|(hdr_opt_in?MF_CHECKED:MF_UNCHECKED),hdr_menu_item,L"HDR10 character and stage preview");
 AppendMenuW(view,MF_STRING|(ray_shadows_requested?MF_CHECKED:MF_UNCHECKED),ray_menu_item,L"DXR layer shadows (HDR, rectangular proxies)");
 AppendMenuW(bar,MF_POPUP,reinterpret_cast<UINT_PTR>(view),L"&View");
 if(!SetMenu(w,bar))DestroyMenu(bar);
}
static void refresh_menu(HWND w){
 HMENU bar=GetMenu(w);
 if(!bar)return;
 for(unsigned i=0;i<mtb::app::panel_count;++i){
  const auto id=static_cast<mtb::app::PanelId>(i);
  const bool checked=studio_mode?(!studio_page.dashboard&&studio_page.panel==id):panel_layout.visible(id);
  CheckMenuItem(bar,panel_menu_base+i,MF_BYCOMMAND|(checked?MF_CHECKED:MF_UNCHECKED));
 }
 CheckMenuItem(bar,panel_menu_studio,MF_BYCOMMAND|(studio_mode?MF_CHECKED:MF_UNCHECKED));
 DrawMenuBar(w);
}
static void record_resize(unsigned w,unsigned h,mtb::settings::Compute actual,double ms,bool ok){
 try{
 auto p=config_path();if(p.empty())return;
 std::filesystem::create_directories(p.parent_path());p=p.parent_path()/L"image_performance.csv";
 // Bound the log to approximately 1 MiB; rotate rather than grow indefinitely.
 if(std::filesystem::exists(p)&&std::filesystem::file_size(p)>1024*1024){
 auto old=p;old+=L".old";if(!MoveFileExW(p.c_str(),old.c_str(),MOVEFILE_REPLACE_EXISTING))return;
 }
 bool header=!std::filesystem::exists(p)||std::filesystem::file_size(p)==0;
 std::ofstream out(p,std::ios::app);out.imbue(std::locale::classic());
 if(header)out<<"width,height,provider,elapsed_ms,success\n";
 out<<w<<','<<h<<','<<(actual==mtb::settings::Compute::GPU?"GPU":actual==mtb::settings::Compute::CPU?"CPU":actual==mtb::settings::Compute::NPU?"NPU":"unknown")<<','<<ms<<','<<ok<<'\n';
 }catch(...){}
}

static bool start_resize_pipeline(){
 try{
 std::vector<wchar_t> name(32768);
 DWORD n=GetModuleFileNameW(nullptr,name.data(),static_cast<DWORD>(name.size()));
 if(!n||n>=name.size())return false;
 auto p=std::filesystem::path(std::wstring(name.data(),n)).parent_path()/L"resize_rgba.cso";
 std::ifstream in(p,std::ios::binary);
 if(!in)return false;
 std::vector<char> bytes((std::istreambuf_iterator<char>(in)),{});
 return resize_pipeline.start(dx12.device(),bytes.data(),bytes.size());
 }catch(...){return false;}
}
static mtb::settings::Preferences preferences;
static HWND controls[4]{};
static mtb::app::AvDriftMonitor av_drift;
static std::wstring widen_utf8(const std::string& value){
 if(value.empty())return {};
 const int n=MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),nullptr,0);
 std::wstring out(n>0?size_t(n):0,L'\0');
 if(n>0)MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),out.data(),n);
 return out;
}
static std::wstring describe_hardware(const mtb::system::SystemInfo& i){
 using namespace mtb::system;
 std::wstring line=L"Hardware: "+(i.cpu_name.empty()?std::wstring(L"CPU"):widen_utf8(i.cpu_name));
 line+=L" ("+(i.physical_cores?std::to_wstring(i.physical_cores)+L" cores / ":std::wstring())+std::to_wstring(i.logical_cores)+L" threads";
 if(i.avx512)line+=L", AVX-512";else if(i.avx2)line+=L", AVX2";
 line+=L") | RAM "+widen_utf8(format_bytes(i.total_ram));
 const auto gpu=std::find_if(i.gpus.begin(),i.gpus.end(),[](const GpuInfo& g){return !g.software;});
 if(gpu!=i.gpus.end()){
  line+=L" | GPU: "+widen_utf8(gpu->name)+L", "+widen_utf8(format_bytes(gpu->dedicated_vram))+L" VRAM";
  if(gpu->dx12)line+=L", DX12 "+widen_utf8(gpu->feature_level);
 }else line+=software_dx12_only(i)?L" | GPU: none (DX12 in software only)":L" | GPU: none";
 line+=L" | NPU: ";
 if(i.npu==Detection::Detected)line+=L"detected"+(i.npus.empty()?std::wstring():L" ("+widen_utf8(i.npus.front().name)+L")");
 else line+=std::wstring(i.npu==Detection::NotDetected?L"not detected":L"unknown")+(i.npu_note.empty()?std::wstring():L" - "+widen_utf8(i.npu_note));
 return line;
}
// Applies the background detection once it has finished.
static void collect_hardware(){
 if(hardware_ready||!hardware_detection.valid()||
    hardware_detection.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
 try{system_info=hardware_detection.get();}catch(...){system_info={};}
 hardware_ready=true;
 hardware.npu=system_info.npu==mtb::system::Detection::Detected;   // never assumed
 npu_status=hardware.npu?mtb::NpuStatus::Detected:
  system_info.npu==mtb::system::Detection::NotDetected?mtb::NpuStatus::NotDetected:mtb::NpuStatus::Unknown;
 hardware_line=describe_hardware(system_info);
}
static void refresh_status(){
 using namespace mtb::settings;
 collect_hardware();
 if(!monitoring){
  graphics_cpu_pct=-1;graphics_p99_ms=0;
  if(status_label)SetWindowTextW(status_label,(std::wstring(L"Performance monitoring disabled")+(hardware_line.empty()?L"":L"\n")+hardware_line).c_str());
  return;
 }
 std::wstring text=L"Requested: ";
 switch(preferences.graphics){case Graphics::DirectX12:text+=L"DX12";break;case Graphics::Vulkan:text+=L"Vulkan";break;case Graphics::OpenGL:text+=L"OpenGL";break;}
 text+=dx12.active()?L" | Active: DX12":L" | Active: none";
 text+=L" | Compute: ";
 switch(resolve(preferences.compute,hardware)){case Compute::CPU:text+=L"CPU";break;case Compute::GPU:text+=L"GPU detected";break;case Compute::NPU:text+=L"NPU detected";break;default:text+=L"Unavailable";break;}
 text+=frame_ok?L" | DX12 preview presented":dx12.active()?L" | DX12 device only":L" | No active graphics device";
 if(frame_ok){text+=L" | FPS: "+std::to_wstring(static_cast<int>(fps))+L" | Frame ms: "+std::to_wstring(static_cast<int>(frame_ms));}
 auto stats=history.stats();graphics_p99_ms=stats.count?history.percentile_ms(99):0;if(stats.count){text+=L" | Avg ms: "+std::to_wstring(stats.mean_ms);text+=L" | P95 ms: "+std::to_wstring(history.percentile_ms(95));text+=L" | P99 ms: "+std::to_wstring(history.percentile_ms(99));}
 if(frame_ok&&dx12.active()&&viewport.gpu_ms()>=0)text+=L" | GPU ms: "+std::to_wstring(viewport.gpu_ms());else text+=L" | GPU timing unavailable";
 DXGI_QUERY_VIDEO_MEMORY_INFO local{},shared{};
 if(dx12.active()&&dx12.memory(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,local))text+=L"\nLocal GPU: "+std::to_wstring(local.CurrentUsage/1048576)+L"/"+std::to_wstring(local.Budget/1048576)+L" MiB";
 else text+=L"\nLocal GPU: unavailable";
 if(dx12.active()&&dx12.memory(DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,shared))text+=L" | Non-local GPU: "+std::to_wstring(shared.CurrentUsage/1048576)+L"/"+std::to_wstring(shared.Budget/1048576)+L" MiB";
 PROCESS_MEMORY_COUNTERS pm{};pm.cb=sizeof(pm);
 if(GetProcessMemoryInfo(GetCurrentProcess(),&pm,sizeof(pm)))text+=L" | App RAM: "+std::to_wstring(pm.WorkingSetSize/1048576)+L" MiB";
 const double cpu=cpu_monitor.sample();
 graphics_cpu_pct=cpu;
 if(cpu>=0)text+=L" | App CPU: "+std::to_wstring(static_cast<int>(cpu))+L"%";else text+=L" | App CPU: unavailable";
 text+=L"\n"+(hardware_ready?hardware_line:std::wstring(L"Hardware: detecting..."));
 if(npu_status==mtb::NpuStatus::Detected)text+=L" (NPU runtime unverified)";
 if(av_drift.active())text+=L"\n"+av_drift.text();
 if(graphics_quality.started())text+=L"\n"+graphics_quality.status_text();
 if(!preview_output.status().empty())text+=L" | "+preview_output.status();
 if(character_preview.hdr())text+=L" | HDR scene "+std::to_wstring(character_preview.render_width())+L"x"+std::to_wstring(character_preview.render_height())+(character_preview.temporal_active()?L" (LSR temporal)":L" (DX12 spatial)");
 if(character_preview.hdr()){
  if(ray_shadows_requested)text+=character_preview.ray_shadows_active()?L" | DXR layer shadows":L" | DXR inactive";
  if(character_preview.preview_uma_bytes())text+=L" | Preview UMA KiB "+std::to_wstring(character_preview.preview_uma_bytes()/1024);
 }
 if(status_label)SetWindowTextW(status_label,text.c_str());
}
// One governor update per presented preview frame: frame numbers only rise,
// and the session refuses a repeat. Starts (or restarts, after a device
// change) with facts queried from the live device. The preview itself still
// draws at window size; the plan's render size is reported, not yet applied.
static void graphics_quality_tick(unsigned width,unsigned height){
 if(!dx12.active()){if(graphics_quality.started())graphics_quality.stop();graphics_quality_device=nullptr;return;}
 const mtb::lsr::Resolution2D output{width,height};
 if(!output.valid())return;
 if(!graphics_quality.started()||graphics_quality_device!=dx12.device()){
  graphics_quality_device=nullptr;
  const auto facts=mtb::graphics::query_adapter_facts(dx12.device());
  if(!graphics_quality.start(facts,output))return;
  graphics_quality_device=dx12.device();
  // Ask the FSR SDK runtime (opt-in build, DLL next to the exe) what it
  // would run here; report its own answer. Not kept: no scaled render path yet.
  auto runtime=mtb::lsr::make_fidelityfx_upscaler_runtime(dx12.device(),dx12.queue());
  graphics_quality.set_fsr_probe(runtime
   ?mtb::graphics::probe_fsr_runtime(runtime.value().get(),facts,output)
   :mtb::graphics::probe_fsr_runtime(nullptr,facts,output,runtime.error().message));
 }
 mtb::TelemetrySample sample;
 const double gpu=monitoring?viewport.gpu_ms():-1;
 sample.frame_time_ms=static_cast<float>((std::max)(frame_ms,gpu));
 sample.cpu_frame_time_ms=static_cast<float>(frame_ms);
 sample.gpu_frame_time_ms=gpu>0?static_cast<float>(gpu):0.0f;
 sample.p99_frame_time_ms=static_cast<float>(graphics_p99_ms);
 sample.process_cpu_pct=static_cast<float>(graphics_cpu_pct);   // negative: unknown
 sample.system_cpu_pct=-1.0f;
 graphics_quality.update_for_frame(++graphics_quality_frame,sample,output);
}
static HWND combo(HWND w,int y,const wchar_t* label,const wchar_t* const* values,int count){
 CreateWindowW(L"STATIC",label,WS_CHILD|WS_VISIBLE,20,y,170,24,w,nullptr,nullptr,nullptr);
 HWND c=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,200,y,350,200,w,nullptr,nullptr,nullptr);
 for(int i=0;i<count;++i)SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(values[i]));
 SendMessageW(c,CB_SETCURSEL,0,0);
 return c;
}
static mtb::input::XInputDevices input_devices;
static HWND input_diagnostics=nullptr;
static mtb::input::PlayerInputProviders player_providers;
static mtb::input::ControllerProfiles controller_profiles{};
static mtb::fighting::FightingStageRuntime fighting_preview;
// Which way each preview fighter faces; motion commands read forward as towards the opponent.
static mtb::fighting::PreviewFacing fighting_facing;
static bool fighting_preview_active=false;
static std::vector<mtb::sprites::CharacterAnimation> fighting_animations;
static std::uint64_t fighting_preview_frame=0;
static double fighting_accumulator=0;
static std::chrono::steady_clock::time_point fighting_clock{};
static std::array<mtb::scene2d::Bounds,2> fighting_positions{{{100,0,40,100},{500,0,40,100}}};
// A fighter who takes a hit slides away, through the MTBX physics bridge.
static mtb::fighting::FightingKnockback fighting_knockback;
#ifdef MTB_ENABLE_SDL3
static mtb::input::SdlGamepads sdl_devices;
#endif
static std::array<mtb::input::GamepadState,4> selected_inputs{};
static std::array<mtb::survival::ControlInput,4> mapped_inputs{};
static mtb::input::HardwareBridge custom_bridge;
static std::array<mtb::input::HardwareSession,4> custom_sessions{};
static std::array<HANDLE,4> custom_devices{};
static std::array<std::array<mtb::input::AxisCalibration,4>,4> custom_calibration{};
static bool custom_registered=false;
static constexpr unsigned remap_masks[]={0x1000,0x2000,0x4000,0x8000,0x0100,0x0200,0x0040,0x0080,0x0010,0x0020,1,2,4,8};
static void refresh_remap(HWND w,unsigned player){
 if(player>=4)return;
 const auto& p=controller_profiles[player].mapping;
 for(unsigned action=0;action<2;++action){
 auto mask=action?p.attack:p.walk;int selected=-1;
 for(unsigned i=0;i<sizeof(remap_masks)/sizeof(remap_masks[0]);++i)if(remap_masks[i]==mask)selected=i;
 SendDlgItemMessageW(w,133+action,CB_SETCURSEL,selected,0);
 }
}
static void refresh_calibration(HWND w){
 auto p=SendDlgItemMessageW(w,132,CB_GETCURSEL,0,0);
 auto axis=SendDlgItemMessageW(w,135,CB_GETCURSEL,0,0);
 if(p<0||p>=4||axis<0||axis>=4)return;
 const auto& c=custom_calibration[p][axis];
 SetDlgItemInt(w,136,static_cast<UINT>(c.deadzone*100+0.5),FALSE);
 CheckDlgButton(w,137,c.inverted?BST_CHECKED:BST_UNCHECKED);
 SetDlgItemInt(w,138,static_cast<UINT>(controller_profiles[p].mapping.trigger_threshold*100+0.5),FALSE);
 CheckDlgButton(w,139,controller_profiles[p].mapping.invert_y?BST_CHECKED:BST_UNCHECKED);
}
static bool load_timeline_clip(std::uint64_t id,mtb::audio::DecodedWav& decoded){
 const auto* asset=hybrid_project_session.assets().find(id);
 if(!asset||asset->kind!=mtb::sim_make::AssetKind::Audio||asset->state!=mtb::sim_make::AssetState::Imported||active_project_file.empty())return false;
 std::ifstream in(active_project_file.parent_path()/mtb::utf8_path(asset->relative_source),std::ios::binary|std::ios::ate);
 if(!in)return false;
 const auto length=in.tellg();
 if(length<12||length>static_cast<std::streamoff>(128ull*1024ull*1024ull))return false;
 std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));in.seekg(0);
 if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))return false;
 auto imported=mtb::audio::AudioAssetImporter::import_bytes(asset->relative_source,bytes);
 if(!imported||imported.asset.metadata.channels>2)return false;
 decoded=std::move(imported.asset.decoded);return true;
}
struct AppMediaSource final:mtb::app::WindowsTimelineMediaSource {
 std::filesystem::path video_path(std::uint64_t id)const override{
  const auto* asset=hybrid_project_session.assets().find(id);
  return asset?mtb::app::timeline_mp4_path(*asset,active_project_file):std::filesystem::path{};
 }
 bool load_image(std::uint64_t asset_id,mtb::RgbaImage& image)override{
  const auto* asset=hybrid_project_session.assets().find(asset_id);
  if(!asset||asset->state!=mtb::sim_make::AssetState::Imported||asset->kind==mtb::sim_make::AssetKind::Audio||active_project_file.empty())return false;
  const auto path=active_project_file.parent_path()/mtb::utf8_path(asset->relative_source);
  MEMORYSTATUSEX memory{};memory.dwLength=sizeof(memory);
  if(!GlobalMemoryStatusEx(&memory))return false;
  const auto hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  if(FAILED(hr)&&hr!=RPC_E_CHANGED_MODE)return false;
  bool ok=false;
  {Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
   if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))
    ok=mtb::load_image_bounded(factory.Get(),path.c_str(),memory.ullAvailPhys,64ull*1024ull*1024ull,image);}
  if(SUCCEEDED(hr))CoUninitialize();
  return ok;
 }
};
static AppMediaSource app_media_source;
static mtb::app::TimelineViewport timeline_viewport(&app_media_source);
static void refresh_timeline(HWND w);
static HWND timeline_canvas=nullptr;
static mtb::sim_make::MediaTimelineViewport clone_timeline_viewport;
static double clone_timeline_zoom=100.0;
static std::uint64_t clone_timeline_scroll_ms=0U;
static mtb::sim_make::MediaTimelineDragController clone_timeline_drag;
static mtb::sim_make::MediaTimelineEditHistory clone_timeline_history;
static std::unordered_map<std::uint64_t,std::vector<mtb::audio::TimelineWaveformBucket>> clone_timeline_waveforms;
static std::unordered_map<std::uint64_t,std::vector<mtb::RgbaImage>> clone_timeline_video_thumbnails;
static bool load_clone_video_thumbnails(const mtb::sim_make::MediaTimelineClip& clip,std::vector<mtb::RgbaImage>& output){
 if(clip.kind!=mtb::sim_make::MediaClipKind::Video||!clip.asset_id||active_project_file.empty())return false;
 const auto path=app_media_source.video_path(clip.asset_id);if(path.empty())return false;
 const auto com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(FAILED(com)&&com!=RPC_E_CHANGED_MODE)return false;
 if(FAILED(MFStartup(MF_VERSION))){if(SUCCEEDED(com))CoUninitialize();return false;}
 bool ok=false;
 {
  mtb::media::WindowsVideoReader reader;
  std::vector<mtb::RgbaImage> frames;
  if(reader.open(path)){
   for(unsigned i=0;i<3;++i){
    const auto offset=clip.duration_ms?clip.duration_ms*i/3U:0U;
    if(clip.source_in_ms>(std::numeric_limits<std::uint64_t>::max)()-offset)break;
    const auto timestamp=clip.source_in_ms+offset;
    if(!reader.seek(timestamp))break;
    mtb::RgbaImage frame,thumb;
    if(!reader.frame_at(timestamp,frame))break;
    make_thumb(frame,thumb);if(thumb.pixels.empty())break;
    frames.push_back(std::move(thumb));
   }
  }
  if(!frames.empty()){output=std::move(frames);ok=true;}
 }
 MFShutdown();if(SUCCEEDED(com))CoUninitialize();return ok;
}

static std::vector<mtb::sim_make::MediaTimelineClip> clone_timeline_drag_before;
// Signed: the mouse can be left of or above the window on a second monitor.
static int mouse_x(LPARAM position){return static_cast<short>(LOWORD(position));}
static int mouse_y(LPARAM position){return static_cast<short>(HIWORD(position));}
static LRESULT CALLBACK timeline_canvas_proc_impl(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_PAINT){
  PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);RECT rc{};GetClientRect(w,&rc);
  FillRect(dc,&rc,GetSysColorBrush(COLOR_WINDOW));
  const auto& clips=hybrid_project_session.media_timeline().clips();
  clone_timeline_viewport.configure(double((std::max)(1L,rc.right)),clone_timeline_zoom,clone_timeline_scroll_ms);
  HPEN grid=CreatePen(PS_SOLID,1,RGB(225,228,232));HGDIOBJ old=SelectObject(dc,grid);
  for(int x=0;x<rc.right;x+=100){MoveToEx(dc,x,18,nullptr);LineTo(dc,x,rc.bottom);const auto time=clone_timeline_viewport.pixel_to_time(double(x));wchar_t label[32]{};if(time)wsprintfW(label,L"%llu s",static_cast<unsigned long long>(*time/1000U));TextOutW(dc,x+2,2,label,lstrlenW(label));}
  SelectObject(dc,old);DeleteObject(grid);
  const auto list=GetDlgItem(GetParent(w),282);const auto index=list?SendMessageW(list,LB_GETCURSEL,0,0):LB_ERR;
  const auto selected=index==LB_ERR?0ULL:static_cast<std::uint64_t>(SendMessageW(list,LB_GETITEMDATA,static_cast<WPARAM>(index),0));
  for(const auto& clip:clips){
   const auto rect=clone_timeline_viewport.clip_rect(clip);if(!rect)continue;
   const int lane=clip.kind==mtb::sim_make::MediaClipKind::Audio?0:clip.kind==mtb::sim_make::MediaClipKind::Video?1:2;
   RECT box{static_cast<LONG>(rect->left),22+lane*34,static_cast<LONG>((std::max)(rect->left+4.0,rect->right)),50+lane*34};
   if(box.right<0||box.left>rc.right)continue;
   const COLORREF color=selected==clip.id?RGB(45,105,190):lane==0?RGB(70,145,105):lane==1?RGB(70,125,180):RGB(155,120,65);
   HBRUSH brush=CreateSolidBrush(color);FillRect(dc,&box,brush);DeleteObject(brush);
   if(clip.kind==mtb::sim_make::MediaClipKind::Video&&clip.asset_id){
    auto thumbs=clone_timeline_video_thumbnails.find(clip.id);
    if(thumbs==clone_timeline_video_thumbnails.end()){
     std::vector<mtb::RgbaImage> frames;
     // A clip that cannot be read is remembered as empty, not decoded again on every repaint.
     load_clone_video_thumbnails(clip,frames);
     thumbs=clone_timeline_video_thumbnails.emplace(clip.id,std::move(frames)).first;
    }
    if(thumbs!=clone_timeline_video_thumbnails.end()&&!thumbs->second.empty()){
     const LONG width=(std::max)(1L,box.right-box.left);
     for(std::size_t i=0;i<thumbs->second.size();++i){
      RECT thumb_box{box.left+static_cast<LONG>(i*static_cast<std::size_t>(width)/thumbs->second.size()),box.top,
       box.left+static_cast<LONG>((i+1U)*static_cast<std::size_t>(width)/thumbs->second.size()),box.bottom};
      if(thumb_box.right>thumb_box.left)paint_image(dc,thumb_box,thumbs->second[i]);
     }
     HPEN border=CreatePen(PS_SOLID,1,RGB(220,235,250));HGDIOBJ previous=SelectObject(dc,border);
     MoveToEx(dc,box.left,box.top,nullptr);LineTo(dc,box.right,box.top);LineTo(dc,box.right,box.bottom);LineTo(dc,box.left,box.bottom);LineTo(dc,box.left,box.top);
     SelectObject(dc,previous);DeleteObject(border);
    }
   }
   if(clip.kind==mtb::sim_make::MediaClipKind::Audio&&clip.asset_id){
    auto cached=clone_timeline_waveforms.find(clip.id);
    if(cached==clone_timeline_waveforms.end()){
     cached=clone_timeline_waveforms.emplace(clip.id,std::vector<mtb::audio::TimelineWaveformBucket>{}).first;
     mtb::audio::DecodedWav decoded;
     if(load_timeline_clip(clip.asset_id,decoded)){
      const auto channels=decoded.format.channels;
      if(channels==1U||channels==2U){
       mtb::audio::AudioClipView source{decoded.samples.data(),decoded.samples.size()/channels,decoded.format.sample_rate,channels};
       std::vector<mtb::audio::TimelineWaveformBucket> peaks;
       const auto width=static_cast<std::size_t>((std::max)(1L,box.right-box.left));
       if(mtb::audio::MediaTimelineWaveform::generate(clip,source,(std::min)(width,std::size_t{2048}),peaks))
        cached->second=std::move(peaks);
      }
     }
    }
    if(cached!=clone_timeline_waveforms.end()&&!cached->second.empty()){
     HPEN wave=CreatePen(PS_SOLID,1,RGB(225,245,230));HGDIOBJ previous=SelectObject(dc,wave);
     const double mid=(box.top+box.bottom)/2.0,scale=(box.bottom-box.top)*0.44;
     for(std::size_t i=0;i<cached->second.size();++i){
      const auto& peak=cached->second[i];
      const int x=box.left+static_cast<int>((static_cast<std::uint64_t>(i)*static_cast<std::uint64_t>(box.right-box.left))/cached->second.size());
      if(x<box.left||x>box.right)continue;
      MoveToEx(dc,x,static_cast<int>(mid-peak.peak.maximum*scale),nullptr);
      LineTo(dc,x,static_cast<int>(mid-peak.peak.minimum*scale));
     }
     SelectObject(dc,previous);DeleteObject(wave);
    }
   }
   SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
   const auto label=std::to_wstring(clip.id);DrawTextW(dc,label.c_str(),static_cast<int>(label.size()),&box,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
  }
  const auto playhead=clone_timeline_viewport.time_to_pixel(hybrid_project_session.media_playback().position_ms());
  if(playhead&&*playhead>=0.0&&*playhead<rc.right){HPEN marker=CreatePen(PS_SOLID,2,RGB(210,55,55));HGDIOBJ previous=SelectObject(dc,marker);MoveToEx(dc,static_cast<int>(*playhead),18,nullptr);LineTo(dc,static_cast<int>(*playhead),rc.bottom);SelectObject(dc,previous);DeleteObject(marker);}
  EndPaint(w,&ps);return 0;
 }
 if(m==WM_MOUSEWHEEL&&(GET_KEYSTATE_WPARAM(a)&(MK_CONTROL|MK_SHIFT))){
  RECT rc{};GetClientRect(w,&rc);
  clone_timeline_viewport.configure(double((std::max)(1L,rc.right)),clone_timeline_zoom,clone_timeline_scroll_ms);
  const int delta=GET_WHEEL_DELTA_WPARAM(a);
  if(GET_KEYSTATE_WPARAM(a)&MK_CONTROL){
   POINT cursor{mouse_x(b),mouse_y(b)};ScreenToClient(w,&cursor);
   const double x=static_cast<double>(cursor.x);
   const auto anchor_time=clone_timeline_viewport.pixel_to_time((std::max)(0.0,(std::min)(double(rc.right),x)));
   clone_timeline_zoom=(std::max)(1.0,(std::min)(10000.0,clone_timeline_zoom*(delta>0?1.2:1.0/1.2)));
   clone_timeline_viewport.set_zoom(clone_timeline_zoom);
   if(anchor_time){const long double offset=static_cast<long double>((std::max)(0.0,(std::min)(double(rc.right),x)))*1000.0L/clone_timeline_zoom;
    const auto shift=static_cast<std::uint64_t>(offset);
    clone_timeline_scroll_ms=*anchor_time>shift?*anchor_time-shift:0U;clone_timeline_viewport.scroll_to(clone_timeline_scroll_ms);}
  }else{
   const std::uint64_t step=static_cast<std::uint64_t>(10000.0*100.0/clone_timeline_zoom);
   if(delta>0)clone_timeline_scroll_ms=clone_timeline_scroll_ms>step?clone_timeline_scroll_ms-step:0U;
   else if(step<=(std::numeric_limits<std::uint64_t>::max)()-clone_timeline_scroll_ms)clone_timeline_scroll_ms+=step;
   clone_timeline_viewport.scroll_to(clone_timeline_scroll_ms);
  }
  InvalidateRect(w,nullptr,FALSE);return 0;
 }
 if(m==WM_LBUTTONDOWN){
  const int x=mouse_x(b);const int y=mouse_y(b);const int lane=(y>=22&&y<50)?0:(y>=56&&y<84)?1:(y>=90&&y<118)?2:-1;
  clone_timeline_drag.cancel();
  if(lane>=0){
   const auto& clips=hybrid_project_session.media_timeline().clips();
   for(const auto& clip:clips){
    const int target=clip.kind==mtb::sim_make::MediaClipKind::Audio?0:clip.kind==mtb::sim_make::MediaClipKind::Video?1:2;
    if(target!=lane)continue;
    const auto hit=clone_timeline_viewport.hit_test(clip,double(x),6.0);
    if(hit.part==mtb::sim_make::TimelineHitPart::None)continue;
    const auto list=GetDlgItem(GetParent(w),282);
    if(list){const auto count=SendMessageW(list,LB_GETCOUNT,0,0);for(LRESULT i=0;i<count;++i)if(static_cast<std::uint64_t>(SendMessageW(list,LB_GETITEMDATA,static_cast<WPARAM>(i),0))==clip.id){SendMessageW(list,LB_SETCURSEL,static_cast<WPARAM>(i),0);break;}}
    RECT rc{};GetClientRect(w,&rc);clone_timeline_viewport.configure(double((std::max)(1L,rc.right)),clone_timeline_zoom,clone_timeline_scroll_ms);
    if(clone_timeline_drag.begin(clone_timeline_viewport,clip,double(x),100U)){clone_timeline_drag_before=hybrid_project_session.media_timeline().clips();SetCapture(w);SetFocus(w);}
    InvalidateRect(w,nullptr,FALSE);break;
   }
  }
  return 0;
 }
 if(m==WM_MOUSEMOVE&&GetCapture()==w&&clone_timeline_drag.active()){
  RECT rc{};GetClientRect(w,&rc);clone_timeline_viewport.configure(double((std::max)(1L,rc.right)),clone_timeline_zoom,clone_timeline_scroll_ms);
  if(clone_timeline_drag.update(clone_timeline_viewport,double(mouse_x(b)),hybrid_project_session.media_timeline(),hybrid_project_session.assets())){
   refresh_timeline(GetParent(w));InvalidateRect(w,nullptr,FALSE);
  }
  return 0;
 }
 if(m==WM_LBUTTONUP&&GetCapture()==w){
  clone_timeline_drag.cancel();
  clone_timeline_history.record(clone_timeline_drag_before,hybrid_project_session.media_timeline().clips());
  clone_timeline_drag_before.clear();clone_timeline_waveforms.clear();clone_timeline_video_thumbnails.clear();ReleaseCapture();refresh_timeline(GetParent(w));InvalidateRect(w,nullptr,FALSE);return 0;
 }
 if(m==WM_KEYDOWN&&(a=='Z'||a=='Y')&&(GetKeyState(VK_CONTROL)&0x8000)){
  const bool changed=a=='Z'?clone_timeline_history.undo(hybrid_project_session.media_timeline(),hybrid_project_session.assets()):clone_timeline_history.redo(hybrid_project_session.media_timeline(),hybrid_project_session.assets());
  if(changed){clone_timeline_waveforms.clear();clone_timeline_video_thumbnails.clear();refresh_timeline(GetParent(w));InvalidateRect(w,nullptr,FALSE);}return 0;
 }
 if(m==WM_CAPTURECHANGED){
  if(clone_timeline_drag.active())clone_timeline_history.record(clone_timeline_drag_before,hybrid_project_session.media_timeline().clips());
  clone_timeline_drag_before.clear();clone_timeline_waveforms.clear();clone_timeline_video_thumbnails.clear();clone_timeline_drag.cancel();return 0;
 }
 return DefWindowProcW(w,m,a,b);
}
static LRESULT CALLBACK timeline_canvas_proc(HWND w,UINT m,WPARAM a,LPARAM b){return timeline_canvas_proc_impl(w,m,a,b);}
static void update_timeline_media(){
 static bool audio_reported=false,picture_reported=false;
 auto& session=hybrid_project_session;
 bool audio_ok=timeline_audio.update(session.media_timeline(),session.media_playback(),load_timeline_clip);
 // Dialogue lines with a kept voice speak while the playhead is inside them.
 if(session.open())
  audio_ok=timeline_audio.update_dialogue(session.dialogue(),session.assets(),session.setup().engine,
                                          active_project_file.empty()?std::filesystem::path{}:active_project_file.parent_path(),
                                          session.media_playback())&&audio_ok;
 const bool video_ok=session.media_video_sync().update(session.media_playback(),timeline_viewport);
 const bool image_ok=session.media_image_sync().update(session.media_playback(),timeline_viewport);
 av_drift.observe(timeline_viewport.showing_video(),timeline_viewport.drift_ms(),timeline_viewport.revision(),session.media_playback().seek_revision());
 if(!audio_ok&&!audio_reported&&status_label)SetWindowTextW(status_label,L"Some timeline audio could not be played.");
 else if(!(video_ok&&image_ok)&&!picture_reported&&status_label)
  SetWindowTextW(status_label,L"Some timeline pictures could not be shown. Check the media files and video codec.");
 audio_reported=!audio_ok;picture_reported=!(video_ok&&image_ok);
 // Freeing the last picture is safe here: the viewport waits for the GPU at the
 // end of every frame, so nothing is still reading the texture.
 if(!timeline_viewport.showing()&&shown_timeline_revision!=0){
  timeline_preview.reset();timeline_subtitles.reset();shown_timeline_revision=0;
 }
}
// Subtitle clips and dialogue lines under the playhead, one per line.
static std::wstring timeline_captions(){
 const auto& clock=hybrid_project_session.media_playback();
 std::wstring captions;
 for(const auto* clip:clock.active_clips()){
  if(clip->kind!=mtb::sim_make::MediaClipKind::Subtitle)continue;
  const int length=static_cast<int>(clip->text.size());
  const int count=MultiByteToWideChar(CP_UTF8,0,clip->text.data(),length,nullptr,0);
  if(count<=0)continue;
  if(!captions.empty())captions+=L"\r\n";
  const auto offset=captions.size();
  captions.resize(offset+count);
  MultiByteToWideChar(CP_UTF8,0,clip->text.data(),length,captions.data()+offset,count);
  if(captions.size()>4096)break;
 }
 // Dialogue lines under the playhead show with the subtitles.
 const auto spoken=mtb::app::dialogue_edit::now_text(hybrid_project_session.dialogue(),clock.position_ms());
 if(!spoken.empty()&&captions.size()<4096)captions+=(captions.empty()?L"":L"\r\n")+spoken;
 return captions;
}
// The timeline picture as the viewport shows it: the decoded frame with the
// captions drawn near its bottom.
static const mtb::RgbaImage& timeline_picture(){
 return timeline_subtitles.apply(timeline_viewport.frame(),timeline_viewport.revision(),timeline_captions(),mtb::app::gdi_text_mask);
}
static void refresh_timeline(HWND w);
// Saves the open project where it already lives, the way Save Project does.
// Clone Mode (video scenes): one workspace per open project. It autosaves the
// scene list to the project's Recovery folder while edits are made in the
// Video scenes window and offers it back on the next open after a crash.
static std::unique_ptr<mtb::app::CloneModeWorkspace> clone_workspace;
static std::unique_ptr<mtb::app::CloneScenePanel> clone_panel;
static std::filesystem::path clone_root;
// A project was created, opened or recovered: start a new workspace for it.
// offer: ask about a newer scene snapshot (only on open; during the window
// self-test the snapshot is discarded without asking).
static void reset_clone_mode(HWND w,bool offer){
 clone_panel.reset();clone_workspace.reset();
 std::error_code ec;
 clone_root=active_project_file.empty()?std::filesystem::path{}:std::filesystem::absolute(active_project_file.parent_path(),ec);
 if(ec)clone_root.clear();
 clone_workspace=std::make_unique<mtb::app::CloneModeWorkspace>(hybrid_engine.project().video_scenes(),clone_root);
 clone_panel=std::make_unique<mtb::app::CloneScenePanel>(*clone_workspace);
 if(offer){
  const auto recovery=clone_workspace->check_recovery();
  if(recovery.available){
   const std::wstring question=L"This project has video scenes from an unsaved session ("+std::to_wstring(recovery.recovered_scenes)+
    L" scenes; the project file has "+std::to_wstring(recovery.current_scenes)+L"). Use them? Choose No to keep the project's scenes and discard the others.";
   const bool use=!window_self_test_active&&MessageBoxW(w,question.c_str(),L"Recover video scenes",MB_YESNO|MB_ICONQUESTION)==IDYES;
   if(use&&clone_workspace->accept_recovery()){
    clone_panel->forget_history();
    recovered_unsaved=true;  // the project file still holds the old scenes
    if(status_label)SetWindowTextW(status_label,L"Video scenes recovered. Save the project to keep them.");
   }else clone_workspace->discard_recovery();
  }
 }
 mtb::app::clone_mode_window::refresh();
}
// The project was saved to `target`: retire the scene snapshot, or start a
// workspace in the new folder when Save As moved the project.
static void clone_mode_saved(HWND w,const std::filesystem::path& target){
 std::error_code ec;
 const auto root=std::filesystem::absolute(target.parent_path(),ec);
 if(!clone_workspace||ec||root!=clone_root){reset_clone_mode(w,false);return;}
 clone_workspace->project_saved();
}
static bool save_open_project(HWND w){
 if(active_project_file.empty())return false;
 if(!sync_project_stage(active_project_file)||!hybrid_engine.save_project_file(active_project_file,mtb::app::project_backups)){
  MessageBoxW(w,L"Project save failed. The previous project file was preserved.",L"Hybrid Engine",MB_OK|MB_ICONERROR);
  return false;
 }
 recovered_unsaved=false;
 clone_mode_saved(w,active_project_file);
 return true;
}
static std::filesystem::path choose_file(HWND w,const wchar_t* title,const wchar_t* filter){
 std::vector<wchar_t> file(32768,0);
 OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;
 dialog.lpstrFile=file.data();dialog.nMaxFile=static_cast<DWORD>(file.size());
 dialog.lpstrFilter=filter;dialog.lpstrTitle=title;
 dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
 return GetOpenFileNameW(&dialog)?std::filesystem::path(file.data()):std::filesystem::path{};
}
static std::uintmax_t free_space_beside(const std::filesystem::path& file){
 std::error_code ec;
 const auto info=std::filesystem::space(file.parent_path(),ec);
 return ec?0:info.available;
}
static void show_import_progress(HWND w){
 if(!media_import.busy())return;
 const int done=media_import.permille();
 const wchar_t* stage=done<300?(media_import_mode==mtb::app::LongAudioMode::ImportMp4WithAudio?L"Reading the video's sound":L"Copying the recording")
                    :done<950?L"Checking every sample":L"Saving the project copy";
 wchar_t text[160]{};
 swprintf(text,160,media_import.cancelling()?L"Stopping the import...":L"%ls: %d%%",stage,done/10);
 SetDlgItemTextW(w,280,text);
}
// Runs one of the three long audio imports on its own thread, after checking
// everything that would make it fail.
static void start_long_audio(HWND w,mtb::app::LongAudioMode mode){
 using mtb::app::LongAudioMode;
 if(media_import.busy()){SetDlgItemTextW(w,280,L"An import is already running.");return;}
 if(active_project_file.empty()||!hybrid_project_session.open()){
  MessageBoxW(w,L"Save the project first. Long audio is added to a copy of the saved project.",mtb::app::mode_title(mode),MB_OK|MB_ICONINFORMATION);return;
 }
 if(hybrid_engine.asset_imports().busy()){SetDlgItemTextW(w,280,L"Wait for the asset import to finish.");return;}
 std::filesystem::path recording;
 if(mode==LongAudioMode::ImportMp4WithAudio){
  const auto video=choose_file(w,L"Import an MP4 with its sound",L"MP4 video\0*.mp4\0");
  if(video.empty())return;
  if(MessageBoxW(w,L"The video is added to this project and the project is saved. Its sound is then added to a new copy of the project, which you can open when it is ready.",
                 mtb::app::mode_title(mode),MB_OKCANCEL|MB_ICONINFORMATION)!=IDOK)return;
  if(!mtb::app::import_mp4(hybrid_project_session,active_project_file,video)){
   SetDlgItemTextW(w,280,L"The video could not be imported. Use a readable H.264 MP4 up to 128 MB.");return;
  }
  SendMessageW(w,WM_COMMAND,MAKEWPARAM(231,BN_CLICKED),0);
  refresh_timeline(w);
 }else{
  recording=choose_file(w,mode==LongAudioMode::SyncWavToVideo?L"Choose the full-length WAV recorded with the video":L"Choose a WAV recording to append",
                        L"WAV audio\0*.wav\0All files\0*.*\0");
  if(recording.empty())return;
 }
 // Check before saving or copying anything.
 const auto check=mtb::app::check_long_audio(mode,active_project_file,hybrid_project_session.media_timeline(),
                                             recording,free_space_beside(active_project_file));
 if(!check.problem.empty()){
  // The video was already added for the MP4 mode; say so, so it is not a surprise.
  const auto message=check.problem+(mode==LongAudioMode::ImportMp4WithAudio?L"\n\nThe video itself was added to the timeline; save the project to keep it.":L"");
  MessageBoxW(w,message.c_str(),mtb::app::mode_title(mode),MB_OK|MB_ICONINFORMATION);return;
 }
 if(mode!=LongAudioMode::ImportMp4WithAudio&&
    MessageBoxW(w,L"The project is saved, then the recording is added to a new copy of it beside the original. You can open the copy when it is ready.",
                mtb::app::mode_title(mode),MB_OKCANCEL|MB_ICONINFORMATION)!=IDOK)return;
 if(!save_open_project(w))return;
 const auto project=active_project_file;
 const auto placement=mode==LongAudioMode::AppendRecording?mtb::app::AudioPlacement::Append:
                      mode==LongAudioMode::SyncWavToVideo?mtb::app::AudioPlacement::AlignLastVideo:
                      mtb::app::AudioPlacement::ExtractLastVideo;
 media_import_mode=mode;
 const bool started=media_import.start([project,recording,placement,mode](const std::function<bool(double)>& report,
                                                                       std::wstring& error,std::filesystem::path& produced){
  const auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  struct ComScope{HRESULT hr;~ComScope(){if(SUCCEEDED(hr))CoUninitialize();}} scope{com};
  mtb::app::ImportControl control;control.progress=report;
  const auto result=mtb::app::import_long_wav(project,recording,placement,&control);
  if(result.project.empty()){
   error=mode==mtb::app::LongAudioMode::ImportMp4WithAudio
    ?L"The video's sound could not be read. Windows needs to decode its first audio track to mono or stereo; if it is silent or unusual, use Sync external WAV to video instead."
    :L"The recording could not be added. Check that the WAV is mono or stereo PCM or float and that the timeline stays under 24 hours.";
   return false;
  }
  produced=result.project;
  return true;
 });
 if(!started){SetDlgItemTextW(w,280,L"The import could not start.");return;}
 EnableWindow(GetDlgItem(w,281),TRUE);
 for(int id:{277,278,279})EnableWindow(GetDlgItem(w,id),FALSE);
 SetTimer(w,7,150,nullptr);
 show_import_progress(w);
}
// Called on the timer: shows progress, and the outcome once the job stops.
static void poll_long_audio(HWND w){
 show_import_progress(w);
 std::wstring error;std::filesystem::path produced;
 const auto state=media_import.take(error,produced);
 if(state==mtb::app::ImportJob::State::Running||state==mtb::app::ImportJob::State::Idle)return;
 KillTimer(w,7);
 EnableWindow(GetDlgItem(w,281),FALSE);
 for(int id:{277,278,279})EnableWindow(GetDlgItem(w,id),TRUE);
 if(state==mtb::app::ImportJob::State::Cancelled||state==mtb::app::ImportJob::State::Failed){
  // Import MP4 with audio saved the video before the worker ran; say it is still there.
  const bool cancelled=state==mtb::app::ImportJob::State::Cancelled;
  const auto text=mtb::app::import_stopped_text(media_import_mode==mtb::app::LongAudioMode::ImportMp4WithAudio,cancelled,error);
  SetDlgItemTextW(w,280,text.status.c_str());
  if(!cancelled)MessageBoxW(w,text.details.c_str(),mtb::app::mode_title(media_import_mode),MB_OK|MB_ICONWARNING);
  return;
 }
 const auto done=L"Ready: "+produced.filename().wstring();
 SetDlgItemTextW(w,280,done.c_str());
 const auto question=L"The recording was added to a new copy of the project:\n"+produced.wstring()+
  L"\n\nOpen it now? Your current project stays as it was saved.";
 if(MessageBoxW(w,question.c_str(),mtb::app::mode_title(media_import_mode),MB_YESNO|MB_ICONQUESTION)==IDYES){
  open_without_dialog=produced;
  SendMessageW(w,WM_COMMAND,MAKEWPARAM(161,BN_CLICKED),0);
 }
}
// Dialogue band (Text and dialogue panel): list 303, boxes 304-307, buttons
// 308-311, summary 312. Lines are saved with the project.
static std::wstring control_text(HWND w,int id){
 const auto control=GetDlgItem(w,id);
 if(!control)return {};
 const int length=GetWindowTextLengthW(control);
 if(length<=0)return {};
 std::wstring text(static_cast<std::size_t>(length)+1,L'\0');
 const int copied=GetWindowTextW(control,text.data(),length+1);
 text.resize(copied>0?static_cast<std::size_t>(copied):0);
 return text;
}
// Voice Generator preview: token ids for the voice list (313); index 0 is
// Windows' default voice. The last spoken WAV stays alive while it plays.
static std::vector<std::wstring> windows_voice_ids;
static std::vector<std::uint8_t> spoken_preview;
static mtb::audio::WindowsSpeechProvider windows_speech;
static void stop_spoken_preview(){PlaySoundW(nullptr,nullptr,0);}
static mtb::audio::AudioVoiceHandle kept_voice_preview{}; // "Play kept voice" on the mixer
static mtb::app::dialogue_edit::Fields dialogue_fields(HWND w){
 return {control_text(w,304),control_text(w,305),control_text(w,306),control_text(w,307)};
}
static void show_dialogue_fields(HWND w,const mtb::app::dialogue_edit::Fields& fields){
 SetDlgItemTextW(w,304,fields.start_ms.c_str());SetDlgItemTextW(w,305,fields.end_ms.c_str());
 SetDlgItemTextW(w,306,fields.locale.c_str());SetDlgItemTextW(w,307,fields.text.c_str());
}
static std::uint64_t selected_dialogue_id(HWND w){
 const auto list=GetDlgItem(w,303);
 const auto index=list?SendMessageW(list,LB_GETCURSEL,0,0):LB_ERR;
 if(index==LB_ERR)return 0;
 const auto data=SendMessageW(list,LB_GETITEMDATA,static_cast<WPARAM>(index),0);
 return data==LB_ERR?0:static_cast<std::uint64_t>(data);
}
static constexpr const wchar_t* self_test_dialogue_text=L"Bonjour \u2014 caf\u00e9 \u65e5\u672c \"quoted\"";
static void refresh_dialogue(HWND w,std::uint64_t select_id=0){
 const auto list=GetDlgItem(w,303);
 if(!list)return;
 SendMessageW(list,LB_RESETCONTENT,0,0);
 if(!hybrid_project_session.open()){SetDlgItemTextW(w,312,L"");return;}
 const auto& track=hybrid_project_session.dialogue();
 for(const auto& cue:track.cues()){
  const auto row=mtb::app::dialogue_edit::row(cue);
  const auto index=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(row.c_str()));
  if(index<0)continue;
  SendMessageW(list,LB_SETITEMDATA,static_cast<WPARAM>(index),static_cast<LPARAM>(cue.id));
  if(cue.id==select_id)SendMessageW(list,LB_SETCURSEL,static_cast<WPARAM>(index),0);
 }
 SetDlgItemTextW(w,312,mtb::app::dialogue_edit::summary(track).c_str());
}
static void refresh_timeline(HWND w){
 const auto& clock=hybrid_project_session.media_playback();
 const auto active=clock.active_clips();
 auto label=std::wstring(clock.playing()?L"Playing  ":L"Stopped / paused  ")+
  std::to_wstring(clock.position_ms())+L" / "+std::to_wstring(clock.duration_ms())+
  L" ms     Active clips "+std::to_wstring(active.size());
 SetDlgItemTextW(w,255,label.c_str());
 SetDlgItemTextW(w,256,timeline_captions().c_str());
 // The scrub bar tracks the playhead.
 if(const auto bar=GetDlgItem(w,288)){
  const auto length=clock.duration_ms();
  SetScrollRange(bar,SB_CTL,0,length>0x7fffffffull?0x7fffffff:static_cast<int>(length),FALSE);
  SetScrollPos(bar,SB_CTL,static_cast<int>((std::min)(clock.position_ms(),std::uint64_t(0x7fffffff))),TRUE);
 }
 // The clip list is rebuilt only when the clips change, keeping the selection.
 static std::uint64_t shown_signature=~0ull;
 std::uint64_t signature=14695981039346656037ull;
 const auto& clips=hybrid_project_session.media_timeline().clips();
 for(const auto& clip:clips)for(auto part:{clip.id,clip.start_ms,clip.duration_ms,clip.source_in_ms}){signature^=part;signature*=1099511628211ull;}
 signature^=clips.size();
 if(signature==shown_signature)return;
 shown_signature=signature;
 const auto list=GetDlgItem(w,282);
 if(!list)return;
 const auto selected=SendMessageW(list,LB_GETCURSEL,0,0);
 const auto keep=selected==LB_ERR?LB_ERR:SendMessageW(list,LB_GETITEMDATA,static_cast<WPARAM>(selected),0);
 SendMessageW(list,WM_SETREDRAW,FALSE,0);
 SendMessageW(list,LB_RESETCONTENT,0,0);
 for(const auto& clip:clips){
  const auto text=mtb::app::timeline_edit::describe(clip);
  const auto index=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));
  if(index<0)continue;
  SendMessageW(list,LB_SETITEMDATA,static_cast<WPARAM>(index),static_cast<LPARAM>(clip.id));
  if(keep!=LB_ERR&&static_cast<std::uint64_t>(keep)==clip.id)SendMessageW(list,LB_SETCURSEL,static_cast<WPARAM>(index),0);
 }
 SendMessageW(list,WM_SETREDRAW,TRUE,0);
 InvalidateRect(list,nullptr,TRUE);
 if(timeline_canvas)InvalidateRect(timeline_canvas,nullptr,FALSE);
}

static std::wstring studio_inspector_text(){
 std::wstring out=L"Page\n  "+std::wstring(mtb::app::studio::page_title(studio_page))+L"\n\n";
 out+=L"Project\n";
 if(hybrid_project_session.open()){
  const auto& setup=hybrid_engine.project().setup();
  out+=L"  "+mtb::text::utf8_to_wide(setup.project_name)+L"\n  "+engine_name(setup.engine)+L"\n";
  out+=active_project_file.empty()?L"  Not saved yet\n":L"  "+active_project_file.filename().wstring()+L"\n";
  if(recovered_unsaved)out+=L"  Recovered, unsaved\n";
  out+=L"  Stage objects: "+std::to_wstring(hybrid_project_session.stage_objects().objects().size())+L"\n";
  out+=L"  Timeline clips: "+std::to_wstring(hybrid_project_session.media_timeline().clips().size())+L"\n";
  out+=L"  Dialogue lines: "+std::to_wstring(hybrid_project_session.dialogue().size())+L"\n";
 }else out+=L"  No project open\n";
 out+=L"\nBuild\n  "+mtb::app::build_info::version_label()+L"\n\nLocal-first: nothing leaves this PC unless you choose to.";
 return out;
}
static LRESULT CALLBACK proc_impl(HWND w,UINT m,WPARAM a,LPARAM b){
 static int scroll_y=0;
 if(studio_mode&&m==WM_SIZE){apply_studio_layout(w);return 0;}
 if(studio_mode&&m==WM_VSCROLL&&b==0){
  SCROLLINFO si{sizeof(si),SIF_ALL};if(!GetScrollInfo(w,SB_VERT,&si))return 0;
  int pos=studio_scroll;
  switch(LOWORD(a)){case SB_LINEUP:pos-=40;break;case SB_LINEDOWN:pos+=40;break;case SB_PAGEUP:pos-=int(si.nPage);break;case SB_PAGEDOWN:pos+=int(si.nPage);break;
   case SB_THUMBTRACK:case SB_THUMBPOSITION:pos=si.nTrackPos;break;case SB_TOP:pos=0;break;case SB_BOTTOM:pos=si.nMax;break;default:return 0;}
  if(pos!=studio_scroll){studio_scroll=pos;apply_studio_layout(w);}
  return 0;
 }
 if(m==WM_SIZE){RECT rc{};GetClientRect(w,&rc);SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS,0,mtb::app::placed_height(mtb::app::place_sections(panel_layout,panel_sections),window_full_height),static_cast<UINT>((std::max)(0L,rc.bottom)),scroll_y,0};SetScrollInfo(w,SB_VERT,&si,TRUE);si.fMask=SIF_POS;GetScrollInfo(w,SB_VERT,&si);if(si.nPos!=scroll_y){ScrollWindowEx(w,0,scroll_y-si.nPos,nullptr,nullptr,nullptr,nullptr,SW_SCROLLCHILDREN|SW_INVALIDATE|SW_ERASE);scroll_y=si.nPos;}return 0;}
 if(m==WM_VSCROLL&&b==0){SCROLLINFO si{sizeof(si),SIF_ALL};if(!GetScrollInfo(w,SB_VERT,&si))return 0;int pos=scroll_y;switch(LOWORD(a)){case SB_LINEUP:pos-=30;break;case SB_LINEDOWN:pos+=30;break;case SB_PAGEUP:pos-=int(si.nPage);break;case SB_PAGEDOWN:pos+=int(si.nPage);break;case SB_THUMBTRACK:case SB_THUMBPOSITION:pos=si.nTrackPos;break;case SB_TOP:pos=0;break;case SB_BOTTOM:pos=si.nMax;break;default:return 0;}si.fMask=SIF_POS;si.nPos=pos;SetScrollInfo(w,SB_VERT,&si,TRUE);GetScrollInfo(w,SB_VERT,&si);ScrollWindowEx(w,0,scroll_y-si.nPos,nullptr,nullptr,nullptr,nullptr,SW_SCROLLCHILDREN|SW_INVALIDATE|SW_ERASE);scroll_y=si.nPos;return 0;}
 if(m==WM_MOUSEWHEEL){int delta=GET_WHEEL_DELTA_WPARAM(a);for(int i=0;i<std::abs(delta)/WHEEL_DELTA;++i)SendMessageW(w,WM_VSCROLL,delta>0?SB_LINEUP:SB_LINEDOWN,0);return 0;}

 if(m==WM_CREATE){
 timeline_canvas=CreateWindowW(L"MTBTimelineCanvas",L"",WS_CHILD|WS_VISIBLE|WS_BORDER,20,2776,540,132,w,reinterpret_cast<HMENU>(547),GetModuleHandleW(nullptr),nullptr);
 CreateWindowW(L"STATIC",L"Timeline (video, audio, subtitles)",WS_CHILD|WS_VISIBLE,20,2340,260,22,w,nullptr,nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Video scenes",WS_CHILD|WS_VISIBLE|WS_TABSTOP,290,2338,120,25,w,reinterpret_cast<HMENU>(316),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Import MP4",WS_CHILD|WS_VISIBLE|WS_TABSTOP,420,2338,140,25,w,reinterpret_cast<HMENU>(259),nullptr,nullptr);
 const auto timeline_button=[w](int id,const wchar_t* label,int x,int width){
  CreateWindowW(L"BUTTON",label,WS_CHILD|WS_VISIBLE|WS_TABSTOP,x,2370,width,26,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
 };
 timeline_button(250,L"Play",20,80);
 timeline_button(251,L"Pause",105,80);
 timeline_button(252,L"Stop",190,80);
 CreateWindowW(L"EDIT",L"0",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_NUMBER,290,2370,130,26,w,reinterpret_cast<HMENU>(253),nullptr,nullptr);
 timeline_button(254,L"Seek (ms)",430,130);
 CreateWindowW(L"BUTTON",L"Zoom -",WS_CHILD|WS_VISIBLE|WS_TABSTOP,20,2742,78,26,w,reinterpret_cast<HMENU>(541),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Zoom +",WS_CHILD|WS_VISIBLE|WS_TABSTOP,103,2742,78,26,w,reinterpret_cast<HMENU>(542),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Scroll <",WS_CHILD|WS_VISIBLE|WS_TABSTOP,186,2742,88,26,w,reinterpret_cast<HMENU>(543),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Scroll >",WS_CHILD|WS_VISIBLE|WS_TABSTOP,279,2742,88,26,w,reinterpret_cast<HMENU>(544),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Undo",WS_CHILD|WS_VISIBLE|WS_TABSTOP,372,2742,78,26,w,reinterpret_cast<HMENU>(545),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Redo",WS_CHILD|WS_VISIBLE|WS_TABSTOP,455,2742,78,26,w,reinterpret_cast<HMENU>(546),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,20,2405,540,22,w,reinterpret_cast<HMENU>(255),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_NOPREFIX,20,2430,540,65,w,reinterpret_cast<HMENU>(256),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Add selected asset to timeline",WS_CHILD|WS_VISIBLE,20,2500,270,24,w,reinterpret_cast<HMENU>(257),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Remove last timeline clip",WS_CHILD|WS_VISIBLE,300,2500,260,24,w,reinterpret_cast<HMENU>(258),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Import MP4 with audio",WS_CHILD|WS_VISIBLE,20,2530,180,24,w,reinterpret_cast<HMENU>(277),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Sync external WAV to video",WS_CHILD|WS_VISIBLE,206,2530,186,24,w,reinterpret_cast<HMENU>(278),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Append long recording",WS_CHILD|WS_VISIBLE,398,2530,162,24,w,reinterpret_cast<HMENU>(279),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Long recordings stream from disk; there is no size limit beyond the WAV format's own.",WS_CHILD|WS_VISIBLE|SS_NOPREFIX,20,2560,420,24,w,reinterpret_cast<HMENU>(280),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Cancel import",WS_CHILD|WS_VISIBLE|WS_DISABLED,450,2558,110,24,w,reinterpret_cast<HMENU>(281),nullptr,nullptr);
 CreateWindowW(L"SCROLLBAR",L"",WS_CHILD|WS_VISIBLE|SBS_HORZ,20,2590,540,18,w,reinterpret_cast<HMENU>(288),nullptr,nullptr);
 CreateWindowW(L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_VSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,20,2614,540,92,w,reinterpret_cast<HMENU>(282),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Split here",WS_CHILD|WS_VISIBLE,20,2712,100,24,w,reinterpret_cast<HMENU>(283),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Move here",WS_CHILD|WS_VISIBLE,125,2712,100,24,w,reinterpret_cast<HMENU>(284),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Trim start",WS_CHILD|WS_VISIBLE,230,2712,105,24,w,reinterpret_cast<HMENU>(285),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Trim end",WS_CHILD|WS_VISIBLE,340,2712,100,24,w,reinterpret_cast<HMENU>(286),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Remove clip",WS_CHILD|WS_VISIBLE,445,2712,115,24,w,reinterpret_cast<HMENU>(287),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Stage layers in this project",WS_CHILD|WS_VISIBLE,20,2925,540,22,w,nullptr,nullptr,nullptr);
 CreateWindowW(L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_VSCROLL|WS_HSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,20,2950,540,90,w,reinterpret_cast<HMENU>(270),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Stage objects: kind, x, y, width, height",WS_CHILD|WS_VISIBLE,20,3050,540,22,w,nullptr,nullptr,nullptr);
 {
  const auto kinds=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,20,3075,120,220,w,reinterpret_cast<HMENU>(261),nullptr,nullptr);
  for(auto label:{L"Ground",L"Pickup",L"Breakable",L"Platform",L"Door",L"Hazard"})SendMessageW(kinds,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
  SendMessageW(kinds,CB_SETCURSEL,0,0);
 }
 CreateWindowW(L"EDIT",L"0",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP,150,3075,90,24,w,reinterpret_cast<HMENU>(262),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"300",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP,250,3075,90,24,w,reinterpret_cast<HMENU>(263),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"200",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_NUMBER,350,3075,90,24,w,reinterpret_cast<HMENU>(264),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"40",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_NUMBER,450,3075,90,24,w,reinterpret_cast<HMENU>(265),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Add object",WS_CHILD|WS_VISIBLE,20,3105,170,24,w,reinterpret_cast<HMENU>(266),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Remove selected",WS_CHILD|WS_VISIBLE,200,3105,170,24,w,reinterpret_cast<HMENU>(267),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Add start point",WS_CHILD|WS_VISIBLE,380,3105,180,24,w,reinterpret_cast<HMENU>(268),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_NUMBER,20,3240,90,24,w,reinterpret_cast<HMENU>(273),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,120,3244,260,22,w,reinterpret_cast<HMENU>(274),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP,390,3240,80,24,w,reinterpret_cast<HMENU>(291),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP,480,3240,80,24,w,reinterpret_cast<HMENU>(292),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Save changes to selected",WS_CHILD|WS_VISIBLE,20,3270,220,24,w,reinterpret_cast<HMENU>(271),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Clear whole stage",WS_CHILD|WS_VISIBLE,250,3270,180,24,w,reinterpret_cast<HMENU>(272),nullptr,nullptr);
 // Opens the stage in its own window, where objects are dragged by the mouse.
 CreateWindowW(L"BUTTON",L"Stage view",WS_CHILD|WS_VISIBLE,440,3270,120,24,w,reinterpret_cast<HMENU>(315),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_NOPREFIX,20,3305,540,40,w,reinterpret_cast<HMENU>(275),nullptr,nullptr);
 // Editing controls: undo (Ctrl+Z), redo (Ctrl+Y), duplicate (Ctrl+D), the
 // active start point, nudging by the grid step and snapping to it.
 CreateWindowW(L"BUTTON",L"Undo",WS_CHILD|WS_VISIBLE|WS_DISABLED,20,3354,55,24,w,reinterpret_cast<HMENU>(293),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Redo",WS_CHILD|WS_VISIBLE|WS_DISABLED,80,3354,55,24,w,reinterpret_cast<HMENU>(294),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Duplicate",WS_CHILD|WS_VISIBLE,140,3354,80,24,w,reinterpret_cast<HMENU>(295),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Make start active",WS_CHILD|WS_VISIBLE,225,3354,120,24,w,reinterpret_cast<HMENU>(296),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"<",WS_CHILD|WS_VISIBLE,350,3354,26,24,w,reinterpret_cast<HMENU>(297),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L">",WS_CHILD|WS_VISIBLE,378,3354,26,24,w,reinterpret_cast<HMENU>(298),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"^",WS_CHILD|WS_VISIBLE,406,3354,26,24,w,reinterpret_cast<HMENU>(299),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"v",WS_CHILD|WS_VISIBLE,434,3354,26,24,w,reinterpret_cast<HMENU>(300),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"16",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_NUMBER,465,3354,40,24,w,reinterpret_cast<HMENU>(301),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Snap",WS_CHILD|WS_VISIBLE,508,3354,52,24,w,reinterpret_cast<HMENU>(302),nullptr,nullptr);
 // Text and dialogue band (3390-3950); the local Kokoro generator sits under it.
 CreateWindowW(L"STATIC",L"Dialogue lines: start ms, end ms, language, text",WS_CHILD|WS_VISIBLE,20,3400,540,22,w,nullptr,nullptr,nullptr);
 CreateWindowW(L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_VSCROLL|WS_HSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,20,3425,540,100,w,reinterpret_cast<HMENU>(303),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"0",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_NUMBER,20,3532,80,24,w,reinterpret_cast<HMENU>(304),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"2000",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_NUMBER,105,3532,80,24,w,reinterpret_cast<HMENU>(305),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"en",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP,190,3532,60,24,w,reinterpret_cast<HMENU>(306),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,255,3532,305,24,w,reinterpret_cast<HMENU>(307),nullptr,nullptr);
 SendDlgItemMessageW(w,307,EM_SETLIMITTEXT,4096,0);
 CreateWindowW(L"BUTTON",L"Add line",WS_CHILD|WS_VISIBLE|WS_TABSTOP,20,3562,100,24,w,reinterpret_cast<HMENU>(308),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Change selected",WS_CHILD|WS_VISIBLE|WS_TABSTOP,125,3562,130,24,w,reinterpret_cast<HMENU>(309),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Remove selected",WS_CHILD|WS_VISIBLE|WS_TABSTOP,260,3562,130,24,w,reinterpret_cast<HMENU>(310),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Start at playhead",WS_CHILD|WS_VISIBLE|WS_TABSTOP,395,3562,165,24,w,reinterpret_cast<HMENU>(311),nullptr,nullptr);
 // Voice Generator, free and offline: the voices built into Windows.
 {
  HWND voice_list=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,20,3592,230,200,w,reinterpret_cast<HMENU>(313),nullptr,nullptr);
  SendMessageW(voice_list,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Windows default voice"));
  windows_voice_ids={L"default"};
  for(const auto& voice:mtb::audio::WindowsSpeechProvider::voices()){
   SendMessageW(voice_list,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(voice.name.c_str()));
   windows_voice_ids.push_back(voice.id);
  }
  SendMessageW(voice_list,CB_SETCURSEL,0,0);
  CreateWindowW(L"BUTTON",L"Speak selected line",WS_CHILD|WS_VISIBLE|WS_TABSTOP,255,3592,155,24,w,reinterpret_cast<HMENU>(314),nullptr,nullptr);
  // Plays the voice already kept in the project, without speaking it again.
  CreateWindowW(L"BUTTON",L"Play kept voice",WS_CHILD|WS_VISIBLE|WS_TABSTOP,415,3592,145,24,w,reinterpret_cast<HMENU>(317),nullptr,nullptr);
 }
 CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_NOPREFIX,20,3622,540,30,w,reinterpret_cast<HMENU>(312),nullptr,nullptr);
 // Voice Generator workspace. Generation remains safely unavailable until a local
 // provider is configured; these controls are the real editable request surface.
 CreateWindowW(L"STATIC",L"Voice Generator — local speech synthesis",WS_CHILD|WS_VISIBLE,20,3660,540,22,w,nullptr,nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Text",WS_CHILD|WS_VISIBLE,20,3688,55,22,w,nullptr,nullptr,nullptr);
 CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL,20,3712,540,92,w,reinterpret_cast<HMENU>(510),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Language",WS_CHILD|WS_VISIBLE,20,3812,75,22,w,nullptr,nullptr,nullptr);
 HWND voice_language=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,100,3808,130,180,w,reinterpret_cast<HMENU>(511),nullptr,nullptr);
 for(const wchar_t* item:{L"English (US)",L"English (UK)",L"English (Australia)"})SendMessageW(voice_language,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(item));
 SendMessageW(voice_language,CB_SETCURSEL,0,0);
 CreateWindowW(L"STATIC",L"Voice",WS_CHILD|WS_VISIBLE,245,3812,45,22,w,nullptr,nullptr,nullptr);
 HWND voice_choice=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,295,3808,150,180,w,reinterpret_cast<HMENU>(512),nullptr,nullptr);
 for(const wchar_t* item:{L"af_heart",L"af_bella",L"am_adam",L"bf_emma",L"bm_george"})SendMessageW(voice_choice,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(item));
 SendMessageW(voice_choice,CB_SETCURSEL,0,0);
 CreateWindowW(L"STATIC",L"Speed",WS_CHILD|WS_VISIBLE,20,3845,50,22,w,nullptr,nullptr,nullptr);
 HWND voice_speed=CreateWindowW(TRACKBAR_CLASSW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|TBS_AUTOTICKS,75,3838,220,32,w,reinterpret_cast<HMENU>(513),nullptr,nullptr);
 SendMessageW(voice_speed,TBM_SETRANGE,TRUE,MAKELONG(50,200));SendMessageW(voice_speed,TBM_SETPOS,TRUE,100);
 CreateWindowW(L"BUTTON",L"Generate speech",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_DISABLED,310,3840,145,28,w,reinterpret_cast<HMENU>(514),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Local Kokoro provider is not yet configured. Generation is disabled; no online fallback is used.",WS_CHILD|WS_VISIBLE|SS_NOPREFIX,20,3880,540,38,w,reinterpret_cast<HMENU>(515),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Preview WAV",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_DISABLED,20,3922,110,26,w,reinterpret_cast<HMENU>(516),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Stop preview",WS_CHILD|WS_VISIBLE|WS_TABSTOP,140,3922,105,26,w,reinterpret_cast<HMENU>(518),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Save to project",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_DISABLED,255,3922,125,26,w,reinterpret_cast<HMENU>(517),nullptr,nullptr);
 std::vector<wchar_t> python_path(32768),worker_path(32768);
 const DWORD python_len=GetEnvironmentVariableW(L"MTBSTUDIOX_PYTHON",python_path.data(),32768);
 const DWORD worker_len=GetEnvironmentVariableW(L"MTBSTUDIOX_KOKORO_WORKER",worker_path.data(),32768);
 if(python_len>0&&python_len<32768&&worker_len>0&&worker_len<32768){
  kokoro_worker=std::make_shared<mtb::audio::kokoro::KokoroWorkerProcess>(python_path.data(),worker_path.data());
  EnableWindow(GetDlgItem(w,514),TRUE);
  SetDlgItemTextW(w,515,L"Local worker configured. Generate runs in the background; output preview/save integration is next.");
 }
 refresh_object_detail_label(w);
 CreateWindowW(L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_VSCROLL|WS_HSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,20,3135,540,100,w,reinterpret_cast<HMENU>(269),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Shared project asset browser",WS_CHILD|WS_VISIBLE,20,1880,550,22,w,nullptr,nullptr,nullptr);
 CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,20,1905,195,24,w,reinterpret_cast<HMENU>(230),nullptr,nullptr);
 HWND asset_kind_filter=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,225,1905,120,220,w,reinterpret_cast<HMENU>(240),nullptr,nullptr);
 for(const wchar_t* label:{L"All types",L"Character",L"Stage",L"Background",L"Animation",L"Audio",L"Effect",L"Tile Set",L"Building",L"Road",L"Vehicle",L"UI",L"Image",L"Video",L"Frame sequence"})SendMessageW(asset_kind_filter,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
 SendMessageW(asset_kind_filter,CB_SETCURSEL,0,0);
 HWND asset_sort_filter=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,355,1905,125,160,w,reinterpret_cast<HMENU>(241),nullptr,nullptr);
 for(const wchar_t* label:{L"Name A-Z",L"Name Z-A",L"ID ascending",L"ID descending"})SendMessageW(asset_sort_filter,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
 SendMessageW(asset_sort_filter,CB_SETCURSEL,0,0);
 CreateWindowW(L"BUTTON",L"Search",WS_CHILD|WS_VISIBLE,490,1905,80,24,w,reinterpret_cast<HMENU>(231),nullptr,nullptr);
 CreateWindowW(L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_VSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY|LBS_EXTENDEDSEL,20,1935,540,150,w,reinterpret_cast<HMENU>(232),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Import asset file",WS_CHILD|WS_VISIBLE,20,2240,200,24,w,reinterpret_cast<HMENU>(234),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Delete selected asset",WS_CHILD|WS_VISIBLE,20,2270,200,24,w,reinterpret_cast<HMENU>(236),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Delete selected items",WS_CHILD|WS_VISIBLE,20,2300,200,24,w,reinterpret_cast<HMENU>(244),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,230,2270,190,24,w,reinterpret_cast<HMENU>(237),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Rename selected",WS_CHILD|WS_VISIBLE,430,2270,130,24,w,reinterpret_cast<HMENU>(238),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Duplicate selected",WS_CHILD|WS_VISIBLE,430,2300,130,24,w,reinterpret_cast<HMENU>(239),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Import a PNG image or WAV audio file",WS_CHILD|WS_VISIBLE,230,2240,330,24,w,reinterpret_cast<HMENU>(235),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Previous",WS_CHILD|WS_VISIBLE,20,2090,90,24,w,reinterpret_cast<HMENU>(242),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Next",WS_CHILD|WS_VISIBLE,120,2090,90,24,w,reinterpret_cast<HMENU>(243),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Search to refresh assets",WS_CHILD|WS_VISIBLE,220,2090,340,24,w,reinterpret_cast<HMENU>(233),nullptr,nullptr);
 asset_thumbnail_window=CreateWindowW(L"MTBImagePreview",L"",WS_CHILD|WS_VISIBLE|WS_BORDER,20,2120,540,105,w,nullptr,GetModuleHandleW(nullptr),nullptr);
 CreateWindowW(L"BUTTON",L"Play test level",WS_CHILD|WS_VISIBLE,280,1840,220,24,w,reinterpret_cast<HMENU>(260),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Export stage ZIP",WS_CHILD|WS_VISIBLE,20,1840,220,24,w,reinterpret_cast<HMENU>(199),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Export portable stage",WS_CHILD|WS_VISIBLE,280,1810,220,24,w,reinterpret_cast<HMENU>(198),nullptr,nullptr);

 CreateWindowW(L"BUTTON",L"Save stage",WS_CHILD|WS_VISIBLE,20,1810,120,24,w,reinterpret_cast<HMENU>(196),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Load stage",WS_CHILD|WS_VISIBLE,150,1810,120,24,w,reinterpret_cast<HMENU>(197),nullptr,nullptr);

 CreateWindowW(L"STATIC",L"Layer / depth / X / Y",WS_CHILD|WS_VISIBLE,20,1755,250,20,w,nullptr,nullptr,nullptr);
 for(unsigned i=0;i<4;++i)CreateWindowW(L"EDIT",i?L"0":L"1",WS_CHILD|WS_VISIBLE|WS_BORDER,20+65*i,1780,60,24,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(189+i)),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Visible",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,285,1780,80,24,w,reinterpret_cast<HMENU>(193),nullptr,nullptr);CheckDlgButton(w,193,BST_CHECKED);
 CreateWindowW(L"BUTTON",L"Apply layer",WS_CHILD|WS_VISIBLE,370,1780,100,24,w,reinterpret_cast<HMENU>(194),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Remove",WS_CHILD|WS_VISIBLE,475,1780,80,24,w,reinterpret_cast<HMENU>(195),nullptr,nullptr);

 for(unsigned i=0;i<7;++i){const wchar_t* labels[]={L"Left",L"Right",L"Up",L"Down",L"Zoom +",L"Zoom -",L"Reset"};CreateWindowW(L"BUTTON",labels[i],WS_CHILD|WS_VISIBLE,20+75*i,1720,70,24,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(182+i)),nullptr,nullptr);}
 CreateWindowW(L"BUTTON",L"Import stage layer",WS_CHILD|WS_VISIBLE,20,1690,220,24,w,reinterpret_cast<HMENU>(180),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"0",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,250,1690,70,24,w,reinterpret_cast<HMENU>(181),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Depth 0-100",WS_CHILD|WS_VISIBLE,330,1690,150,24,w,nullptr,nullptr,nullptr);

 for(unsigned team=0;team<2;++team)CreateWindowW(L"BUTTON",team?L"Assign P2 roster asset":L"Assign P1 roster asset",WS_CHILD|WS_VISIBLE,20+270*team,1650,250,24,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(178+team)),nullptr,nullptr);
 try{auto p=config_path();if(!p.empty()){std::wstring text;if(mtb::text::read_utf8_file(p.parent_path()/L"fighter_roster.cfg",text)){std::wistringstream in(text);mtb::fighting::load_roster(in,roster_config);}}}catch(...){}

 CreateWindowW(L"STATIC",L"Animation ranges: idle / walk / run / attack (first, count)",WS_CHILD|WS_VISIBLE,20,1560,550,20,w,nullptr,nullptr,nullptr);
 for(unsigned team=0;team<2;++team){
 for(unsigned i=0;i<8;++i)CreateWindowW(L"EDIT",i%2?L"1":L"0",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,20+55*i,1585+30*team,50,24,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(animation_field_base+team*8+i)),nullptr,nullptr);
 CreateWindowW(L"BUTTON",team?L"Apply P2":L"Apply P1",WS_CHILD|WS_VISIBLE,465,1585+30*team,100,24,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(176+team)),nullptr,nullptr);
 }
 CreateWindowW(L"BUTTON",L"Import P2 sprite",WS_CHILD|WS_VISIBLE,20,1510,180,24,w,reinterpret_cast<HMENU>(152),nullptr,nullptr);
 for(unsigned i=0;i<3;++i)CreateWindowW(L"EDIT",i==2?L"100":L"1",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,210+65*i,1510,60,24,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(153+i)),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"P2 columns / rows / ms",WS_CHILD|WS_VISIBLE,210,1535,250,20,w,nullptr,nullptr,nullptr);

 for(unsigned i=0;i<2;++i){HWND bar=CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_OWNERDRAW,20+270*i,1480,250,20,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(150+i)),nullptr,nullptr);InvalidateRect(bar,nullptr,TRUE);}
 for(unsigned team=0;team<2;++team){
 HWND c=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,20+270*team,1450,130,180,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(146+team)),nullptr,nullptr);
 for(unsigned i=0;i<6;++i){auto name=L"Fighter "+std::to_wstring(i+1);SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));}SendMessageW(c,CB_SETCURSEL,0,0);
 CreateWindowW(L"BUTTON",team?L"P2 select":L"P1 select",WS_CHILD|WS_VISIBLE,155+270*team,1450,100,24,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(148+team)),nullptr,nullptr);
 }
 HWND team_format=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,20,1420,110,140,w,reinterpret_cast<HMENU>(144),nullptr,nullptr);
 for(const wchar_t* n:{L"1v1",L"3v3",L"6v6"})SendMessageW(team_format,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(n));SendMessageW(team_format,CB_SETCURSEL,0,0);
 CreateWindowW(L"BUTTON",L"Auto replacement",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,140,1420,170,24,w,reinterpret_cast<HMENU>(145),nullptr,nullptr);CheckDlgButton(w,145,BST_CHECKED);
 CreateWindowW(L"BUTTON",L"Stage finisher",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,320,1420,180,24,w,reinterpret_cast<HMENU>(289),nullptr,nullptr);CheckDlgButton(w,145,BST_CHECKED);
 CreateWindowW(L"BUTTON",L"Fighting test",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,20,1390,140,24,w,reinterpret_cast<HMENU>(142),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Fighting preview inactive",WS_CHILD|WS_VISIBLE,165,1390,400,24,w,reinterpret_cast<HMENU>(143),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Controller test: waiting",WS_CHILD|WS_VISIBLE,20,1340,550,48,w,reinterpret_cast<HMENU>(290),nullptr,nullptr);
 HWND axis=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,20,1310,100,160,w,reinterpret_cast<HMENU>(135),nullptr,nullptr);
 for(const wchar_t* n:{L"Left X",L"Left Y",L"Right X",L"Right Y"})SendMessageW(axis,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(n));
 SendMessageW(axis,CB_SETCURSEL,0,0);
 CreateWindowW(L"STATIC",L"Deadzone %",WS_CHILD|WS_VISIBLE,125,1296,100,14,w,nullptr,nullptr,nullptr);
 CreateWindowW(L"EDIT",L"5",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,125,1310,70,24,w,reinterpret_cast<HMENU>(136),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Invert axis",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,200,1310,100,24,w,reinterpret_cast<HMENU>(137),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Trigger %",WS_CHILD|WS_VISIBLE,305,1296,100,14,w,nullptr,nullptr,nullptr);
 CreateWindowW(L"EDIT",L"50",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,305,1310,65,24,w,reinterpret_cast<HMENU>(138),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Invert look Y",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,375,1310,110,24,w,reinterpret_cast<HMENU>(139),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Apply",WS_CHILD|WS_VISIBLE,490,1310,65,24,w,reinterpret_cast<HMENU>(140),nullptr,nullptr);
 const wchar_t* names[]={L"A / South",L"B / East",L"X / West",L"Y / North",L"LB",L"RB",L"L3",L"R3",L"Start",L"Select",L"D-pad Up",L"D-pad Down",L"D-pad Left",L"D-pad Right"};
 for(unsigned i=0;i<3;++i){
 HWND c=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,20+180*i,1272,170,220,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(132+i)),nullptr,nullptr);
 if(i==0){for(const wchar_t* p:{L"Player 1",L"Player 2",L"Player 3",L"Player 4"})SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(p));SendMessageW(c,CB_SETCURSEL,0,0);}
 else{for(auto name:names)SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));CreateWindowW(L"STATIC",i==1?L"Walk button":L"Attack button",WS_CHILD|WS_VISIBLE,20+180*i,1250,170,20,w,nullptr,nullptr,nullptr);}
 }
#ifdef MTB_ENABLE_SDL3
 if(sdl_devices.start()){
 try {auto p=config_path();if(!p.empty()){std::ifstream mappings(p.parent_path()/L"gamecontrollerdb.txt");if(mappings)sdl_devices.load_mappings(mappings);}}catch(...){}
 }
#endif
 for(unsigned i=0;i<4;++i){
 int x=20+140*i;
 std::wstring label=L"P"+std::to_wstring(i+1)+L" provider";
 CreateWindowW(L"STATIC",label.c_str(),WS_CHILD|WS_VISIBLE,x,1198,135,20,w,nullptr,nullptr,nullptr);
 HWND c=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,x,1218,135,160,w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(128+i)),nullptr,nullptr);
 if(c){for(const wchar_t* name:{L"Automatic",L"XInput",L"SDL",L"Custom HID",L"Disabled"})SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));SendMessageW(c,CB_SETCURSEL,0,0);}
 }
 for(auto& profile:controller_profiles)for(auto& axis:profile.axes)axis={0,2048,4095,0.05,false};
 try{auto p=config_path();if(!p.empty()){std::ifstream in(p.parent_path()/L"controllers.cfg");if(in)mtb::input::load_profiles(in,controller_profiles);}}catch(...){}
 for(unsigned i=0;i<4;++i){custom_calibration[i]=controller_profiles[i].axes;player_providers.select(i,controller_profiles[i].provider);SendDlgItemMessageW(w,128+i,CB_SETCURSEL,static_cast<WPARAM>(controller_profiles[i].provider),0);}
 try{auto p=config_path();if(!p.empty()){std::ifstream in(p.parent_path()/L"fighter_animation.cfg");if(in)mtb::fighting::load_animation_config(in,fighter_config);}}catch(...){}
 for(unsigned team=0;team<2;++team)for(unsigned i=0;i<4;++i){SetDlgItemInt(w,animation_field_base+team*8+i*2,fighter_config[team][i].first,FALSE);SetDlgItemInt(w,animation_field_base+1+team*8+i*2,fighter_config[team][i].count,FALSE);}
 refresh_remap(w,0);refresh_calibration(w);
 CreateWindowW(L"BUTTON",L"Custom HID (vendor FF00/1)",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,20,1170,300,24,w,reinterpret_cast<HMENU>(127),nullptr,nullptr);
 input_diagnostics=CreateWindowW(L"STATIC",L"Controllers: scanning",WS_CHILD|WS_VISIBLE,20,1145,550,24,w,nullptr,nullptr,nullptr);
 SetTimer(w,3,10,nullptr);
 SetTimer(w,4,60000,nullptr);refresh_timeline(w); // one-minute project recovery checkpoint
 // The panel manager, as it was left last time, on the screens that are here now.
 try{
  const auto p=config_path();
  if(!p.empty()){
   std::ifstream in(p.parent_path()/L"hdr_preview.cfg");std::string value;
   hdr_opt_in=std::getline(in,value)&&value=="1";
  }
 }catch(...){hdr_opt_in=false;}
 build_menu(w);
 snapshot_children(w);
 {
  std::vector<HWND> buttons;
  for(const auto& child:window_children){
   wchar_t name[32]{};
   if(GetClassNameW(child.window,name,32)&&!lstrcmpiW(name,L"BUTTON"))buttons.push_back(child.window);
  }
  app_theme::own_buttons(buttons);
 }
 app_theme::dark_title_bar(w);
 // Studio layout controls, created after the snapshot so they are placed by
 // the studio layout rather than as classic controls.
 {
  const auto pages=mtb::app::studio::pages(panel_sections);
  int unplaced=0;   // apply_studio_layout places these for the window's size
  studio_brand=CreateWindowW(L"STATIC",L"MTBStudioX Pro",WS_CHILD|SS_NOPREFIX,unplaced,unplaced,unplaced,unplaced,w,nullptr,nullptr,nullptr);
  studio_workspace_label=CreateWindowW(L"STATIC",L"WORKSPACE",WS_CHILD|SS_NOPREFIX,unplaced,unplaced,unplaced,unplaced,w,nullptr,nullptr,nullptr);
  for(std::size_t i=0;i<pages.size();++i)
   studio_nav.push_back(CreateWindowW(L"BUTTON",mtb::app::studio::page_title(pages[i]),WS_CHILD|BS_OWNERDRAW,unplaced,unplaced,unplaced,unplaced,w,
     reinterpret_cast<HMENU>(static_cast<INT_PTR>(studio_nav_base+i)),nullptr,nullptr));
  for(std::size_t i=1;i<pages.size();++i)
   studio_tiles.push_back(CreateWindowW(L"BUTTON",mtb::app::studio::page_title(pages[i]),WS_CHILD|BS_OWNERDRAW,unplaced,unplaced,unplaced,unplaced,w,
     reinterpret_cast<HMENU>(static_cast<INT_PTR>(studio_tile_base+i-1)),nullptr,nullptr));
  studio_inspector_label=CreateWindowW(L"STATIC",L"INSPECTOR",WS_CHILD|SS_NOPREFIX,unplaced,unplaced,unplaced,unplaced,w,nullptr,nullptr,nullptr);
  studio_inspector=CreateWindowW(L"STATIC",L"",WS_CHILD|SS_NOPREFIX|SS_LEFT,unplaced,unplaced,unplaced,unplaced,w,
     reinterpret_cast<HMENU>(static_cast<INT_PTR>(studio_inspector_id)),nullptr,nullptr);
  if(HFONT font=reinterpret_cast<HFONT>(SendMessageW(w,WM_GETFONT,0,0))){
   for(HWND h:studio_nav)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
  }
 }
 load_panel_layout();
 apply_panel_layout(w,0);
 refresh_menu(w);
 hardware=mtb::settings::detect_windows();
 // CPU, RAM, adapters and NPU are detected off the UI thread; the NPU
 // capability is set from that result in collect_hardware().
 hardware_detection=std::async(std::launch::async,[]{return mtb::system::detect_system();});
 mtb::register_dx12(engines,dx12,hardware.dx12);
 try {auto p=config_path();if(!p.empty()){std::ifstream in(p);mtb::settings::load(in,preferences);}}catch(...){}
 if(!hybrid_engine.configure(preferences)){
  MessageBoxW(w,L"Hybrid Engine rejected the saved settings; defaults will be used.",L"Hybrid Engine",MB_OK|MB_ICONWARNING);
  preferences=mtb::settings::Preferences{};
  hybrid_engine.configure(preferences);
 }
 mtb::sim_make::ProjectSetup initial_project;
 initial_project.project_name="Untitled Project";
 initial_project.engine=sim_make_engines.selected();
 initial_project.physics=preferences.physics==mtb::settings::Physics::PhysX?mtb::stage::PhysicsProvider::PhysX:mtb::stage::PhysicsProvider::MTBX;
 initial_project.online_enabled=preferences.online;
 if(!hybrid_engine.create_project(initial_project)){
  MessageBoxW(w,L"Hybrid Engine project session could not be initialized.",L"Hybrid Engine",MB_OK|MB_ICONERROR);
  return -1;
 }
 reset_clone_mode(w,false);
 const wchar_t* graphics[]={L"DirectX 12 (requested)",L"Vulkan (not connected)",L"OpenGL (not connected)"};
 const wchar_t* physics[]={L"MTBX V1 (not connected)",L"MTBX V2 Pro (not connected)",L"MTBX V3 Evolution (not connected)",L"PhysX (not connected)"};
 const wchar_t* compute[]={L"Automatic",L"CPU",L"GPU",L"NPU"};
 const wchar_t* online[]={L"Offline",L"Online optional"};
 controls[0]=combo(w,20,L"Graphics API",graphics,3);controls[1]=combo(w,60,L"Physics provider",physics,4);controls[2]=combo(w,100,L"Compute preference",compute,4);controls[3]=combo(w,140,L"Connectivity",online,2);
 SendMessageW(controls[0],CB_SETCURSEL,static_cast<int>(preferences.graphics),0);
 SendMessageW(controls[1],CB_SETCURSEL,static_cast<int>(preferences.physics),0);
 SendMessageW(controls[2],CB_SETCURSEL,static_cast<int>(preferences.compute),0);
 SendMessageW(controls[3],CB_SETCURSEL,preferences.online?1:0,0);
 CreateWindowW(L"BUTTON",L"Performance monitoring",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,20,166,240,24,w,reinterpret_cast<HMENU>(101),nullptr,nullptr);
 monitoring=preferences.monitoring;
 CheckDlgButton(w,101,monitoring?BST_CHECKED:BST_UNCHECKED);
 interval_control=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,290,166,180,140,w,reinterpret_cast<HMENU>(102),nullptr,nullptr);
 for(auto label:{L"0.5 seconds",L"1 second",L"2 seconds",L"5 seconds"})SendMessageW(interval_control,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
 const double startup_intervals[]={0.5,1.0,2.0,5.0};
 sample_seconds=startup_intervals[preferences.interval];
 SendMessageW(interval_control,CB_SETCURSEL,preferences.interval,0);
 CreateWindowW(L"BUTTON",L"Export CSV",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,480,166,120,24,w,reinterpret_cast<HMENU>(103),nullptr,nullptr);
 status_label=CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,20,395,580,55,w,nullptr,nullptr,nullptr);
 hybrid_engine.set_audio_backend(&wasapi_audio_backend);
  audio_event_control=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,330,275,170,220,w,reinterpret_cast<HMENU>(172),nullptr,nullptr);
  for(const wchar_t* event_name:{L"Fighting strike",L"Fighting finisher",L"Fighting stage hazard",L"Fighting combo",L"Fighting block",L"Fighting damage",L"Platformer jump",L"Platformer land",L"Platformer collect",L"Platformer transform",L"Platformer ability",L"Platformer enemy hit",L"Horror door",L"Horror threat",L"Horror ambience",L"Horror footstep",L"Horror item pickup",L"Horror puzzle",L"Horror heartbeat",L"Horror enemy attack",L"SIM MAKE transit",L"SIM MAKE construction",L"SIM MAKE alert",L"SIM MAKE station",L"SIM MAKE vehicle",L"SIM MAKE budget alert",L"SIM MAKE milestone",L"UI confirm",L"UI cancel"})SendMessageW(audio_event_control,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(event_name));
  SendMessageW(audio_event_control,CB_SETCURSEL,0,0);
  CreateWindowW(L"BUTTON",L"Import WAV sound",WS_CHILD|WS_VISIBLE,20,305,160,24,w,reinterpret_cast<HMENU>(171),nullptr,nullptr);
 audio_device_control=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,20,275,300,160,w,reinterpret_cast<HMENU>(170),nullptr,nullptr);
 {
  const auto devices=hybrid_engine.audio().devices();
  int selected=-1;
  for(std::size_t i=0;i<devices.size();++i){
   const auto& device=devices[i];
   std::wstring label(device.name.begin(),device.name.end());
   if(device.is_default)label+=L" (Default)";
   SendMessageW(audio_device_control,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
   if(device.is_default)selected=static_cast<int>(i);
  }
  if(selected<0&&!devices.empty())selected=0;
  if(selected>=0){
   SendMessageW(audio_device_control,CB_SETCURSEL,selected,0);
   const auto& device=devices[static_cast<std::size_t>(selected)];
   auto audio_format=device.preferred;audio_format.frames_per_buffer=480;
   if(hybrid_engine.configure_audio_output(device.id,audio_format)&&hybrid_engine.start_audio())
    SetWindowTextW(status_label,L"Hybrid Engine ready. Windows audio output connected.");
   else SetWindowTextW(status_label,L"Hybrid Engine ready. Audio output could not be started.");
  }else SetWindowTextW(status_label,L"Hybrid Engine ready. No active audio output device found.");
 }
 hybrid_engine.start_graphics();
 if(dx12.active())start_resize_pipeline();
 graph_window=CreateWindowW(L"MTBFrameGraph",L"",WS_CHILD|WS_VISIBLE|WS_BORDER,20,715,580,90,w,nullptr,GetModuleHandleW(nullptr),nullptr);
 viewport_window=CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,20,465,580,240,w,nullptr,nullptr,nullptr);
 if(viewport_window&&dx12.active()&&viewport.start(dx12,viewport_window,580,240))frame_ok=viewport.clear_frame(dx12,monitoring);
 if(frame_ok){sample_start=std::chrono::steady_clock::now();SetTimer(w,1,16,nullptr);}
 refresh_status();
 CreateWindowW(L"STATIC",L"Hybrid Engine",WS_CHILD|WS_VISIBLE,20,190,125,24,w,nullptr,nullptr,nullptr);
 sim_make_engine_control=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,145,190,255,160,w,reinterpret_cast<HMENU>(141),nullptr,nullptr);
 for(const auto& engine:mtb::sim_make::engines)SendMessageW(sim_make_engine_control,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(engine_name(engine.id).c_str()));
 SendMessageW(sim_make_engine_control,CB_SETCURSEL,static_cast<int>(sim_make_engines.selected()),0);
  CreateWindowW(L"STATIC",L"Project name",WS_CHILD|WS_VISIBLE,20,220,120,24,w,nullptr,nullptr,nullptr);
  project_name_control=CreateWindowW(L"EDIT",L"Untitled Project",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,145,220,255,24,w,nullptr,nullptr,nullptr);
  CreateWindowW(L"BUTTON",L"Create project",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,410,220,190,24,w,reinterpret_cast<HMENU>(159),nullptr,nullptr);
  CreateWindowW(L"BUTTON",L"Save project",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,20,245,140,24,w,reinterpret_cast<HMENU>(160),nullptr,nullptr);
  CreateWindowW(L"BUTTON",L"Load project",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,170,245,140,24,w,reinterpret_cast<HMENU>(161),nullptr,nullptr);
  CreateWindowW(L"BUTTON",L"Recover autosave",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,320,245,160,24,w,reinterpret_cast<HMENU>(162),nullptr,nullptr);
   CreateWindowW(L"BUTTON",L"Ray tracing status",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,410,192,190,26,w,reinterpret_cast<HMENU>(110),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Character preview",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,20,335,200,26,w,reinterpret_cast<HMENU>(112),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Character builder",WS_CHILD|WS_VISIBLE,470,335,130,26,w,reinterpret_cast<HMENU>(276),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Grid C/R/ms",WS_CHILD|WS_VISIBLE,230,335,85,26,w,nullptr,nullptr,nullptr);
 CreateWindowW(L"EDIT",L"1",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,320,335,40,26,w,reinterpret_cast<HMENU>(113),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"1",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,365,335,40,26,w,reinterpret_cast<HMENU>(114),nullptr,nullptr);
 CreateWindowW(L"EDIT",L"100",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,410,335,50,26,w,reinterpret_cast<HMENU>(115),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Play",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,20,365,70,25,w,reinterpret_cast<HMENU>(116),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Pause",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,95,365,70,25,w,reinterpret_cast<HMENU>(117),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Stop",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,170,365,70,25,w,reinterpret_cast<HMENU>(118),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Speed",WS_CHILD|WS_VISIBLE,250,365,55,25,w,nullptr,nullptr,nullptr);
 HWND speed_control=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,310,365,110,160,w,reinterpret_cast<HMENU>(119),nullptr,nullptr);
 for(auto label:{L"0.25x",L"0.5x",L"1x",L"2x",L"4x"})SendMessageW(speed_control,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
 SendMessageW(speed_control,CB_SETCURSEL,2,0);
 CreateWindowW(L"BUTTON",L"Loop",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,425,365,70,25,w,reinterpret_cast<HMENU>(120),nullptr,nullptr);
 CheckDlgButton(w,120,BST_CHECKED);
 CreateWindowW(L"BUTTON",L"<",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,500,365,30,25,w,reinterpret_cast<HMENU>(121),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L">",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,535,365,30,25,w,reinterpret_cast<HMENU>(122),nullptr,nullptr);
 CreateWindowW(L"SCROLLBAR",L"",WS_CHILD|WS_VISIBLE|SBS_HORZ,20,1085,215,22,w,reinterpret_cast<HMENU>(124),nullptr,nullptr);
 CreateWindowW(L"STATIC",L"Directions",WS_CHILD|WS_VISIBLE,20,1115,95,25,w,nullptr,nullptr,nullptr);
 HWND facing_count=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,115,1115,75,130,w,reinterpret_cast<HMENU>(125),nullptr,nullptr);
 for(auto label:{L"1",L"4",L"8"})SendMessageW(facing_count,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
 SendMessageW(facing_count,CB_SETCURSEL,0,0);
 CreateWindowW(L"STATIC",L"Facing",WS_CHILD|WS_VISIBLE,210,1115,60,25,w,nullptr,nullptr,nullptr);
 HWND facing_pick=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,270,1115,90,180,w,reinterpret_cast<HMENU>(126),nullptr,nullptr);
 SendMessageW(facing_pick,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"0"));
 SendMessageW(facing_pick,CB_SETCURSEL,0,0);
 CreateWindowW(L"STATIC",L"Frame: -",WS_CHILD|WS_VISIBLE,245,1085,185,26,w,reinterpret_cast<HMENU>(123),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Retry renderer",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,190,305,160,26,w,reinterpret_cast<HMENU>(111),nullptr,nullptr);
 image_preview=CreateWindowW(L"MTBImagePreview",L"",WS_CHILD|WS_VISIBLE|WS_BORDER,20,895,580,180,w,nullptr,GetModuleHandleW(nullptr),nullptr);
 resolution_control=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,20,855,180,220,w,reinterpret_cast<HMENU>(106),nullptr,nullptr);
 for(auto label:{L"720p",L"1080p",L"1440p",L"4K",L"8K",L"10K",L"12K",L"Custom"})SendMessageW(resolution_control,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
 SendMessageW(resolution_control,CB_SETCURSEL,1,0);
 width_control=CreateWindowW(L"EDIT",L"1920",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,210,855,90,26,w,nullptr,nullptr,nullptr);
 height_control=CreateWindowW(L"EDIT",L"1080",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,310,855,90,26,w,nullptr,nullptr,nullptr);
 EnableWindow(width_control,FALSE);EnableWindow(height_control,FALSE);
 CreateWindowW(L"BUTTON",L"Resize image",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,420,855,180,28,w,reinterpret_cast<HMENU>(107),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Cancel result",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,440,1085,160,26,w,reinterpret_cast<HMENU>(109),nullptr,nullptr);
 EnableWindow(GetDlgItem(w,109),FALSE);
 CreateWindowW(L"BUTTON",L"Export PNG",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,440,815,160,28,w,reinterpret_cast<HMENU>(108),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Import image",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,280,815,150,28,w,reinterpret_cast<HMENU>(105),nullptr,nullptr);
 CreateWindowW(L"BUTTON",L"Test selected upscaler",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,20,815,240,28,w,reinterpret_cast<HMENU>(104),nullptr,nullptr);
 return 0;}
 if(m==WM_COMMAND&&LOWORD(a)==516&&HIWORD(a)==BN_CLICKED){
  if(kokoro_last_wav.empty()){SetDlgItemTextW(w,515,L"No generated WAV is available.");return 0;}
  if(!PlaySoundW(reinterpret_cast<LPCWSTR>(kokoro_last_wav.data()),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT))
   SetDlgItemTextW(w,515,L"WAV preview could not start.");
  else SetDlgItemTextW(w,515,L"Playing generated WAV preview.");
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==518&&HIWORD(a)==BN_CLICKED){
  PlaySoundW(nullptr,nullptr,0);SetDlgItemTextW(w,515,L"Audio preview stopped.");return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==517&&HIWORD(a)==BN_CLICKED){
  if(kokoro_last_wav.empty()){SetDlgItemTextW(w,515,L"Generate speech before saving.");return 0;}
  if(active_project_file.empty()||!hybrid_project_session.open()){
   SetDlgItemTextW(w,515,L"Save or open a project before saving generated audio.");return 0;
  }
  const auto saved=mtb::audio::GeneratedAudioAssetCommit::commit(
    hybrid_project_session,active_project_file.parent_path(),"Generated voice",kokoro_last_wav);
  if(!saved){SetDlgItemTextW(w,515,L"Generated audio could not be added to the project AssetCatalog.");return 0;}
  if(!save_open_project(w)){
   SetDlgItemTextW(w,515,L"Audio asset was added, but project persistence failed. Retry Save Project.");return 0;
  }
  SetDlgItemTextW(w,515,saved.reused_existing?L"Existing identical audio reused and project saved.":L"Generated WAV saved to project Assets/Audio and project saved.");
  SendMessageW(w,WM_COMMAND,MAKEWPARAM(231,BN_CLICKED),0);return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==514&&HIWORD(a)==BN_CLICKED){
  if(!kokoro_worker){SetDlgItemTextW(w,515,L"Set MTBSTUDIOX_PYTHON and MTBSTUDIOX_KOKORO_WORKER to local file paths.");return 0;}
  std::vector<wchar_t> text_buffer(100001);wchar_t* const text=text_buffer.data();const int chars=GetDlgItemTextW(w,510,text,100001);
  if(chars<=0||chars>100000){SetDlgItemTextW(w,515,L"Enter text (1–100000 characters).");return 0;}
  const int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,chars,nullptr,0,nullptr,nullptr);
  if(bytes<=0){SetDlgItemTextW(w,515,L"Text contains invalid Unicode.");return 0;}
  mtb::audio::kokoro::KokoroSynthesisRequest request;
  request.text.resize(static_cast<std::size_t>(bytes));
  if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,chars,request.text.data(),bytes,nullptr,nullptr)!=bytes){SetDlgItemTextW(w,515,L"Text conversion failed.");return 0;}
  const int lang=static_cast<int>(SendMessageW(GetDlgItem(w,511),CB_GETCURSEL,0,0));
  request.language=lang==1?"b":lang==2?"a":"a";
  const int voice=static_cast<int>(SendMessageW(GetDlgItem(w,512),CB_GETCURSEL,0,0));
  const char* voices[]={"af_heart","af_bella","am_adam","bf_emma","bm_george"};
  if(voice<0||voice>=5){SetDlgItemTextW(w,515,L"Select a voice.");return 0;}
  request.voice=voices[voice];
  request.speed=static_cast<float>(SendMessageW(GetDlgItem(w,513),TBM_GETPOS,0,0))/100.0F;
  request.relative_output_path="Audio/generated.wav";
  if(!kokoro_async_job.start(kokoro_worker,std::move(request))){SetDlgItemTextW(w,515,L"A speech job is already running or the request is invalid.");return 0;}
  EnableWindow(GetDlgItem(w,514),FALSE);SetDlgItemTextW(w,515,L"Generating speech locally...");
  SetTimer(w,514,200,nullptr);return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==239&&HIWORD(a)==BN_CLICKED){
  const auto list=GetDlgItem(w,232);const auto index=SendMessageW(list,LB_GETCURSEL,0,0);
  if(index==LB_ERR){SetDlgItemTextW(w,235,L"Select an asset first.");return 0;}
  const auto id=SendMessageW(list,LB_GETITEMDATA,index,0);if(id==LB_ERR)return 0;
  wchar_t name[129]{};int length=GetDlgItemTextW(w,237,name,129);
  if(length<=0){
   const auto* selected=hybrid_project_session.assets().find(static_cast<std::uint64_t>(id));
   if(!selected)return 0;
   const auto suggestion=selected->logical_name+" Copy";
   const int needed=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,suggestion.data(),static_cast<int>(suggestion.size()),name,128);
   if(needed<=0||needed>=129){SetDlgItemTextW(w,235,L"Enter a duplicate name.");return 0;}
   name[needed]=L'\0';length=needed;
  }
  const int needed=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,length,nullptr,0,nullptr,nullptr);
  if(needed<=0||needed>512){SetDlgItemTextW(w,235,L"Name contains invalid characters.");return 0;}
  std::string utf8(static_cast<std::size_t>(needed),'\0');
  if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,length,utf8.data(),needed,nullptr,nullptr)!=needed)return 0;
  std::uint64_t duplicate_id=0;
  if(!hybrid_engine.duplicate_project_asset(static_cast<std::uint64_t>(id),utf8,duplicate_id)){
   SetDlgItemTextW(w,235,L"Duplicate failed. Check project folder and asset state.");return 0;
  }
  SendMessageW(w,WM_COMMAND,MAKEWPARAM(231,BN_CLICKED),0);
  SetDlgItemTextW(w,235,L"Asset duplicated with an independent file and new ID.");return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==238&&HIWORD(a)==BN_CLICKED){
  const auto list=GetDlgItem(w,232);const auto index=SendMessageW(list,LB_GETCURSEL,0,0);
  if(index==LB_ERR){SetDlgItemTextW(w,235,L"Select an asset first.");return 0;}
  const auto id=SendMessageW(list,LB_GETITEMDATA,index,0);if(id==LB_ERR)return 0;
  wchar_t name[129]{};const int length=GetDlgItemTextW(w,237,name,129);
  if(length<=0||length>128){SetDlgItemTextW(w,235,L"Enter a name (1–128 characters).");return 0;}
  const int needed=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,length,nullptr,0,nullptr,nullptr);
  if(needed<=0||needed>512){SetDlgItemTextW(w,235,L"Name contains invalid characters.");return 0;}
  std::string utf8(static_cast<std::size_t>(needed),'\0');
  if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,length,utf8.data(),needed,nullptr,nullptr)!=needed||
     !hybrid_engine.rename_project_asset(static_cast<std::uint64_t>(id),utf8)){
   SetDlgItemTextW(w,235,L"Rename failed. Check the name and asset state.");return 0;
  }
  SendMessageW(w,WM_COMMAND,MAKEWPARAM(231,BN_CLICKED),0);
  SetDlgItemTextW(w,235,L"Asset renamed. Stable ID and file references preserved.");return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==244&&HIWORD(a)==BN_CLICKED){
  const auto list=GetDlgItem(w,232);
  const auto count=SendMessageW(list,LB_GETSELCOUNT,0,0);
  if(count<=0){SetDlgItemTextW(w,235,L"Select one or more assets first.");return 0;}
  std::vector<int> selected(static_cast<std::size_t>(count));
  if(SendMessageW(list,LB_GETSELITEMS,selected.size(),reinterpret_cast<LPARAM>(selected.data()))!=count)return 0;
  if(MessageBoxW(w,L"Delete all selected assets and their project files? Assets used by timeline clips or bound to sound events will be skipped.",L"Delete selected assets",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return 0;
  unsigned removed=0,skipped=0;
  for(const auto index:selected){
   const auto id=SendMessageW(list,LB_GETITEMDATA,index,0);
   if(id==LB_ERR||hybrid_engine.project_asset_in_use(static_cast<std::uint64_t>(id))){++skipped;continue;}
   if(timeline_audio.stop(),hybrid_engine.remove_project_asset(static_cast<std::uint64_t>(id)))++removed;else ++skipped;
  }
  SendMessageW(w,WM_COMMAND,MAKEWPARAM(231,BN_CLICKED),0);
  const auto status=std::to_wstring(removed)+L" deleted; "+std::to_wstring(skipped)+L" skipped (referenced or unavailable).";
  SetDlgItemTextW(w,235,status.c_str());return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==236&&HIWORD(a)==BN_CLICKED){
  const auto list=GetDlgItem(w,232);const auto index=SendMessageW(list,LB_GETCURSEL,0,0);
  if(index==LB_ERR){SetDlgItemTextW(w,235,L"Select an asset first.");return 0;}
  const auto id=SendMessageW(list,LB_GETITEMDATA,index,0);
  if(id==LB_ERR)return 0;
  if(hybrid_engine.project_asset_in_use(static_cast<std::uint64_t>(id))){
   SetDlgItemTextW(w,235,L"Asset not deleted: remove the timeline clips or sound-event bindings that use it first.");return 0;
  }
  if(MessageBoxW(w,L"Delete this asset and its project file? Assets used by timeline clips or bound to sound events cannot be deleted.",L"Delete project asset",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return 0;
  timeline_audio.stop();
  if(!hybrid_engine.remove_project_asset(static_cast<std::uint64_t>(id))){
   SetDlgItemTextW(w,235,L"Asset not deleted: it may be referenced, pending, or outside the project folder.");return 0;
  }
  SendMessageW(w,WM_COMMAND,MAKEWPARAM(231,BN_CLICKED),0);
  SetDlgItemTextW(w,235,L"Asset and project file deleted.");return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==232&&HIWORD(a)==LBN_SELCHANGE){
  const auto list=GetDlgItem(w,232);const auto index=SendMessageW(list,LB_GETCURSEL,0,0);
  asset_browser_thumb={};
  if(index!=LB_ERR){
   const auto id=SendMessageW(list,LB_GETITEMDATA,index,0);
   const auto* asset=id==LB_ERR?nullptr:hybrid_project_session.assets().find(static_cast<std::uint64_t>(id));
   if(asset&&asset->state==mtb::sim_make::AssetState::Imported&&asset->kind!=mtb::sim_make::AssetKind::Audio&&!active_project_file.empty()){
    const auto path=active_project_file.parent_path()/mtb::utf8_path(asset->relative_source);
    MEMORYSTATUSEX memory{};memory.dwLength=sizeof(memory);mtb::RgbaImage decoded;
    const auto hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if((SUCCEEDED(hr)||hr==RPC_E_CHANGED_MODE)&&GlobalMemoryStatusEx(&memory)){
     {Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
      if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))&&
       mtb::load_image_bounded(factory.Get(),path.c_str(),memory.ullAvailPhys,64ull*1024ull*1024ull,decoded))make_thumb(decoded,asset_browser_thumb);}
     if(SUCCEEDED(hr))CoUninitialize();
    }
   }
  }
  if(asset_thumbnail_window)InvalidateRect(asset_thumbnail_window,nullptr,TRUE);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==232&&HIWORD(a)==LBN_DBLCLK){
  if(active_project_file.empty()||resizing||character_mode){SetDlgItemTextW(w,235,L"Save project and exit character preview or processing first.");return 0;}
  const auto list=GetDlgItem(w,232);const auto index=SendMessageW(list,LB_GETCURSEL,0,0);if(index==LB_ERR)return 0;
  const auto id=SendMessageW(list,LB_GETITEMDATA,index,0);if(id==LB_ERR)return 0;
  const auto* asset=hybrid_project_session.assets().find(static_cast<std::uint64_t>(id));
  if(!asset||asset->state!=mtb::sim_make::AssetState::Imported)return 0;
  const auto path=active_project_file.parent_path()/mtb::utf8_path(asset->relative_source);
  if(asset->kind==mtb::sim_make::AssetKind::Audio){
   std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in){SetDlgItemTextW(w,235,L"Audio asset file not found.");return 0;}
   const auto length=in.tellg();if(length<12||length>static_cast<std::streamoff>(128ull*1024ull*1024ull)){SetDlgItemTextW(w,235,L"Audio asset size invalid.");return 0;}
   std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));in.seekg(0);
   if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))||
      !hybrid_engine.load_voice_line_asset(static_cast<std::uint64_t>(id),bytes)){
    SetDlgItemTextW(w,235,L"Audio decode failed; previous voice line preserved.");return 0;
   }
   const auto voice=hybrid_engine.play_voice_line();
   SetDlgItemTextW(w,235,voice.valid()?L"Voice line loaded and playing.":L"Voice line loaded; playback could not start.");
   return 0;
  }
  MEMORYSTATUSEX memory{};memory.dwLength=sizeof(memory);
  mtb::RgbaImage decoded;
  const auto hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  if(FAILED(hr)&&hr!=RPC_E_CHANGED_MODE)return 0;
  bool ok=false;
  {Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
   if(GlobalMemoryStatusEx(&memory)&&SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))
    ok=mtb::load_image_bounded(factory.Get(),path.c_str(),memory.ullAvailPhys,imported_image.pixels.size()+resized_image.pixels.size(),decoded);}
  if(SUCCEEDED(hr))CoUninitialize();
  if(!ok){SetDlgItemTextW(w,235,L"Preview decode failed; previous image retained.");return 0;}
  imported_image=std::move(decoded);resized_image={};processed_thumb={};make_thumb(imported_image,original_thumb);
  InvalidateRect(image_preview,nullptr,TRUE);
  SetDlgItemTextW(w,235,L"Image loaded into editor preview.");return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==234&&HIWORD(a)==BN_CLICKED){
  if(active_project_file.empty()){SetDlgItemTextW(w,235,L"Save the project first.");return 0;}
  auto& pipeline=hybrid_engine.asset_imports();
  if(pipeline.busy()){SetDlgItemTextW(w,235,L"Import already running.");return 0;}
  std::vector<wchar_t> file(32768,0);OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;
  dialog.lpstrFile=file.data();dialog.nMaxFile=static_cast<DWORD>(file.size());dialog.lpstrFilter=L"PNG or WAV\0*.png;*.wav\0\0";dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
  if(!GetOpenFileNameW(&dialog))return 0;
  const std::filesystem::path source(file.data());auto ext=source.extension().wstring();
  std::transform(ext.begin(),ext.end(),ext.begin(),[](wchar_t c){return c>=L'A'&&c<=L'Z'?c+32:c;});
  if(ext!=L".png"&&ext!=L".wav"){SetDlgItemTextW(w,235,L"Unsupported file type.");return 0;}
  std::uint64_t id=1;while(hybrid_project_session.assets().find(id))++id;
  const auto relative=std::string("Assets/import_")+std::to_string(id)+(ext==L".png"?".png":".wav");
  const auto destination=active_project_file.parent_path()/relative;
  mtb::sim_make::AssetRecord record{id,hybrid_project_session.setup().engine,ext==L".png"?mtb::sim_make::AssetKind::Background:mtb::sim_make::AssetKind::Audio,"Import "+std::to_string(id),relative,"",mtb::sim_make::AssetState::Pending};
  const bool started=pipeline.start(hybrid_project_session,record,[source,destination,ext](){
   if(ext==L".wav"){
    // Long recordings stream on the timeline, so the only limits are the WAV
    // format's own and 24 hours. Every sample is still checked.
    std::error_code ec;
    const auto size=std::filesystem::file_size(source,ec);
    if(ec||size<44||size>0xffffffffull+8)throw std::runtime_error("Invalid WAV size");
    std::uint64_t duration=0;std::string hash;
    if(!mtb::app::inspect_recording(source,duration,hash))throw std::runtime_error("Invalid WAV");
    std::filesystem::create_directories(destination.parent_path());
    if(!std::filesystem::copy_file(source,destination,std::filesystem::copy_options::none))throw std::runtime_error("Copy failed");
    if(std::filesystem::file_size(destination,ec)!=size||ec)throw std::runtime_error("Copy incomplete");
    return mtb::hybrid::DecodedAsset<std::vector<std::uint8_t>>{{},hash};
   }
   std::ifstream in(source,std::ios::binary|std::ios::ate);const auto size=in.tellg();
   if(size<12||size>static_cast<std::streamoff>(128ull*1024*1024))throw std::runtime_error("Invalid asset size");
   std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));in.seekg(0);
   if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())))throw std::runtime_error("Read failed");
   {
    const unsigned char signature[]={137,80,78,71,13,10,26,10};
    if(!std::equal(signature,signature+8,bytes.begin()))throw std::runtime_error("Invalid PNG signature");
    const HRESULT initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(initialized))throw std::runtime_error("COM initialization failed");
    struct ComScope{~ComScope(){CoUninitialize();}} com_scope;
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))throw std::runtime_error("WIC initialization failed");
    MEMORYSTATUSEX memory{};memory.dwLength=sizeof(memory);
    mtb::RgbaImage decoded;
    if(!GlobalMemoryStatusEx(&memory)||!mtb::load_image_bounded(factory.Get(),source.c_str(),memory.ullAvailPhys,bytes.size(),decoded))throw std::runtime_error("PNG decode failed or memory limit exceeded");
   }
   // Decimal, unlike the other importers: catalogs already store it this way (project_wav.hpp reads both).
   const std::uint64_t hash=mtb::hash::fnv1a64(bytes);
   std::filesystem::create_directories(destination.parent_path());
   if(!std::filesystem::copy_file(source,destination,std::filesystem::copy_options::none))throw std::runtime_error("Copy failed");
   return mtb::hybrid::DecodedAsset<std::vector<std::uint8_t>>{std::move(bytes),"fnv1a64:"+std::to_string(hash)};
  });
  SetDlgItemTextW(w,235,started?L"Import running...":L"Import could not start.");return 0;
 }
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&(LOWORD(a)==242||LOWORD(a)==243)){
  if(LOWORD(a)==242){asset_browser_offset=asset_browser_offset>=100?asset_browser_offset-100:0;}
  else if(asset_browser_offset<=static_cast<std::size_t>(-1)-100)asset_browser_offset+=100;
  asset_browser_navigating=true;SendMessageW(w,WM_COMMAND,MAKEWPARAM(231,BN_CLICKED),0);asset_browser_navigating=false;return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==231&&HIWORD(a)==BN_CLICKED){
  if(!asset_browser_navigating)asset_browser_offset=0;
  wchar_t query[256]{};const int length=GetDlgItemTextW(w,230,query,256);
  mtb::sim_make::AssetBrowserQuery filter;filter.limit=100;filter.offset=asset_browser_offset;
  const auto kind_index=SendDlgItemMessageW(w,240,CB_GETCURSEL,0,0);
  if(kind_index>0&&kind_index<=static_cast<LRESULT>(mtb::sim_make::AssetKind::FrameSequence)+1){
   filter.filter_kind=true;filter.kind=static_cast<mtb::sim_make::AssetKind>(kind_index-1);
  }
  const auto sort_index=SendDlgItemMessageW(w,241,CB_GETCURSEL,0,0);
  if(sort_index>=0&&sort_index<=3)filter.sort=static_cast<mtb::sim_make::AssetSort>(sort_index);
  if(length){const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,query,length,nullptr,0,nullptr,nullptr);
   if(n<=0)return 0;filter.text.resize(n);if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,query,length,filter.text.data(),n,nullptr,nullptr)!=n)return 0;}
  auto list=GetDlgItem(w,232);SendMessageW(list,LB_RESETCONTENT,0,0);
  const auto page=hybrid_project_session.search_assets(filter);
  for(const auto* asset:page.items){
   const auto& name=asset->logical_name;
   const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),nullptr,0);
   std::wstring row=std::to_wstring(asset->id)+L" | ";
   if(n>0){std::wstring wide(n,L' ');if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),wide.data(),n)==n)row+=wide;}
   else row+=L"(invalid UTF-8 name)";
   row+=asset->state==mtb::sim_make::AssetState::Imported?L" | Imported":asset->state==mtb::sim_make::AssetState::Pending?L" | Pending":L" | Failed";
   const auto index=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(row.c_str()));
   if(index>=0)SendMessageW(list,LB_SETITEMDATA,index,static_cast<LPARAM>(asset->id));
  }
  const auto summary=page.items.empty()?L"0 assets":std::to_wstring(page.offset+1)+L"-"+std::to_wstring(page.offset+page.items.size())+L" of "+std::to_wstring(page.total)+L" assets";
  SetDlgItemTextW(w,233,summary.c_str());
  EnableWindow(GetDlgItem(w,242),page.offset>0);
  EnableWindow(GetDlgItem(w,243),page.has_more());return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==159&&HIWORD(a)==BN_CLICKED){
   if(!project_name_control)return 0;
   wchar_t name[256]{};
   const int length=GetWindowTextW(project_name_control,name,256);
   if(length<=0){MessageBoxW(w,L"Enter a project name first.",L"Hybrid Engine",MB_OK|MB_ICONWARNING);return 0;}
   const int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,length,nullptr,0,nullptr,nullptr);
   if(bytes<=0){MessageBoxW(w,L"Project name contains unsupported characters.",L"Hybrid Engine",MB_OK|MB_ICONWARNING);return 0;}
   std::string utf8_name(static_cast<std::size_t>(bytes),'\0');
   if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,length,utf8_name.data(),bytes,nullptr,nullptr)!=bytes)return 0;
   const int selected=static_cast<int>(SendMessageW(sim_make_engine_control,CB_GETCURSEL,0,0));
   if(selected<0||selected>=engine_count)return 0;
   mtb::sim_make::ProjectSetup setup;
   setup.project_name=utf8_name;
   setup.engine=static_cast<mtb::sim_make::EngineId>(selected);
   setup.physics=!mtb::sim_make::engines[static_cast<std::size_t>(selected)].supports_physics_provider?mtb::stage::PhysicsProvider::None:(preferences.physics==mtb::settings::Physics::PhysX?mtb::stage::PhysicsProvider::PhysX:mtb::stage::PhysicsProvider::MTBX);
   setup.online_enabled=preferences.online;
   if(!confirm_recovery_replacement(w,L"Create a new project?"))return 0;
   if(!hybrid_engine.create_project(setup)){
    MessageBoxW(w,L"Project settings are invalid; the current project remains active.",L"Hybrid Engine",MB_OK|MB_ICONWARNING);
    return 0;
   }
   sim_make_engines.select(setup.engine);
   active_project_file.clear();recovered_unsaved=false;refresh_timeline(w);reset_stage_document();timeline_audio.reset();timeline_viewport.clear();refresh_stage_layers(w);refresh_stage_objects(w);refresh_dialogue(w);
   reset_clone_mode(w,false);
   const std::wstring title=mtb::app::build_info::window_title(L"Hybrid Engine - "+engine_name(setup.engine));
   SetWindowTextW(w,title.c_str());
   if(status_label)SetWindowTextW(status_label,L"Project created successfully.");
   return 0;
  }

  if(m==WM_COMMAND&&LOWORD(a)==160&&HIWORD(a)==BN_CLICKED){
   wchar_t file[32768]=L"Project.mtbx";
   OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;
   dialog.lpstrFile=file;dialog.nMaxFile=32768;
   dialog.lpstrFilter=L"MTB Hybrid Project (*.mtbx)\0*.mtbx\0All files (*.*)\0*.*\0";
   dialog.lpstrDefExt=L"mtbx";dialog.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
   if(!save_without_dialog.empty()){
    const auto known=save_without_dialog.wstring();save_without_dialog.clear();
    if(known.size()>=32768)return 0;
    std::copy(known.begin(),known.end(),file);file[known.size()]=L'\0';
   }else if(!GetSaveFileNameW(&dialog))return 0;
   std::filesystem::path target(file);
   if(!sync_project_stage(target)||!hybrid_engine.save_project_file(target,mtb::app::project_backups)){
    MessageBoxW(w,L"Project save failed. The previous project file was preserved.",L"Hybrid Engine",MB_OK|MB_ICONERROR);return 0;
   }
   active_project_file=target;recovered_unsaved=false;
   hybrid_engine.set_project_asset_root(target.parent_path());
   clone_mode_saved(w,target);
   if(status_label)SetWindowTextW(status_label,L"Project saved. Three rotating backups are maintained.");
   return 0;
  }
  if(m==WM_COMMAND&&LOWORD(a)==162&&HIWORD(a)==BN_CLICKED){
  if(active_project_file.empty()){
   MessageBoxW(w,L"Save or load a project first so its autosave location is known.",L"Hybrid Engine",MB_OK|MB_ICONINFORMATION);return 0;
  }
  if(hybrid_engine.asset_imports().busy()){
   MessageBoxW(w,L"Wait for asset imports to finish before recovering an autosave.",L"Hybrid Engine",MB_OK|MB_ICONINFORMATION);return 0;
  }
  if(!confirm_recovery_replacement(w,L"Recover another autosave?"))return 0;
  const auto recovery=mtb::app::recover_autosave(active_project_file,[](const auto& path){
   return hybrid_engine.load_project_file(path);
  });
  if(recovery.empty()){
   MessageBoxW(w,L"No valid recovery checkpoint was found. The current project remains unchanged.",L"Hybrid Engine",MB_OK|MB_ICONWARNING);return 0;
  }
  recovered_unsaved=true;refresh_timeline(w);timeline_audio.reset();timeline_viewport.clear();
  hybrid_engine.set_project_asset_root(recovery.parent_path());
  reset_clone_mode(w,false);
  const bool preview_restored=restore_project_image_preview();
  const bool stage_restored=adopt_project_stage();
  refresh_stage_layers(w);refresh_stage_objects(w);refresh_dialogue(w);
  const auto& setup=hybrid_engine.project().setup();
  sim_make_engines.select(setup.engine);
  SendMessageW(sim_make_engine_control,CB_SETCURSEL,static_cast<int>(setup.engine),0);
  if(project_name_control){
   const int needed=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,setup.project_name.data(),static_cast<int>(setup.project_name.size()),nullptr,0);
   if(needed>0){std::wstring wide(static_cast<std::size_t>(needed),L'\0');
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,setup.project_name.data(),static_cast<int>(setup.project_name.size()),wide.data(),needed)==needed)
     SetWindowTextW(project_name_control,wide.c_str());
   }
  }
  
  SetWindowTextW(w,mtb::app::build_info::window_title(L"Hybrid Engine - "+engine_name(setup.engine)).c_str());
  if(status_label){
   const auto message=L"Restored "+recovery.filename().wstring()+
    (preview_restored?L" with image preview.":L" without image preview.")+L" Autosave paused. Use Save Project to keep it."+(stage_restored?L"":L" Some stage images could not be shown.");
   SetWindowTextW(status_label,message.c_str());
  }
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==161&&HIWORD(a)==BN_CLICKED){
   wchar_t file[32768]{};
   OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;
   dialog.lpstrFile=file;dialog.nMaxFile=32768;
   dialog.lpstrFilter=L"Projects and recovery copies\0*.mtbx;*.mtbx.bak?;*.mtbx.tmp\0All files (*.*)\0*.*\0";
   dialog.lpstrTitle=L"Open project or recovery copy. For a missing project, type its original filename.";
   dialog.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_NOTESTFILECREATE;
   if(!open_without_dialog.empty()){
    const auto known=open_without_dialog.wstring();open_without_dialog.clear();
    if(known.size()>=32768)return 0;
    std::copy(known.begin(),known.end(),file);file[known.size()]=L'\0';
   }else if(!GetOpenFileNameW(&dialog))return 0;
   const std::filesystem::path selected_file(file);
   const auto source=mtb::app::recovery_owner(selected_file);
   std::filesystem::path restored_backup;
   if(hybrid_engine.asset_imports().busy()){
    MessageBoxW(w,L"Wait for asset imports to finish before loading a project.",L"Hybrid Engine",MB_OK|MB_ICONINFORMATION);return 0;
   }
   if(!confirm_recovery_replacement(w,L"Load the selected project?"))return 0;
   const auto copies=mtb::app::recovery_copies(source);
   auto try_load=[](const auto& path){return hybrid_engine.load_project_file(path);};
   if(selected_file!=source){
    if(try_load(selected_file))restored_backup=selected_file;
   }else if(!copies.empty()){
    std::error_code time_error;
    const auto saved=std::filesystem::last_write_time(source,time_error);
    if(!time_error&&copies.front().modified>saved){
     const auto question=L"A newer recovery copy exists: "+copies.front().path.filename().wstring()+
      L". Open it with autosave paused? Choose No to open the saved project.";
     const auto choice=MessageBoxW(w,question.c_str(),L"Newer recovery copy",MB_YESNOCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION);
     if(choice!=IDYES&&choice!=IDNO)return 0;
     if(choice==IDYES){
      if(try_load(copies.front().path))restored_backup=copies.front().path;
      else MessageBoxW(w,L"The newer copy could not be opened. Trying the saved project.",L"Recovery",MB_ICONWARNING);
     }
    }
   }
   if(restored_backup.empty()&&(selected_file!=source||!try_load(source))){
    if(!copies.empty()){
     if(MessageBoxW(w,L"Could not open the selected file. Try autosaves, interrupted saves and backups by modification time, newest first? Autosave will pause until you save.",
                    L"Recover project",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return 0;
     restored_backup=mtb::app::restore_copy(copies,try_load);
    }
    if(restored_backup.empty()){
     MessageBoxW(w,L"No usable recovery copy was found. Check project assets and file access. The current project remains unchanged.",L"Hybrid Engine",MB_OK|MB_ICONERROR);return 0;
    }
   }
   recovered_unsaved=!restored_backup.empty();refresh_timeline(w);timeline_audio.reset();timeline_viewport.clear();
   active_project_file=source;
   hybrid_engine.set_project_asset_root(source.parent_path());
   reset_clone_mode(w,true);
   const bool preview_restored=restore_project_image_preview();
  const bool stage_restored=adopt_project_stage();
  refresh_stage_layers(w);refresh_stage_objects(w);refresh_dialogue(w);
   const auto& setup=hybrid_engine.project().setup();
   sim_make_engines.select(setup.engine);
   SendMessageW(sim_make_engine_control,CB_SETCURSEL,static_cast<int>(setup.engine),0);
   if(project_name_control){
    const int needed=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,setup.project_name.data(),static_cast<int>(setup.project_name.size()),nullptr,0);
    if(needed>0){std::wstring wide(static_cast<std::size_t>(needed),L'\0');
     if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,setup.project_name.data(),static_cast<int>(setup.project_name.size()),wide.data(),needed)==needed)
      SetWindowTextW(project_name_control,wide.c_str());
    }
   }
   
   SetWindowTextW(w,mtb::app::build_info::window_title(L"Hybrid Engine - "+engine_name(setup.engine)).c_str());
   if(status_label&&recovered_unsaved){
    const auto message=L"Restored "+restored_backup.filename().wstring()+L". Autosave paused. Use Save Project to keep it."+(stage_restored?L"":L" Some stage images could not be shown.");
    SetWindowTextW(status_label,message.c_str());
   }else if(status_label&&!stage_restored)SetWindowTextW(status_label,L"Project loaded. Some stage images could not be shown; their settings are kept.");
   else if(status_label)SetWindowTextW(status_label,preview_restored?L"Project loaded. Imported image preview restored.":L"Project loaded. No imported background image was available to preview.");
   return 0;
  }
  if(m==WM_COMMAND&&LOWORD(a)==171&&HIWORD(a)==BN_CLICKED){
  wchar_t file[32768]{};
  OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=file;dialog.nMaxFile=32768;
  dialog.lpstrFilter=L"WAV audio\0*.wav\0All files\0*.*\0";dialog.lpstrDefExt=L"wav";dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
  if(!GetOpenFileNameW(&dialog))return 0;
  const int selected=static_cast<int>(SendMessageW(audio_event_control,CB_GETCURSEL,0,0));
  if(selected<0||selected>=static_cast<int>(mtb::audio::SoundEvent::Count))return 0;
  mtb::audio::SpecialistAudioEngine target=mtb::audio::SpecialistAudioEngine::Fighting;
  if(selected>=6&&selected<=11)target=mtb::audio::SpecialistAudioEngine::Platformer;
  else if(selected>=12&&selected<=19)target=mtb::audio::SpecialistAudioEngine::SurvivalHorror;
  else if(selected>=20&&selected<=26)target=mtb::audio::SpecialistAudioEngine::SimMake;
  else if(selected>=27)target=mtb::audio::SpecialistAudioEngine::Global;
  std::ifstream input(std::filesystem::path(file),std::ios::binary|std::ios::ate);
  if(!input){if(status_label)SetWindowTextW(status_label,L"Could not open WAV file.");return 0;}
  const auto length=input.tellg();
  if(length<12||length>static_cast<std::streamoff>(128ull*1024ull*1024ull)){if(status_label)SetWindowTextW(status_label,L"WAV file is empty or exceeds the 128 MiB import limit.");return 0;}
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));input.seekg(0);
  if(!input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))){if(status_label)SetWindowTextW(status_label,L"Could not read WAV file.");return 0;}
  if(active_project_file.empty()){
   if(status_label)SetWindowTextW(status_label,L"Save the project first so imported WAV files can be stored beside it.");
   return 0;
  }
  std::uint64_t asset_id=1;
  for(const auto& existing:hybrid_engine.project().assets().records()){
   if(existing.id>=asset_id){
    if(existing.id==UINT64_MAX){if(status_label)SetWindowTextW(status_label,L"Audio asset ID space exhausted.");return 0;}
    asset_id=existing.id+1;
   }
  }
  // The import never writes over a file, so skip names already on disk (for
  // example from another project saved in this folder).
  std::string relative_source;
  for(unsigned copy=1;copy<=100&&relative_source.empty();++copy){
   auto candidate=std::string(".assets/audio/")+std::to_string(asset_id)+(copy>1?"_"+std::to_string(copy):std::string())+".wav";
   std::error_code exists_error;
   if(!std::filesystem::exists(active_project_file.parent_path()/std::filesystem::path(candidate),exists_error)&&!exists_error)relative_source=std::move(candidate);
  }
  if(relative_source.empty()){if(status_label)SetWindowTextW(status_label,L"WAV import failed: the project's .assets\\audio folder has no free file name.");return 0;}
  const auto logical_name=std::string("Audio Event ")+std::to_string(selected);
  timeline_audio.stop();
  if(hybrid_engine.import_sound_event(target,static_cast<mtb::audio::SoundEvent>(selected),bytes,
      active_project_file.parent_path(),relative_source,logical_name,asset_id)){
   if(status_label)SetWindowTextW(status_label,L"WAV copied into project assets and bound to this sound event. Save the project to keep the assignment.");
  }else if(status_label)SetWindowTextW(status_label,L"WAV import failed: check event ownership, PCM format, channel count and project asset storage.");
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==141&&HIWORD(a)==CBN_SELCHANGE){
  const int choice=static_cast<int>(SendMessageW(reinterpret_cast<HWND>(b),CB_GETCURSEL,0,0));
  if(choice<0||choice>=engine_count)return 0;
  const auto engine=static_cast<mtb::sim_make::EngineId>(choice);
  if(!hybrid_project_session.open()||!hybrid_engine.select_specialist_engine(engine)){
   const auto previous=static_cast<int>(sim_make_engines.selected());
   SendMessageW(sim_make_engine_control,CB_SETCURSEL,previous,0);
   MessageBoxW(w,L"Engine selection could not be applied to the active project.",L"Hybrid Engine",MB_OK|MB_ICONWARNING);
   return 0;
  }
  if(!sim_make_engines.select(engine))return 0;
  
  const std::wstring title=mtb::app::build_info::window_title(L"Hybrid Engine - "+engine_name(engine));
  SetWindowTextW(w,title.c_str());
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==125&&HIWORD(a)==CBN_SELCHANGE){
  const int choice=static_cast<int>(SendDlgItemMessageW(w,125,CB_GETCURSEL,0,0));
  if(choice<0||choice>2)return 0;
  if(character_mode){SendDlgItemMessageW(w,125,CB_SETCURSEL,character_facings==1?0:(character_facings==4?1:2),0);MessageBoxW(w,L"Stop character preview to change the sheet layout.",L"Character directions",MB_OK);return 0;}
  character_facings=choice==0?1u:(choice==1?4u:8u);selected_character_facing=0;
  HWND facing_pick=GetDlgItem(w,126);SendMessageW(facing_pick,CB_RESETCONTENT,0,0);
  for(unsigned i=0;i<character_facings;++i){const auto text=std::to_wstring(i);SendMessageW(facing_pick,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));}
  SendMessageW(facing_pick,CB_SETCURSEL,0,0);return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==126&&HIWORD(a)==CBN_SELCHANGE){
  const int choice=static_cast<int>(SendDlgItemMessageW(w,126,CB_GETCURSEL,0,0));
  if(choice<0||static_cast<unsigned>(choice)>=character_facings)return 0;
  selected_character_facing=static_cast<unsigned>(choice);character_tick=std::chrono::steady_clock::now();
  if(character_mode){for(auto& c:preview_characters){c.facing=selected_character_facing;c.binding.atlas=nullptr;c.binding.facing=selected_character_facing;c.playback.stop();c.binding.time_ms=0;if(mtb::sprites::bind_animation_state(c.binding,c.animations,c.controller,c.facing,c.playback)&&!character_playing)c.playback.pause();}}
  return 0;
 }
 if(m==WM_HSCROLL&&reinterpret_cast<HWND>(b)==GetDlgItem(w,124)){
  if(!character_mode||!preview_atlas.valid())return 0;
  const int count=static_cast<int>(preview_atlas.frames.size()/character_facings);const auto duration=preview_atlas.frames.front().duration_ms;
  SCROLLINFO info{sizeof(SCROLLINFO),SIF_ALL};GetScrollInfo(GetDlgItem(w,124),SB_CTL,&info);int index=info.nPos;
  switch(LOWORD(a)){case SB_LINELEFT:--index;break;case SB_LINERIGHT:++index;break;case SB_PAGELEFT:index-=10;break;case SB_PAGERIGHT:index+=10;break;case SB_LEFT:index=0;break;case SB_RIGHT:index=count-1;break;case SB_THUMBTRACK:case SB_THUMBPOSITION:index=info.nTrackPos;break;default:return 0;}
  index=(std::max)(0,(std::min)(count-1,index));character_playing=false;
  for(auto& c:preview_characters){if(!mtb::sprites::bind_animation_state(c.binding,c.animations,c.controller,c.facing,c.playback))continue;c.playback.pause();c.playback.seek(double(index)*duration,double(count)*duration);c.binding.time_ms=std::uint64_t(index)*duration;}
  SetScrollPos(GetDlgItem(w,124),SB_CTL,index,TRUE);character_tick=std::chrono::steady_clock::now();return 0;
 }
 if(m==WM_COMMAND&&(LOWORD(a)==121||LOWORD(a)==122)&&HIWORD(a)==BN_CLICKED){
  if(!character_mode||!preview_atlas.valid())return 0;
  character_playing=false;
  for(auto& c:preview_characters){
   if(!mtb::sprites::bind_animation_state(c.binding,c.animations,c.controller,c.facing,c.playback))continue;
   const auto count=preview_atlas.frames.size()/character_facings;const auto duration=preview_atlas.frames.front().duration_ms;
   auto frame=preview_atlas.frame_for(c.facing,c.binding.time_ms);auto index=frame<preview_atlas.frames.size()?frame%count:0;
   if(LOWORD(a)==121)index=index?index-1:(character_loop?count-1:0);
   else index=index+1<count?index+1:(character_loop?0:count-1);
   c.playback.pause();c.playback.seek(double(index)*duration,double(count)*duration);c.binding.time_ms=std::uint64_t(index)*duration;
  }
  character_tick=std::chrono::steady_clock::now();return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==120&&HIWORD(a)==BN_CLICKED){
  character_loop=IsDlgButtonChecked(w,120)==BST_CHECKED;
  for(auto& c:preview_characters)c.playback.set_loop(character_loop);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==119&&HIWORD(a)==CBN_SELCHANGE){
  const auto i=SendDlgItemMessageW(w,119,CB_GETCURSEL,0,0);const double speeds[]={0.25,0.5,1.0,2.0,4.0};
  if(i>=0&&i<5){character_speed=speeds[i];for(auto& c:preview_characters)c.playback.set_speed(character_speed);character_tick=std::chrono::steady_clock::now();}return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)>=116&&LOWORD(a)<=118&&HIWORD(a)==BN_CLICKED){
  if(!character_mode)return 0;
  character_playing=LOWORD(a)==116;character_tick=std::chrono::steady_clock::now();
  for(auto& c:preview_characters){if(LOWORD(a)==116)c.playback.play();else if(LOWORD(a)==117)c.playback.pause();else {c.playback.stop();c.binding.time_ms=0;}}
  return 0;
 }
 if(m==WM_COMMAND&&b==0&&LOWORD(a)==ray_menu_item){
  ray_shadows_requested=!ray_shadows_requested;
  CheckMenuItem(GetMenu(w),ray_menu_item,MF_BYCOMMAND|(ray_shadows_requested?MF_CHECKED:MF_UNCHECKED));
  return 0;
 }
 if(m==WM_COMMAND&&b==0&&LOWORD(a)==hdr_menu_item){
  hdr_opt_in=!hdr_opt_in;
  CheckMenuItem(GetMenu(w),hdr_menu_item,MF_BYCOMMAND|(hdr_opt_in?MF_CHECKED:MF_UNCHECKED));
  preview_output.invalidate();
  bool saved=false;
  try{
   const auto p=config_path();
   if(!p.empty()){
    std::filesystem::create_directories(p.parent_path());
    saved=mtb::app::save_atomically(p.parent_path()/L"hdr_preview.cfg",[](const std::filesystem::path& temporary){
     std::ofstream out(temporary);out<<(hdr_opt_in?"1":"0");out.close();return bool(out);
    },replace_file);
   }
  }catch(...){}
  if(!saved)MessageBoxW(w,L"The HDR preference applies to this session only.",L"Preview",MB_OK|MB_ICONWARNING);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==112&&HIWORD(a)==BN_CLICKED){
  if(frame_ok&&character_preview.hdr()&&!preview_output.update(viewport_window,viewport,dx12,character_preview,false,580,240)){
   frame_ok=false;KillTimer(w,1);refresh_status();return 0;
  }
  character_mode=false;
  if(IsDlgButtonChecked(w,112)==BST_CHECKED){
   if(!frame_ok||resizing||imported_image.pixels.empty()){CheckDlgButton(w,112,BST_UNCHECKED);return 0;}
   opponent_loaded=false;stage_background={};stage_layers=0;stage_slots={};roster_loaded={};roster_attempted={};++roster_generation;fighter_clips_ready={};character_preview.reset_after_fence();
   BOOL c_ok=FALSE,r_ok=FALSE,t_ok=FALSE;
   const UINT columns=GetDlgItemInt(w,113,&c_ok,FALSE),rows=GetDlgItemInt(w,114,&r_ok,FALSE),duration=GetDlgItemInt(w,115,&t_ok,FALSE);
   if(!c_ok||!r_ok||!t_ok||!mtb::sprites::directional_grid_atlas(imported_image.width,imported_image.height,columns,rows,duration,character_facings,preview_atlas)){CheckDlgButton(w,112,BST_UNCHECKED);MessageBoxW(w,L"Enter a valid sprite grid and frame duration. Image dimensions must divide evenly.",L"Character preview",MB_OK);return 0;}
   character_scene={};preview_characters.clear();
   mtb::sprites::AnimationSet set{&preview_atlas,&preview_atlas,&preview_atlas,&preview_atlas};
   preview_characters.push_back({{1,nullptr,selected_character_facing,0},set});preview_characters.back().facing=selected_character_facing;preview_characters.back().playback.set_speed(character_speed);preview_characters.back().playback.set_loop(character_loop);character_playing=true;character_tick=std::chrono::steady_clock::now();
   if(character_scene.add({1,{20,20,200.0*preview_atlas.frames[0].width/(std::max)(preview_atlas.frames[0].width,preview_atlas.frames[0].height),200.0*preview_atlas.frames[0].height/(std::max)(preview_atlas.frames[0].width,preview_atlas.frames[0].height)},0.5})&&character_preview.start(dx12,79)&&character_preview.add_texture(viewport,dx12,1,imported_image)){character_mode=true;fighter_clips_ready[0]=fighter_clips[0].configure(preview_atlas,fighter_config[0]);fighter_clips_ready[1]=fighter_clips[1].configure(preview_atlas,fighter_config[1]);fighting_animations.clear();
    if(show_stage_view())MessageBoxW(w,L"Some stage images could not be shown. Their settings are kept.",L"Stage",MB_OK|MB_ICONWARNING);refresh_stage_layers(w);}
   else {CheckDlgButton(w,112,BST_UNCHECKED);if(!viewport.frame_ready())frame_ok=false;}
  }
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==111&&HIWORD(a)==BN_CLICKED){
 if(resizing){MessageBoxW(w,L"Wait for image processing to finish.",L"Renderer recovery",MB_OK);return 0;}
 if(dx12.device()&&SUCCEEDED(dx12.health())){
  MessageBoxW(w,L"Device still healthy. Restart the application if preview has stopped.",L"Renderer recovery",MB_OK);return 0;
 }
 KillTimer(w,1);frame_ok=false;
 character_mode=false;CheckDlgButton(w,112,BST_UNCHECKED);opponent_loaded=false;stage_background={};stage_layers=0;stage_slots={};roster_loaded={};roster_attempted={};++roster_generation;fighter_clips_ready={};character_preview.reset_after_fence();preview_output={};gpu_preview.reset();viewport.stop();resize_pipeline.stop();
 const auto activation=hybrid_engine.change_graphics(preferences.graphics);
 if(activation!=mtb::Activation::Active&&activation!=mtb::Activation::AlreadyActive){
  refresh_status();MessageBoxW(w,L"Selected graphics API could not be activated.",L"Renderer recovery",MB_OK|MB_ICONWARNING);return 0;
 }
 if(dx12.active()){
  start_resize_pipeline();
  if(viewport_window&&viewport.start(dx12,viewport_window,580,240))frame_ok=viewport.clear_frame(dx12,monitoring);
 }
 history.reset();cpu_monitor.reset();frames=0;fps=0;sample_start=std::chrono::steady_clock::now();
 if(frame_ok)SetTimer(w,1,16,nullptr);
 refresh_status();if(graph_window)InvalidateRect(graph_window,nullptr,FALSE);
 MessageBoxW(w,frame_ok?L"Preview restored.":L"Preview unavailable; check renderer selection or restart the application.",L"Renderer recovery",MB_OK);
 return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==110&&HIWORD(a)==BN_CLICKED){
 mtb::lsr::GraphicsDiagnostics d;
 if(dx12.active()){
  d.api=mtb::lsr::GraphicsApi::DirectX12;
  D3D12_FEATURE_DATA_D3D12_OPTIONS5 features{};
  if(SUCCEEDED(dx12.device()->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&features,sizeof(features))))
   d.ray_tracing=features.RaytracingTier==D3D12_RAYTRACING_TIER_NOT_SUPPORTED?mtb::lsr::RayTraceSupport::Unsupported:mtb::lsr::RayTraceSupport::Supported;
 }
 std::wstring msg=d.api==mtb::lsr::GraphicsApi::DirectX12?L"Active renderer: DirectX 12":L"No supported active renderer";
 msg+=d.ray_tracing==mtb::lsr::RayTraceSupport::Supported?L"\nDXR supported":d.ray_tracing==mtb::lsr::RayTraceSupport::Unsupported?L"\nDXR unsupported":L"\nRay tracing capability unknown";
 const char* status=mtb::lsr::ray_history_status_text(d);
 msg+=L"\n";while(*status)msg+=static_cast<wchar_t>(*status++);
 msg+=L"\nExternal capture is not connected in this build.";
 MessageBoxW(w,msg.c_str(),L"MTB LSR ray tracing status",MB_OK|MB_ICONINFORMATION);return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==108&&HIWORD(a)==BN_CLICKED){
 if(resized_image.pixels.empty()){MessageBoxW(w,L"Resize an image first.",L"Export PNG",MB_OK);return 0;}
 wchar_t path[32768]=L"MTB-LSR.png";
 OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=path;dialog.nMaxFile=32768;dialog.lpstrFilter=L"PNG image\0*.png\0";dialog.lpstrDefExt=L"png";dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
 if(!GetSaveFileNameW(&dialog))return 0;
 bool ok=false;
 HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(SUCCEEDED(hr)){
 try{
 auto target=std::filesystem::path(path);
 wchar_t tmp[MAX_PATH]{};
 if(GetTempFileNameW(target.parent_path().c_str(),L"MTB",0,tmp)){
 {Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
 if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))ok=mtb::save_png(factory.Get(),tmp,resized_image);}
 if(ok)ok=MoveFileExW(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
 if(!ok)DeleteFileW(tmp);
 }
 }catch(...){ok=false;}
 CoUninitialize();
 }
 MessageBoxW(w,ok?L"PNG exported.":L"Export failed.",L"Export PNG",MB_OK|(ok?MB_ICONINFORMATION:MB_ICONERROR));return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==106&&HIWORD(a)==CBN_SELCHANGE){
 auto i=SendMessageW(resolution_control,CB_GETCURSEL,0,0);
 EnableWindow(width_control,i==7);EnableWindow(height_control,i==7);
 if(i>=0&&i<7){SetWindowTextW(width_control,std::to_wstring(sizes[i][0]).c_str());SetWindowTextW(height_control,std::to_wstring(sizes[i][1]).c_str());}
 return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==109&&HIWORD(a)==BN_CLICKED){if(resizing){discard_resize=true;EnableWindow(GetDlgItem(w,109),FALSE);SetWindowTextW(GetDlgItem(w,107),L"Discarding result...");}return 0;}
 if(m==WM_COMMAND&&LOWORD(a)==107&&HIWORD(a)==BN_CLICKED){
 if(imported_image.pixels.empty()){MessageBoxW(w,L"Import an image first.",L"MTB LSR",MB_OK);return 0;}
 wchar_t atext[32]{},btext[32]{};GetWindowTextW(width_control,atext,32);GetWindowTextW(height_control,btext,32);
 wchar_t *ae=nullptr,*be=nullptr;auto dw=wcstoul(atext,&ae,10),dh=wcstoul(btext,&be,10);
 if(!*atext||!*btext||*ae||*be||!dw||!dh||dw>16384||dh>16384){MessageBoxW(w,L"Dimensions must be 1 to 16384.",L"MTB LSR",MB_OK);return 0;}
 using namespace mtb::settings;
 auto models=mtb::upscale::dx12_catalogue(dx12,resize_pipeline);
 mtb::upscale::Request req;req.id="mtb-lsr-native";req.scale=1;
 auto sel=select_upscaler(models,req,preferences.compute,preferences.compute==Compute::Automatic);
 if(resizing)return 0;
 MEMORYSTATUSEX memory{};memory.dwLength=sizeof(memory);
 if(!GlobalMemoryStatusEx(&memory)||!mtb::image_budget(imported_image.width,imported_image.height,dw,dh,memory.ullAvailPhys)){
 MessageBoxW(w,L"Insufficient available memory for this resolution. Choose a smaller output.",L"MTB LSR",MB_OK|MB_ICONWARNING);return 0;
 }
 discard_resize=false;
 const bool fallback=preferences.compute==Compute::Automatic;
 if(!SetTimer(w,2,50,nullptr))return 0;
 KillTimer(w,1);
 resizing=resize_job.start([sel,fallback,dw,dh]{
 const auto started=std::chrono::steady_clock::now();
 ResizeResult result;result.image.width=dw;result.image.height=dh;
 result.ok=mtb::upscale::execute_dx12_provider(dx12,resize_pipeline,sel,fallback,imported_image.pixels,imported_image.width,imported_image.height,dw,dh,result.image.pixels,result.actual);
 result.elapsed_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
 return result;
 });
 if(!resizing){KillTimer(w,2);if(frame_ok)SetTimer(w,1,16,nullptr);return 0;}
 for(int id:{104,105,107,108})EnableWindow(GetDlgItem(w,id),FALSE);
 EnableWindow(GetDlgItem(w,109),TRUE);
 SetWindowTextW(GetDlgItem(w,107),L"Processing...");
 return 0;
 }
 if(m==WM_COMMAND&&(LOWORD(a)==198||LOWORD(a)==199)&&HIWORD(a)==BN_CLICKED){
 const bool zip=LOWORD(a)==199;
 wchar_t file[32768]=L"Stage.mtbStage";OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=file;dialog.nMaxFile=32768;dialog.lpstrDefExt=L"mtbStage";dialog.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;if(!GetSaveFileNameW(&dialog))return 0;
 auto source=stage_config;source.camera_x=stage_camera.x;source.camera_y=stage_camera.y;source.zoom=stage_zoom;
 auto directory=std::filesystem::path(file);directory+=L".package";mtb::stage::StageConfig packaged;
 if(mtb::stage::package_assets(source,directory,packaged)){
 bool saved=false;try{std::wostringstream out;saved=mtb::stage::save_config(out,packaged)&&mtb::text::write_utf8_file(directory/std::filesystem::path(file).filename(),out.str());}catch(...){}
 if(saved&&!zip){MessageBoxW(w,directory.c_str(),L"Portable stage exported",MB_OK);return 0;}
 if(saved&&zip){auto dest=std::filesystem::path(file);dest.replace_extension(L".zip");auto tmp=dest;tmp+=L".tmp";bool ok=false;try{if(!std::filesystem::exists(dest)&&!std::filesystem::exists(tmp)){std::ofstream archive(tmp,std::ios::binary);ok=mtb::stage::write_stage_zip(directory,archive);archive.close();ok=ok&&bool(archive)&&MoveFileExW(tmp.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH);if(!ok){std::error_code ec;std::filesystem::remove(tmp,ec);}}}catch(...){}if(ok){std::error_code ec;std::filesystem::remove_all(directory,ec);MessageBoxW(w,dest.c_str(),L"Stage ZIP exported",MB_OK);return 0;}}
 std::error_code ec;std::filesystem::remove_all(directory,ec);
 }
 MessageBoxW(w,L"Export failed or package already exists.",L"Stage export",MB_OK|MB_ICONWARNING);return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==196&&HIWORD(a)==BN_CLICKED){
 stage_config.camera_x=stage_camera.x;stage_config.camera_y=stage_camera.y;stage_config.zoom=stage_zoom;
 wchar_t stage_file[32768]=L"stage.mtbStage";OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=stage_file;dialog.nMaxFile=32768;dialog.lpstrFilter=L"MTB Stage\0*.mtbStage\0All files\0*.*\0";dialog.lpstrDefExt=L"mtbStage";dialog.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;if(!GetSaveFileNameW(&dialog))return 0;

 {
  const std::filesystem::path dest(stage_file);
  auto portable=stage_config;
  for(auto& layer:portable.layers)if(!layer.path.empty()){
   auto asset=std::filesystem::path(layer.path);
   if(!asset.is_absolute())continue;
   auto relative=asset.lexically_relative(dest.parent_path());
   if(!relative.empty()&&*relative.begin()!=L"..")layer.path=relative.wstring();
  }
  if(mtb::app::save_atomically_with_backup(dest,[&](const std::filesystem::path& temporary){
   std::wostringstream out;
   return mtb::stage::save_config(out,portable)&&mtb::text::write_utf8_file(temporary,out.str());
  },replace_file))return 0;
 }
 MessageBoxW(w,L"Stage save failed.",L"Stage",MB_OK|MB_ICONWARNING);return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==197&&HIWORD(a)==BN_CLICKED){
 if(!character_mode||!frame_ok){MessageBoxW(w,L"Start a character preview before loading a stage.",L"Stage",MB_OK);return 0;}
  if(mtb::stage::has_layers(stage_config)&&MessageBoxW(w,L"Replace the current stage?",L"Stage",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)!=IDOK)return 0;
 wchar_t stage_file[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=stage_file;dialog.nMaxFile=32768;dialog.lpstrFilter=L"MTB Stage\0*.mtbStage\0All files\0*.*\0";dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;if(!GetOpenFileNameW(&dialog))return 0;
 mtb::stage::StageConfig next;bool loaded=false;
 try{auto p=config_path();if(!p.empty()){std::wstring text;if(mtb::text::read_utf8_file(std::filesystem::path(stage_file),text)){std::wistringstream in(text);loaded=mtb::stage::load_config(in,next);}}}catch(...){}
 if(!loaded&&MessageBoxW(w,L"Stage load failed. Try the previous backup?",L"Stage recovery",MB_YESNO|MB_ICONWARNING)==IDYES){
 try{auto backup=std::filesystem::path(stage_file);backup+=L".bak";std::wstring text;if(mtb::text::read_utf8_file(backup,text)){std::wistringstream in(text);loaded=mtb::stage::load_config(in,next);}}catch(...){}
 }
 if(!loaded){MessageBoxW(w,L"Stage configuration could not be loaded.",L"Stage",MB_OK|MB_ICONWARNING);return 0;}
 for(auto& layer:next.layers)if(!layer.path.empty()){auto asset=std::filesystem::path(layer.path);if(asset.is_relative())layer.path=(std::filesystem::path(stage_file).parent_path()/asset).lexically_normal().wstring();}
  clear_stage_view();stage_config=next;stage_camera={next.camera_x,next.camera_y};stage_zoom=next.zoom;
  if(show_stage_view())MessageBoxW(w,L"Some stage assets could not be restored.",L"Stage",MB_OK|MB_ICONWARNING);refresh_stage_layers(w);return 0;
  }
 if(m==WM_COMMAND&&(LOWORD(a)==194||LOWORD(a)==195)&&HIWORD(a)==BN_CLICKED){
 BOOL valid=FALSE;unsigned layer=GetDlgItemInt(w,189,&valid,FALSE);if(!valid||!layer||layer>64||stage_config.layers[layer-1].path.empty())return 0;
  if(!stage_slots[layer-1]){
   if(LOWORD(a)==195)stage_config.layers[layer-1]={};
   else MessageBoxW(w,L"Enable character preview to edit this stage layer.",L"Stage",MB_OK|MB_ICONINFORMATION);
   return 0;
  }
 bool ok=false;if(LOWORD(a)==195){if(character_preview.remove_texture(viewport,dx12,14+layer)){ok=stage_background.remove(14+layer);if(ok){stage_slots[layer-1]=false;stage_config.layers[layer-1]={};--stage_layers;}}}
 else{BOOL d=FALSE,x=FALSE,y=FALSE;unsigned depth=GetDlgItemInt(w,190,&d,FALSE);int px=static_cast<int>(GetDlgItemInt(w,191,&x,TRUE)),py=static_cast<int>(GetDlgItemInt(w,192,&y,TRUE));if(d&&x&&y&&depth<=100){bool visible=IsDlgButtonChecked(w,193)==BST_CHECKED;ok=stage_background.edit(14+layer,depth/100.0,px,py,visible);if(ok){auto& l=stage_config.layers[layer-1];l.depth=depth/100.0;l.x=px;l.y=py;l.visible=visible;}}}
 refresh_stage_layers(w);
  if(!ok)MessageBoxW(w,L"Invalid or removed stage layer.",L"Stage",MB_OK|MB_ICONWARNING);return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)>=182&&LOWORD(a)<=188&&HIWORD(a)==BN_CLICKED){
 switch(LOWORD(a)){case 182:stage_camera.x-=32;break;case 183:stage_camera.x+=32;break;case 184:stage_camera.y-=32;break;case 185:stage_camera.y+=32;break;case 186:stage_zoom=(std::min)(8.0,stage_zoom*1.25);break;case 187:stage_zoom=(std::max)(0.1,stage_zoom/1.25);break;case 188:stage_camera={};stage_zoom=1;break;}return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==276&&HIWORD(a)==BN_CLICKED){
  character_folder=active_project_file.empty()?std::filesystem::path{}:active_project_file.parent_path();
  if(!mtb::app::character_window::open(GetModuleHandleW(nullptr),character_model,character_folder))
   MessageBoxW(w,L"The character builder could not be opened.",L"Character",MB_OK|MB_ICONWARNING);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==260&&HIWORD(a)==BN_CLICKED&&
    SendMessageW(sim_make_engine_control,CB_GETCURSEL,0,0)==static_cast<LRESULT>(mtb::sim_make::EngineId::SurvivalHorror)){
  // The Survival Horror engine has its own test level.
  if(!mtb::app::survival_play_window::open(GetModuleHandleW(nullptr)))
   MessageBoxW(w,L"The Survival Horror test level could not be opened.",L"Survival Horror",MB_OK|MB_ICONWARNING);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==260&&HIWORD(a)==BN_CLICKED&&
    SendMessageW(sim_make_engine_control,CB_GETCURSEL,0,0)==static_cast<LRESULT>(mtb::sim_make::EngineId::Fps)){
  // The FPS Engine has its own first-person test level.
  if(!mtb::app::fps_play_window::open(GetModuleHandleW(nullptr)))
   MessageBoxW(w,L"The FPS test level could not be opened.",L"FPS Engine",MB_OK|MB_ICONWARNING);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==260&&HIWORD(a)==BN_CLICKED){
  // The project's own stage when it has objects, otherwise the test level.
  const auto& objects=hybrid_project_session.stage_objects();
  const bool own=hybrid_project_session.open()&&!objects.objects().empty();
  if(own){
   const auto ready=mtb::app::stage_edit::check_stage(objects,hybrid_project_session.stage_checkpoints(),
     mtb::stage::StagePlay::player_width,mtb::stage::StagePlay::player_height);
   if(!ready.playable()){
    const auto message=std::wstring(L"This stage ")+mtb::app::stage_edit::problem_text(ready.problem)+
     L". Play the test level instead?";
    if(MessageBoxW(w,message.c_str(),L"Stage",MB_OKCANCEL|MB_ICONINFORMATION)!=IDOK)return 0;
    if(!mtb::app::stage_play_window::open(GetModuleHandleW(nullptr)))
     MessageBoxW(w,L"The test level could not be opened.",L"Stage",MB_OK|MB_ICONWARNING);
    return 0;
   }
  }
  if(!mtb::app::stage_play_window::open(GetModuleHandleW(nullptr),own?&objects:nullptr,
      own?&hybrid_project_session.stage_checkpoints():nullptr,
      own&&!active_project_file.empty()?active_project_file.parent_path():std::filesystem::path{},
      mtb::app::blueprint_play::read_movie(hybrid_project_session),own?compiled_blueprint_permission(w):nullptr))
   MessageBoxW(w,own?L"This stage could not be played. It needs ground to stand on and a start point."
                   :L"The test level could not be opened.",L"Stage",MB_OK|MB_ICONWARNING);
  return 0;
 }
 // Video scenes (Clone Mode): list, rename, trim, move, copy and delete the
 // project's scenes; Undo there takes back one action at a time.
 if(m==WM_COMMAND&&LOWORD(a)==316&&HIWORD(a)==BN_CLICKED){
  namespace scenes=mtb::app::clone_mode_window;
  scenes::panel=[]{return clone_panel.get();};
  scenes::on_change=[w]{if(status_label)SetWindowTextW(status_label,L"Video scenes changed. Save the project to keep them in the project file.");};
  // Find scenes: the project's imported MP4s, read with Media Foundation on
  // the job's worker thread (as the Qt editor's Clone Mode panel does).
  scenes::videos=[]{
   std::vector<std::pair<std::uint64_t,std::wstring>> out;
   if(active_project_file.empty())return out;
   for(const auto& record:hybrid_project_session.assets().records())
    if(!mtb::app::timeline_mp4_path(record,active_project_file).empty())
     out.emplace_back(record.id,mtb::text::utf8_to_wide(record.logical_name.empty()?record.relative_source:record.logical_name));
   return out;
  };
  scenes::find_work=[](std::uint64_t asset)->mtb::app::CloneSceneFindJob::Work{
   const auto* record=hybrid_project_session.assets().find(asset);
   if(!record||active_project_file.empty())return {};
   auto file=mtb::app::timeline_mp4_path(*record,active_project_file);
   if(file.empty())return {};
   return [file,asset](mtb::media::VideoSceneList& list,const std::atomic<bool>& cancel){
    mtb::editor::clone_scenes::FindResult r;
    if(!mtb::media::media_foundation_available()){r.problem="Windows Media Foundation is not installed (Media Feature Pack).";return r;}
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))){r.problem="Windows media could not start.";return r;}
    if(SUCCEEDED(MFStartup(MF_VERSION))){
     {
      mtb::media::WindowsVideoReader reader;
      if(!reader.open(file))r.problem="The video could not be opened. Use an H.264 MP4.";
      else{
       auto read=[&reader](std::uint64_t t,mtb::RgbaImage& frame){return reader.frame_at(t,frame);};
       r=mtb::editor::clone_scenes::find_scenes(list,asset,reader.metadata().duration_ms,mtb::app::cancellable_reader(read,cancel));
      }
     }
     MFShutdown();
    }else r.problem="Windows media could not start.";
    CoUninitialize();
    return r;
   };
  };
  // Preview of the selected scene: the file is resolved here on the UI
  // thread; the reader lives on the preview thread with its own COM and
  // Media Foundation start, and stays open while the same video is shown.
  scenes::video_file=[](std::uint64_t asset)->std::filesystem::path{
   const auto* record=hybrid_project_session.assets().find(asset);
   if(!record||active_project_file.empty())return {};
   return mtb::app::timeline_mp4_path(*record,active_project_file);
  };
  scenes::preview_decoder=[]()->std::unique_ptr<mtb::app::CloneScenePreviewJob::Decoder>{
   struct Decoder final:mtb::app::CloneScenePreviewJob::Decoder{
    bool com=false,mf=false;
    std::filesystem::path open_file;
    std::uint64_t last_ms=0;
    std::unique_ptr<mtb::media::WindowsVideoReader> reader;
    Decoder(){
     com=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
     mf=com&&SUCCEEDED(MFStartup(MF_VERSION));
    }
    ~Decoder() override{reader.reset();if(mf)MFShutdown();if(com)CoUninitialize();}
    bool frame(std::uint64_t,const std::filesystem::path& file,std::uint64_t ms,mtb::RgbaImage& out) override{
     if(!mf)return false;
     if(!reader||file!=open_file){
      reader=std::make_unique<mtb::media::WindowsVideoReader>();
      open_file.clear();
      if(!reader->open(file)){reader.reset();return false;}
      open_file=file;last_ms=0;
      if(ms>0&&!reader->seek(ms))return false;
     }else if(ms<last_ms||ms>last_ms+2000){
      // The reader only reads forward: go back, or jump far ahead, by seeking.
      if(!reader->seek(ms))return false;
     }
     last_ms=ms;
     return reader->frame_at(ms,out);
    }
   };
   if(!mtb::media::media_foundation_available())return nullptr;
   auto decoder=std::make_unique<Decoder>();
   if(!decoder->mf)return nullptr;
   return decoder;
  };
  scenes::ask_before_find=!window_self_test_active;
  if(!scenes::open(GetModuleHandleW(nullptr),w))
   MessageBoxW(w,L"The Video scenes window could not be opened.",L"Video scenes",MB_OK|MB_ICONWARNING);
  return 0;
 }
 // The stage view: drags there go through the same checked rules as the
 // fields (stage_view_drag.hpp), and each one taken is one undo step here.
 if(m==WM_COMMAND&&LOWORD(a)==315&&HIWORD(a)==BN_CLICKED){
  namespace view=mtb::app::stage_view_window;
  view::stage=[](mtb::stage::InteractiveStage*& objects,mtb::stage::StageCheckpointSystem*& points){
   if(!hybrid_project_session.open())return false;
   objects=&hybrid_project_session.stage_objects();points=&hybrid_project_session.stage_checkpoints();
   return true;
  };
  view::on_select=[w](long long item){
   if(item)select_stage_item(w,static_cast<LPARAM>(item));
   else SendDlgItemMessageW(w,269,LB_SETCURSEL,static_cast<WPARAM>(-1),0);
  };
  view::on_drop=[w](const mtb::app::stage_view::Drop& drop,mtb::app::stage_edit::StageSnapshot&& before){
   if(drop.outcome==mtb::app::stage_view::Outcome::Refused){
    if(window_self_test_active)
     window_self_test_runner.note(std::string("stage view refused a drop: ")+mtb::text::wide_to_utf8(mtb::app::stage_view::drop_text(drop)));
    return;
   }
   stage_history.record(std::move(before));
   const auto item=drop.part==mtb::app::stage_view::Part::StartPoint?-static_cast<LPARAM>(drop.id):static_cast<LPARAM>(drop.id);
   refresh_stage_objects(w);select_stage_item(w,item);refresh_stage_history_buttons(w);
  };
  if(!view::open(GetModuleHandleW(nullptr),w))
   MessageBoxW(w,L"The stage view could not be opened.",L"Stage",MB_OK|MB_ICONWARNING);
  else view::select(static_cast<long long>(selected_stage_item(w)));
  return 0;
 }
 if(m==WM_COMMAND&&(LOWORD(a)==266||LOWORD(a)==268)&&HIWORD(a)==BN_CLICKED){
  if(!hybrid_project_session.open()){MessageBoxW(w,L"Create or open a project first.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return 0;}
  BOOL x_ok=FALSE,y_ok=FALSE;
  const int x=static_cast<int>(GetDlgItemInt(w,262,&x_ok,TRUE)),y=static_cast<int>(GetDlgItemInt(w,263,&y_ok,TRUE));
  if(!x_ok||!y_ok||x<-100000||x>100000||y<-100000||y>100000){MessageBoxW(w,L"Enter a position in stage units.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return 0;}
  if(LOWORD(a)==268){
   auto before=capture_stage();
   auto& points=hybrid_project_session.stage_checkpoints();
   const auto point_id=mtb::app::stage_edit::next_checkpoint_id(points);
   if(!mtb::app::stage_edit::add_checkpoint(points,point_id,x,y))
    MessageBoxW(w,L"The start point could not be added.",L"Stage objects",MB_OK|MB_ICONWARNING);
   else stage_history.record(std::move(before));
   refresh_stage_objects(w);select_stage_item(w,-static_cast<LPARAM>(point_id));refresh_stage_history_buttons(w);
   return 0;
  }
  mtb::stage::ObjectKind kind{};scene2d_bounds_t bounds{};unsigned detail=0;
  if(!read_stage_object_fields(w,kind,bounds,detail))return 0;
  auto before=capture_stage();
  auto& stage=hybrid_project_session.stage_objects();
  std::uint64_t object_id=0;
  // Same rules as dragging in the Qt editor: nothing new in the ground, over a
  // start point or across a lift's path.
  if(stage_edit_kept(w,mtb::app::stage_edit::add_object_checked(stage,hybrid_project_session.stage_checkpoints(),kind,bounds,detail,
                                       lift_path_given?&lift_path_field:nullptr,object_id,
                                       mtb::stage::StagePlay::player_width,mtb::stage::StagePlay::player_height)))
   stage_history.record(std::move(before));
  refresh_stage_objects(w);if(object_id)select_stage_item(w,static_cast<LPARAM>(object_id));refresh_stage_history_buttons(w);
  return 0;
 }

 if(m==WM_COMMAND&&LOWORD(a)==261&&HIWORD(a)==CBN_SELCHANGE){
  refresh_object_detail_label(w);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==269&&HIWORD(a)==LBN_SELCHANGE){
  const auto id=selected_stage_item(w);
  mtb::app::stage_view_window::select(static_cast<long long>(id));
  if(id>0){
   const auto* object=hybrid_project_session.stage_objects().find(static_cast<std::uint64_t>(id));
   if(object){
    const auto& box=object->visual.bounds;
    SendDlgItemMessageW(w,261,CB_SETCURSEL,static_cast<WPARAM>(object->kind),0);
    SetDlgItemInt(w,262,static_cast<UINT>(static_cast<int>(box.x)),TRUE);
    SetDlgItemInt(w,263,static_cast<UINT>(static_cast<int>(box.y)),TRUE);
    SetDlgItemInt(w,264,static_cast<UINT>(box.width),FALSE);
    SetDlgItemInt(w,265,static_cast<UINT>(box.height),FALSE);
    SetDlgItemInt(w,273,mtb::app::stage_edit::detail_of(*object),FALSE);
    if(object->kind==mtb::stage::ObjectKind::Platform&&object->speed>0){
     SetDlgItemInt(w,291,static_cast<UINT>(static_cast<int>(object->end_x)),TRUE);
     SetDlgItemInt(w,292,static_cast<UINT>(static_cast<int>(object->end_y)),TRUE);
    }else{SetDlgItemTextW(w,291,L"");SetDlgItemTextW(w,292,L"");}
    refresh_object_detail_label(w);
   }
  }else if(id<0){
   for(const auto& point:hybrid_project_session.stage_checkpoints().snapshot())
    if(point.id==static_cast<std::uint64_t>(-id)){
     SetDlgItemInt(w,262,static_cast<UINT>(static_cast<int>(point.x)),TRUE);
     SetDlgItemInt(w,263,static_cast<UINT>(static_cast<int>(point.y)),TRUE);
    }
  }
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==271&&HIWORD(a)==BN_CLICKED){
  const auto id=selected_stage_item(w);
  mtb::stage::ObjectKind kind{};scene2d_bounds_t bounds{};unsigned detail=0;
  if(!id){MessageBoxW(w,L"Select an object or start point in the list first.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return 0;}
  auto before=capture_stage();
  if(id<0){
   BOOL x_ok=FALSE,y_ok=FALSE;
   const int x=static_cast<int>(GetDlgItemInt(w,262,&x_ok,TRUE)),y=static_cast<int>(GetDlgItemInt(w,263,&y_ok,TRUE));
   if(!x_ok||!y_ok||!mtb::app::stage_edit::move_checkpoint(hybrid_project_session.stage_checkpoints(),static_cast<std::uint64_t>(-id),x,y)){
    MessageBoxW(w,L"Enter a position in stage units for the start point.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return 0;
   }
   stage_history.record(std::move(before));
   refresh_stage_objects(w);select_stage_item(w,id);refresh_stage_history_buttons(w);
   return 0;
  }
  if(!read_stage_object_fields(w,kind,bounds,detail))return 0;
  if(stage_edit_kept(w,mtb::app::stage_edit::edit_object(hybrid_project_session.stage_objects(),hybrid_project_session.stage_checkpoints(),
                                           static_cast<std::uint64_t>(id),kind,bounds,detail,
                                           lift_path_given?&lift_path_field:nullptr,
                                           mtb::stage::StagePlay::player_width,mtb::stage::StagePlay::player_height)))
   stage_history.record(std::move(before));
  refresh_stage_objects(w);select_stage_item(w,id);refresh_stage_history_buttons(w);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==272&&HIWORD(a)==BN_CLICKED){
  if(!hybrid_project_session.open())return 0;
  if(!hybrid_project_session.stage_objects().objects().empty()||hybrid_project_session.stage_checkpoints().size()){
   if(MessageBoxW(w,L"Remove every stage object and start point from this project? Undo brings them back.",L"Stage objects",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)!=IDOK)return 0;
   auto before=capture_stage();
   if(hybrid_project_session.restore_stage_state({},{}))stage_history.record(std::move(before));
  }
  refresh_stage_objects(w);refresh_stage_history_buttons(w);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==267&&HIWORD(a)==BN_CLICKED){
  const auto id=selected_stage_item(w);
  if(!id){MessageBoxW(w,L"Select an object or start point to remove.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return 0;}
  auto before=capture_stage();
  const bool removed=id>0?hybrid_project_session.stage_objects().remove(static_cast<std::uint64_t>(id))
   :mtb::app::stage_edit::remove_checkpoint(hybrid_project_session.stage_checkpoints(),static_cast<std::uint64_t>(-id));
  if(removed)stage_history.record(std::move(before));
  refresh_stage_objects(w);refresh_stage_history_buttons(w);
  return 0;
 }
 // Undo and redo restore the whole stage as it was.
 if(m==WM_COMMAND&&(LOWORD(a)==293||LOWORD(a)==294)&&HIWORD(a)==BN_CLICKED){
  if(!hybrid_project_session.open())return 0;
  const auto keep=selected_stage_item(w);
  auto current=capture_stage();
  // The history only moves when the project takes the restored stage, so a
  // refused restore leaves both the screen and the next undo step as they were.
  auto apply=[](const mtb::app::stage_edit::StageSnapshot& s){
   return hybrid_project_session.restore_stage_state(s.objects,s.points);
  };
  const bool undoing=LOWORD(a)==293;
  const bool available=undoing?stage_history.can_undo():stage_history.can_redo();
  const bool moved=undoing?stage_history.undo(current,apply):stage_history.redo(current,apply);
  if(available&&!moved)
   MessageBoxW(w,L"The stage could not be restored.",L"Stage objects",MB_OK|MB_ICONWARNING);
  refresh_stage_objects(w);select_stage_item(w,keep);refresh_stage_history_buttons(w);
  return 0;
 }
 // Duplicate the selected object one grid step to the right.
 if(m==WM_COMMAND&&LOWORD(a)==295&&HIWORD(a)==BN_CLICKED){
  const auto id=selected_stage_item(w);
  if(id<=0){MessageBoxW(w,L"Select an object to duplicate.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return 0;}
  auto before=capture_stage();
  const auto* object=hybrid_project_session.stage_objects().find(static_cast<std::uint64_t>(id));
  const double dx=object?(std::max)(double(stage_grid_step(w)),object->visual.bounds.width):0;
  std::uint64_t copy=0;
  if(!stage_edit_kept(w,mtb::app::stage_edit::duplicate_object_checked(hybrid_project_session.stage_objects(),hybrid_project_session.stage_checkpoints(),
       static_cast<std::uint64_t>(id),dx,0,copy,mtb::stage::StagePlay::player_width,mtb::stage::StagePlay::player_height)))return 0;
  stage_history.record(std::move(before));
  refresh_stage_objects(w);select_stage_item(w,static_cast<LPARAM>(copy));refresh_stage_history_buttons(w);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==296&&HIWORD(a)==BN_CLICKED){
  const auto id=selected_stage_item(w);
  if(id>=0){MessageBoxW(w,L"Select a start point in the list first.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return 0;}
  auto before=capture_stage();
  // Already the start: nothing changes, so no empty undo step.
  const bool already=hybrid_project_session.stage_checkpoints().active_id()==static_cast<std::uint64_t>(-id);
  if(!already&&mtb::app::stage_edit::make_checkpoint_active(hybrid_project_session.stage_checkpoints(),static_cast<std::uint64_t>(-id)))
   stage_history.record(std::move(before));
  refresh_stage_objects(w);select_stage_item(w,id);refresh_stage_history_buttons(w);
  return 0;
 }
 // Nudge by one grid step, or snap to the grid.
 if(m==WM_COMMAND&&LOWORD(a)>=297&&LOWORD(a)<=302&&LOWORD(a)!=301&&HIWORD(a)==BN_CLICKED){
  const auto id=selected_stage_item(w);
  if(!id){MessageBoxW(w,L"Select an object or start point to move.",L"Stage objects",MB_OK|MB_ICONINFORMATION);return 0;}
  const double step=stage_grid_step(w);
  double dx=0,dy=0;
  switch(LOWORD(a)){case 297:dx=-step;break;case 298:dx=step;break;case 299:dy=-step;break;case 300:dy=step;break;default:break;}
  auto before=capture_stage();
  bool moved=false;
  const auto snap_step=static_cast<unsigned>(step);
  if(id>0){
   const auto object_id=static_cast<std::uint64_t>(id);
   const auto* object=hybrid_project_session.stage_objects().find(object_id);
   // Snapping something already on the grid changes nothing: no undo step.
   if(LOWORD(a)==302&&object&&mtb::app::stage_edit::on_grid(object->visual.bounds.x,object->visual.bounds.y,snap_step))moved=false;
   else moved=stage_edit_kept(w,mtb::app::stage_edit::move_object_checked(hybrid_project_session.stage_objects(),
    hybrid_project_session.stage_checkpoints(),object_id,dx,dy,LOWORD(a)==302?(std::max)(snap_step,1u):0u,
    mtb::stage::StagePlay::player_width,mtb::stage::StagePlay::player_height));
  }else{
   for(const auto& point:hybrid_project_session.stage_checkpoints().snapshot())
    if(point.id==static_cast<std::uint64_t>(-id)&&!(LOWORD(a)==302&&mtb::app::stage_edit::on_grid(point.x,point.y,snap_step))){
     const double x=LOWORD(a)==302?mtb::app::stage_edit::snap(point.x,snap_step):point.x+dx;
     const double y=LOWORD(a)==302?mtb::app::stage_edit::snap(point.y,snap_step):point.y+dy;
     moved=mtb::app::stage_edit::move_checkpoint(hybrid_project_session.stage_checkpoints(),point.id,x,y);
    }
  }
  if(moved)stage_history.record(std::move(before));
  refresh_stage_objects(w);select_stage_item(w,id);refresh_stage_history_buttons(w);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==180&&HIWORD(a)==BN_CLICKED){
 if(!character_mode||!frame_ok||stage_layers>=64)return 0;
 BOOL valid_depth=FALSE;unsigned depth=GetDlgItemInt(w,181,&valid_depth,FALSE);if(!valid_depth||depth>100)return 0;
 wchar_t file[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=file;dialog.nMaxFile=32768;dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;if(!GetOpenFileNameW(&dialog))return 0;
 mtb::RgbaImage image;bool ok=false;HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(SUCCEEDED(hr)){{Microsoft::WRL::ComPtr<IWICImagingFactory> factory;if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))ok=mtb::load_image(factory.Get(),file,image);}CoUninitialize();}
 const unsigned slot=mtb::stage::free_layer_slot(stage_config);if(slot==64)return 0;auto id=15+slot;
 const bool texture_added=ok&&character_preview.add_texture(viewport,dx12,id,image);
 const bool layer_added=texture_added&&stage_background.add({{id,depth/100.0,0,0,true},id,image.width,image.height});
 if(layer_added){stage_slots[slot]=true;stage_config.layers[slot]={file,depth/100.0,0,0,true};++stage_layers;refresh_stage_layers(w);}
 else{if(texture_added)character_preview.remove_texture(viewport,dx12,id);MessageBoxW(w,L"Stage layer import failed; the preview texture was rolled back.",L"Stage",MB_OK|MB_ICONWARNING);}
 return 0;
 }
 if(m==WM_COMMAND&&(LOWORD(a)==178||LOWORD(a)==179)&&HIWORD(a)==BN_CLICKED){
 unsigned team=LOWORD(a)-178;auto slot=SendDlgItemMessageW(w,146+team,CB_GETCURSEL,0,0);if(slot<0||slot>=6)return 0;
 wchar_t file[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=file;dialog.nMaxFile=32768;dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
 if(!GetOpenFileNameW(&dialog))return 0;
 auto next=roster_config;next[team][slot].path=file;
 {
  const auto p=config_path();
  const auto saved=!p.empty()&&mtb::app::save_atomically(p.parent_path()/L"fighter_roster.cfg",[&](const std::filesystem::path& temporary){
   std::wostringstream out;
   return mtb::fighting::save_roster(out,next)&&mtb::text::write_utf8_file(temporary,out.str());
  },replace_file);
  if(saved){roster_config=std::move(next);return 0;}
 }
 MessageBoxW(w,L"Roster assignment could not be saved.",L"Roster",MB_OK|MB_ICONERROR);return 0;
 }
 if(m==WM_COMMAND&&(LOWORD(a)==176||LOWORD(a)==177)&&HIWORD(a)==BN_CLICKED){
 unsigned team=LOWORD(a)-176;if(!character_mode)return 0;
 std::array<mtb::fighting::AnimationRange,4> ranges{};
 for(unsigned i=0;i<4;++i){BOOL a_ok=FALSE,b_ok=FALSE;ranges[i].first=GetDlgItemInt(w,animation_field_base+team*8+i*2,&a_ok,FALSE);ranges[i].count=GetDlgItemInt(w,animation_field_base+1+team*8+i*2,&b_ok,FALSE);if(!a_ok||!b_ok)return 0;}
 const auto& source=team==1&&opponent_loaded?opponent_atlas:preview_atlas;
 if(fighter_clips[team].configure(source,ranges)){fighter_clips_ready[team]=true;fighter_config[team]=ranges;fighting_animations.clear();
  {
   const auto p=config_path();
   if(p.empty()||!mtb::app::save_atomically(p.parent_path()/L"fighter_animation.cfg",[&](const std::filesystem::path& temporary){
    std::ofstream out(temporary);
    const bool written=mtb::fighting::save_animation_config(out,fighter_config);out.close();
    return written&&bool(out);
   },replace_file))MessageBoxW(w,L"Animation settings could not be saved.",L"Animation clips",MB_OK|MB_ICONWARNING);
  }
}
 else MessageBoxW(w,L"Invalid animation range.",L"Animation clips",MB_OK|MB_ICONERROR);
 return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==152&&HIWORD(a)==BN_CLICKED){
 if(!character_mode||!frame_ok||opponent_loaded){MessageBoxW(w,L"Enable character preview first; restart preview to replace P2.",L"P2 sprite",MB_OK);return 0;}
 wchar_t file[32768]{};OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=file;dialog.nMaxFile=32768;dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
 if(!GetOpenFileNameW(&dialog))return 0;
 HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);if(FAILED(hr))return 0;
 mtb::RgbaImage image;bool ok=false;
 {Microsoft::WRL::ComPtr<IWICImagingFactory> factory;if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))ok=mtb::load_image(factory.Get(),file,image);}
 CoUninitialize();
 if(ok){mtb::sprites::Atlas atlas;BOOL c_ok=FALSE,r_ok=FALSE,d_ok=FALSE;auto cols=GetDlgItemInt(w,153,&c_ok,FALSE),rows=GetDlgItemInt(w,154,&r_ok,FALSE),duration=GetDlgItemInt(w,155,&d_ok,FALSE);if(c_ok&&r_ok&&d_ok&&mtb::sprites::grid_atlas(image.width,image.height,cols,rows,duration,atlas)&&character_preview.add_texture(viewport,dx12,2,image)){opponent_atlas=std::move(atlas);opponent_loaded=true;fighter_clips_ready[1]=fighter_clips[1].configure(opponent_atlas,fighter_config[1]);fighting_animations.clear();}else ok=false;}
 if(!ok)MessageBoxW(w,L"P2 texture import failed.",L"P2 sprite",MB_OK|MB_ICONERROR);return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==105&&HIWORD(a)==BN_CLICKED){
 wchar_t path[32768]{};
 OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;dialog.lpstrFile=path;dialog.nMaxFile=32768;dialog.lpstrFilter=L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff;*.gif\0All files\0*.*\0";dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
 if(!GetOpenFileNameW(&dialog))return 0;
 HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(FAILED(hr)){MessageBoxW(w,L"COM initialization failed",L"Import image",MB_OK|MB_ICONERROR);return 0;}
 bool ok=false;
 {Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
 if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))ok=mtb::load_image(factory.Get(),path,imported_image);}
 CoUninitialize();
 if(ok){character_mode=false;CheckDlgButton(w,112,BST_UNCHECKED);if(frame_ok){opponent_loaded=false;stage_background={};stage_layers=0;stage_slots={};roster_loaded={};roster_attempted={};++roster_generation;fighter_clips_ready={};character_preview.reset_after_fence();gpu_preview.reset();}resized_image={};processed_thumb={};make_thumb(imported_image,original_thumb);InvalidateRect(image_preview,nullptr,TRUE);}
 auto msg=ok?L"Imported "+std::to_wstring(imported_image.width)+L" x "+std::to_wstring(imported_image.height):std::wstring(L"Image import failed; previous image preserved.");
 MessageBoxW(w,msg.c_str(),L"Import image",MB_OK|(ok?MB_ICONINFORMATION:MB_ICONERROR));return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==104&&HIWORD(a)==BN_CLICKED){
 using namespace mtb::settings;
 auto models=mtb::upscale::dx12_catalogue(dx12,resize_pipeline);
 mtb::upscale::Request request;request.id="mtb-lsr-native";request.scale=2;
 auto selection=select_upscaler(models,request,preferences.compute,preferences.compute==Compute::Automatic);
 std::vector<std::uint8_t> src{0,10,20,255,200,100,50,255,40,60,80,128,255,0,100,0},out;
 Compute actual=Compute::Automatic;
 auto start=std::chrono::steady_clock::now();
 bool ok=mtb::upscale::execute_dx12_provider(dx12,resize_pipeline,selection,preferences.compute==Compute::Automatic,src,2,2,4,4,out,actual);
 auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
 std::wstring result=ok?(actual==Compute::GPU?L"GPU resize succeeded":L"CPU resize succeeded"):L"Selected provider unavailable or execution failed";
 if(ok)result+=L" | elapsed ms: "+std::to_wstring(ms);
 MessageBoxW(w,result.c_str(),L"MTB LSR diagnostic",MB_OK|(ok?MB_ICONINFORMATION:MB_ICONWARNING));return 0;
 }
 if(m==WM_TIMER&&a==514){
  const auto state=kokoro_async_job.poll();
  if(state==mtb::audio::kokoro::AsyncSynthesisState::Running)return 0;
  KillTimer(w,514);EnableWindow(GetDlgItem(w,514),TRUE);
  auto result=kokoro_async_job.take_result();
  if(result){
   PlaySoundW(nullptr,nullptr,0);kokoro_last_wav=std::move(result.wav_bytes);
   EnableWindow(GetDlgItem(w,516),TRUE);EnableWindow(GetDlgItem(w,517),TRUE);
   SetDlgItemTextW(w,515,L"Speech generated. Preview it or save it to the active project.");
  }else{
   EnableWindow(GetDlgItem(w,516),FALSE);EnableWindow(GetDlgItem(w,517),FALSE);
   SetDlgItemTextW(w,515,L"Local speech generation failed. Check worker.log and local Kokoro installation.");
  }
  return 0;
 }
 if(m==WM_TIMER&&a==2){
 std::optional<ResizeResult> result;
 if(!resize_job.poll(result))return 0;
 KillTimer(w,2);resizing=false;
 for(int id:{104,105,107,108})EnableWindow(GetDlgItem(w,id),TRUE);
 SetWindowTextW(GetDlgItem(w,107),L"Resize image");
 EnableWindow(GetDlgItem(w,109),FALSE);
 if(!discard_resize&&result&&result->ok){resized_image=std::move(result->image);make_thumb(resized_image,processed_thumb);InvalidateRect(image_preview,nullptr,TRUE);}
 if(frame_ok){frames=0;sample_start=std::chrono::steady_clock::now();SetTimer(w,1,16,nullptr);}
 if(result&&!discard_resize&&preferences.monitoring)record_resize(result->image.width,result->image.height,result->actual,result->elapsed_ms,result->ok);
 std::wstring report=discard_resize?L"Processing result discarded.":L"Resize failed.";
 if(!discard_resize&&result&&result->ok){
 report=result->actual==mtb::settings::Compute::GPU?L"GPU resize completed.":L"CPU resize completed.";
 report+=L"\nElapsed milliseconds: "+std::to_wstring(result->elapsed_ms);
 if(preferences.monitoring&&processing_stats.add(result->actual,resized_image.width,resized_image.height,result->elapsed_ms)){
 const auto& stats=processing_stats.providers[static_cast<unsigned>(result->actual)];
 report+=L"\nSession provider average MP/s: "+std::to_wstring(stats.throughput());
 report+=L"\nSession provider jobs: "+std::to_wstring(stats.count);
 }
 if(result->elapsed_ms>0)report+=L"\nOutput megapixels/second: "+std::to_wstring(double(resized_image.width)*resized_image.height/(1000.0*result->elapsed_ms));
 }
 MessageBoxW(w,report.c_str(),L"MTB LSR",MB_OK);
 return 0;
 }
 if(m==WM_CLOSE){PlaySoundW(nullptr,nullptr,0);}
 if(m==WM_CLOSE&&resizing){MessageBoxW(w,L"Please wait for processing to finish.",L"MTB LSR",MB_OK);return 0;}
 if(m==WM_CLOSE&&recovered_unsaved){
  const auto choice=MessageBoxW(w,L"Save the recovered project before closing? Choosing No discards any unsaved changes.",
                                L"Recovered project",MB_YESNOCANCEL|MB_DEFBUTTON3|MB_ICONWARNING);
  if(choice==IDYES){
   SendMessageW(w,WM_COMMAND,MAKEWPARAM(160,BN_CLICKED),0);
   if(recovered_unsaved)return 0;
   // The explicit save already rotated backups. Avoid another save on destroy.
   active_project_file.clear();
  }else if(choice!=IDNO)return 0;
 }
 if(m==WM_DRAWITEM&&(a==150||a==151)){
 auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(b);if(!d)return FALSE;
 auto h=fighting_preview_active?fighting_preview.match().roster().active_health(unsigned(a-149)):nullptr;
 RECT area=d->rcItem;FillRect(d->hDC,&area,GetSysColorBrush(COLOR_3DSHADOW));
 RECT fill=area;fill.right=fill.left+LONG((area.right-area.left)*(std::min)(h?h->hp:0u,1000u)/1000u);
 HBRUSH brush=CreateSolidBrush(RGB(40,160,80));if(brush){FillRect(d->hDC,&fill,brush);DeleteObject(brush);}return TRUE;
 }
 if(m==WM_COMMAND&&LOWORD(a)>=148&&LOWORD(a)<=149&&HIWORD(a)==BN_CLICKED){
 unsigned team=LOWORD(a)-147;auto slot=SendDlgItemMessageW(w,145+team,CB_GETCURSEL,0,0);
 if(fighting_preview_active&&slot>=0&&fighting_preview.match().select_next(team,unsigned(slot)))SetDlgItemTextW(w,143,L"Replacement selected");
 else SetDlgItemTextW(w,143,L"Replacement unavailable");
 return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==142&&HIWORD(a)==BN_CLICKED){
 fighting_preview_active=IsDlgButtonChecked(w,142)==BST_CHECKED;
 if(fighting_preview_active){fighting_preview={};auto format=SendDlgItemMessageW(w,144,CB_GETCURSEL,0,0);fighting_preview.reset(format==2?mtb::fighting::TeamSize::Six:format==1?mtb::fighting::TeamSize::Trio:mtb::fighting::TeamSize::Solo,1000,IsDlgButtonChecked(w,145)==BST_CHECKED);fighting_animations.clear();fighting_preview_frame=0;fighting_accumulator=0;fighting_clock=std::chrono::steady_clock::now();fighting_positions={{{100,0,40,100},{500,0,40,100}}};fighting_knockback.reset(fighting_positions,640);if(IsDlgButtonChecked(w,289)==BST_CHECKED)fighting_preview.add_finisher(mtb::stage::FinisherKind::Lava,320,50,1.2,3);fighting_facing.reset();fighting_facing.update(fighting_positions);for(unsigned team=1;team<=2;++team)mtb::fighting::add_preview_moves(fighting_preview.match(),team);}
 for(int id=150;id<=151;++id)InvalidateRect(GetDlgItem(w,id),nullptr,FALSE);
 EnableWindow(GetDlgItem(w,144),!fighting_preview_active);EnableWindow(GetDlgItem(w,145),!fighting_preview_active);EnableWindow(GetDlgItem(w,289),!fighting_preview_active);
 SetDlgItemTextW(w,143,fighting_preview_active?L"Fighting test ready":L"Fighting preview inactive");return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==135&&HIWORD(a)==CBN_SELCHANGE){refresh_calibration(w);return 0;}
 if(m==WM_COMMAND&&LOWORD(a)==140&&HIWORD(a)==BN_CLICKED){
 auto p=SendDlgItemMessageW(w,132,CB_GETCURSEL,0,0);auto axis=SendDlgItemMessageW(w,135,CB_GETCURSEL,0,0);
 BOOL dz_ok=FALSE,tr_ok=FALSE;auto dz=GetDlgItemInt(w,136,&dz_ok,FALSE);auto tr=GetDlgItemInt(w,138,&tr_ok,FALSE);
 if(p>=0&&p<4&&axis>=0&&axis<4&&dz_ok&&tr_ok&&dz<100&&tr<=100){
 auto& c=custom_calibration[p][axis];c.deadzone=double(dz)/100;c.inverted=IsDlgButtonChecked(w,137)==BST_CHECKED;
 controller_profiles[p].axes=custom_calibration[p];controller_profiles[p].mapping.trigger_threshold=double(tr)/100;controller_profiles[p].mapping.invert_y=IsDlgButtonChecked(w,139)==BST_CHECKED;
 }else MessageBoxW(w,L"Deadzone must be 0-99 and trigger threshold 0-100.",L"Controller calibration",MB_OK);
 return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)>=132&&LOWORD(a)<=134&&HIWORD(a)==CBN_SELCHANGE){
 auto player=SendDlgItemMessageW(w,132,CB_GETCURSEL,0,0);
 if(player>=0&&player<4){if(LOWORD(a)==132){refresh_remap(w,unsigned(player));refresh_calibration(w);}else{auto choice=SendMessageW(reinterpret_cast<HWND>(b),CB_GETCURSEL,0,0);if(choice>=0&&choice<14){auto& mapping=controller_profiles[player].mapping;if(LOWORD(a)==133)mapping.walk=remap_masks[choice];else mapping.attack=remap_masks[choice];}}}return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)>=128&&LOWORD(a)<=131&&HIWORD(a)==CBN_SELCHANGE){
 unsigned player=LOWORD(a)-128;auto choice=SendMessageW(reinterpret_cast<HWND>(b),CB_GETCURSEL,0,0);
 if(choice>=0&&choice<=4){player_providers.select(player,static_cast<mtb::input::InputProvider>(choice));controller_profiles[player].provider=static_cast<mtb::input::InputProvider>(choice);selected_inputs[player]={};}
 return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==127){
 bool enable=IsDlgButtonChecked(w,127)==BST_CHECKED;
 RAWINPUTDEVICE rid{0xff00,1,enable?DWORD(RIDEV_DEVNOTIFY):DWORD(RIDEV_REMOVE),enable?w:nullptr};
 if(!RegisterRawInputDevices(&rid,1,sizeof(rid))){CheckDlgButton(w,127,custom_registered?BST_CHECKED:BST_UNCHECKED);return 0;}
 custom_registered=enable;
 for(auto& session:custom_sessions)session.disconnect(custom_bridge);
 custom_devices={};custom_bridge.enable(enable);
 if(enable){for(unsigned i=0;i<4;++i){custom_bridge.assign(i,i+1);custom_sessions[i].configure(i+1,mtb::input::HardwareTransport::USB_HID,1000);}}
 return 0;
 }
 if(m==WM_INPUT&&custom_registered){
 RAWINPUTHEADER header{};UINT size=sizeof(header);
 if(GetRawInputData(reinterpret_cast<HRAWINPUT>(b),RID_HEADER,&header,&size,sizeof(header))==sizeof(header)&&header.dwType==RIM_TYPEHID){
 RID_DEVICE_INFO info{};info.cbSize=sizeof(info);UINT bytes=sizeof(info);
 if(GetRawInputDeviceInfoW(header.hDevice,RIDI_DEVICEINFO,&info,&bytes)!=UINT(-1)&&info.hid.usUsagePage==0xff00&&info.hid.usUsage==1 ){
 unsigned slot=4;
 for(unsigned i=0;i<4;++i)if(custom_devices[i]==header.hDevice){slot=i;break;}
 if(slot==4)for(unsigned i=0;i<4;++i)if(!custom_devices[i]){slot=i;break;}
 if(slot<4&&mtb::input::receive_custom_raw_input(reinterpret_cast<HRAWINPUT>(b),header.hDevice,custom_sessions[slot],custom_bridge,custom_calibration[slot],GetTickCount64()))custom_devices[slot]=header.hDevice;
 }}
 return DefWindowProcW(w,m,a,b);
 }
 if(m==WM_INPUT_DEVICE_CHANGE&&a==GIDC_REMOVAL){for(unsigned i=0;i<4;++i)if(custom_devices[i]==reinterpret_cast<HANDLE>(b)){custom_sessions[i].disconnect(custom_bridge);custom_devices[i]=nullptr;}return 0;}
 static ULONGLONG timeline_tick=0;
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&LOWORD(a)>=250&&LOWORD(a)<=254&&LOWORD(a)!=253){
  auto& clock=hybrid_project_session.media_playback();
  if(LOWORD(a)==250){
   if(clock.position_ms()>=clock.duration_ms())clock.stop();
   if(!clock.play()){
    SetDlgItemTextW(w,255,L"Open a project with timeline clips or dialogue lines to start preview.");
    return 0;
   }
  }else if(LOWORD(a)==251)clock.pause();
  else if(LOWORD(a)==252)clock.stop();
  else{
   BOOL valid=FALSE;
   const auto position=GetDlgItemInt(w,253,&valid,FALSE);
   if(!valid||position>clock.duration_ms()){
    MessageBoxW(w,L"Enter a time within the timeline in milliseconds.",L"Timeline",MB_OK|MB_ICONINFORMATION);
    return 0;
   }
   clock.seek(position);
  }
  timeline_tick=GetTickCount64();
  refresh_timeline(w);
  update_timeline_media();
  return 0;
 }
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&(LOWORD(a)==545||LOWORD(a)==546)){
  const bool changed=LOWORD(a)==545?clone_timeline_history.undo(hybrid_project_session.media_timeline(),hybrid_project_session.assets()):clone_timeline_history.redo(hybrid_project_session.media_timeline(),hybrid_project_session.assets());
  if(changed){clone_timeline_waveforms.clear();clone_timeline_video_thumbnails.clear();refresh_timeline(w);update_timeline_media();InvalidateRect(timeline_canvas,nullptr,FALSE);}
  SetDlgItemTextW(w,255,changed?(LOWORD(a)==545?L"Timeline edit undone. Save the project to keep it.":L"Timeline edit redone. Save the project to keep it."):L"No timeline edit available in that history direction.");
  return 0;
 }
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&LOWORD(a)>=541&&LOWORD(a)<=544){
  RECT rc{};if(timeline_canvas)GetClientRect(timeline_canvas,&rc);
  clone_timeline_viewport.configure(double((std::max)(1L,rc.right)),clone_timeline_zoom,clone_timeline_scroll_ms);
  if(LOWORD(a)==541||LOWORD(a)==542){
   const double next=clone_timeline_zoom*(LOWORD(a)==542?1.25:0.8);
   clone_timeline_zoom=(std::max)(1.0,(std::min)(10000.0,next));
   clone_timeline_viewport.set_zoom(clone_timeline_zoom);
  }else{
   const std::uint64_t step=static_cast<std::uint64_t>(10000.0*100.0/clone_timeline_zoom);
   if(LOWORD(a)==543)clone_timeline_scroll_ms=clone_timeline_scroll_ms>step?clone_timeline_scroll_ms-step:0U;
   else if(step<=(std::numeric_limits<std::uint64_t>::max)()-clone_timeline_scroll_ms)clone_timeline_scroll_ms+=step;
   clone_timeline_viewport.scroll_to(clone_timeline_scroll_ms);
  }
  InvalidateRect(timeline_canvas,nullptr,FALSE);return 0;
 }
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&LOWORD(a)>=277&&LOWORD(a)<=279){
  start_long_audio(w,LOWORD(a)==277?mtb::app::LongAudioMode::ImportMp4WithAudio:
                     LOWORD(a)==278?mtb::app::LongAudioMode::SyncWavToVideo:mtb::app::LongAudioMode::AppendRecording);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==281&&HIWORD(a)==BN_CLICKED){
  if(media_import.busy()){media_import.cancel();show_import_progress(w);}
  return 0;
 }
 if(m==WM_TIMER&&a==7){poll_long_audio(w);return 0;}
 if(m==WM_TIMER&&a==90){
  using mtb::app::window_self_test::Step;
  // Closes a separate window and checks it really went (its WM_DESTROY
  // clears the handle).
  auto close_window=[](HWND& handle){
   if(!handle||!IsWindow(handle))return false;
   DestroyWindow(handle);
   return handle==nullptr;
  };
  bool ok=false;
  const HINSTANCE instance=GetModuleHandleW(nullptr);
  switch(window_self_test_runner.current()){
   case Step::OpenStagePlay:ok=mtb::app::stage_play_window::open(instance);break;
   case Step::CloseStagePlay:ok=close_window(mtb::app::stage_play_window::window_handle);break;
   case Step::OpenSurvivalPlay:ok=mtb::app::survival_play_window::open(instance);break;
   case Step::CloseSurvivalPlay:ok=close_window(mtb::app::survival_play_window::window_handle);break;
   case Step::OpenCharacterBuilder:ok=mtb::app::character_window::open(instance,character_model,character_folder);break;
   case Step::CloseCharacterBuilder:ok=close_window(mtb::app::character_window::window_handle);break;
   // Every workspace page through the list: its own band shows, others and
   // the tiles do not. With MTB_SELF_TEST_SCREENSHOTS set, each page is
   // saved as a BMP there (CI keeps them with the build).
   case Step::StudioPages:{
    if(!studio_mode){window_self_test_runner.note("classic layout: skipped");ok=true;break;}
    wchar_t folder[32768]{};
    const DWORD length=GetEnvironmentVariableW(L"MTB_SELF_TEST_SCREENSHOTS",folder,32768);
    const bool shots=length&&length<32768;
    const auto pages=mtb::app::studio::pages(panel_sections);
    ok=pages.size()==studio_nav.size();
    unsigned saved=0;
    for(std::size_t i=0;ok&&i<pages.size();++i){
     SendMessageW(w,WM_COMMAND,MAKEWPARAM(static_cast<WORD>(studio_nav_base+i),BN_CLICKED),reinterpret_cast<LPARAM>(studio_nav[i]));
     ok=studio_page==pages[i]&&IsWindowVisible(studio_nav[i]);
     for(std::size_t t=0;ok&&t<studio_tiles.size();++t)ok=IsWindowVisible(studio_tiles[t])==(pages[i].dashboard?TRUE:FALSE);
     // One known control per page where there is one: the dialogue list.
     if(ok)ok=(IsWindowVisible(GetDlgItem(w,303))!=FALSE)==(!pages[i].dashboard&&pages[i].panel==mtb::app::PanelId::TextEditor);
     if(ok&&shots){
      RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
      RECT rc{};GetClientRect(w,&rc);
      HDC screen=GetDC(w);HDC mem=CreateCompatibleDC(screen);
      BITMAPINFO info{};info.bmiHeader.biSize=sizeof(info.bmiHeader);info.bmiHeader.biWidth=rc.right;info.bmiHeader.biHeight=rc.bottom;
      info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=24;info.bmiHeader.biCompression=BI_RGB;
      void* bits=nullptr;HBITMAP bmp=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0);
      if(bmp&&bits){
       HGDIOBJ old_bmp=SelectObject(mem,bmp);
       PrintWindow(w,mem,PW_CLIENTONLY|PW_RENDERFULLCONTENT);
       SelectObject(mem,old_bmp);
       const DWORD stride=((static_cast<DWORD>(rc.right)*3+3)&~3u),size=stride*static_cast<DWORD>(rc.bottom);
       BITMAPFILEHEADER head{};head.bfType=0x4D42;head.bfOffBits=sizeof(head)+sizeof(info.bmiHeader);head.bfSize=head.bfOffBits+size;
       wchar_t name[64]{};swprintf_s(name,L"page-%02u.bmp",static_cast<unsigned>(i));
       std::ofstream out(std::filesystem::path(folder)/name,std::ios::binary);
       out.write(reinterpret_cast<const char*>(&head),sizeof(head));
       out.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof(info.bmiHeader));
       out.write(static_cast<const char*>(bits),size);
       if(out)++saved;
      }
      if(bmp)DeleteObject(bmp);
      DeleteDC(mem);ReleaseDC(w,screen);
     }
    }
    window_self_test_runner.note(std::to_string(pages.size())+" pages"+(shots?", "+std::to_string(saved)+" screenshots":""));
    show_studio_page(w,{});                                          // back to the Dashboard
    break;}
   // The fighting preview's match runs on the 10 ms input timer: tick its
   // box as a click would, then check frames advanced before unticking.
   case Step::StartFightingPreview:
    CheckDlgButton(w,142,BST_CHECKED);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(142,BN_CLICKED),reinterpret_cast<LPARAM>(GetDlgItem(w,142)));
    window_self_test_fighting_start=fighting_preview_frame;
    ok=fighting_preview_active;break;
   case Step::StopFightingPreview:
    ok=fighting_preview_active&&fighting_preview_frame>window_self_test_fighting_start;
    CheckDlgButton(w,142,BST_UNCHECKED);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(142,BN_CLICKED),reinterpret_cast<LPARAM>(GetDlgItem(w,142)));
    ok=ok&&!fighting_preview_active;break;
   // A small stage built through the editor's own fields and buttons, in a
   // new project that is never saved (no project file, so nothing is written).
   case Step::CreateProject:
    SendMessageW(sim_make_engine_control,CB_SETCURSEL,static_cast<int>(mtb::sim_make::EngineId::Platformer),0);
    if(project_name_control)SetWindowTextW(project_name_control,L"Self-test stage");
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(159,BN_CLICKED),0);
    ok=hybrid_project_session.open()&&active_project_file.empty()&&hybrid_project_session.stage_objects().objects().empty();
    break;
   case Step::AddGround:
    SendDlgItemMessageW(w,261,CB_SETCURSEL,static_cast<WPARAM>(mtb::stage::ObjectKind::Static),0);
    SetDlgItemInt(w,262,0,TRUE);SetDlgItemInt(w,263,300,TRUE);SetDlgItemInt(w,264,700,FALSE);SetDlgItemInt(w,265,40,FALSE);
    SetDlgItemTextW(w,273,L"");
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(266,BN_CLICKED),0);
    ok=hybrid_project_session.stage_objects().objects().size()==1;
    break;
   case Step::AddStartPoint:
    SetDlgItemInt(w,262,20,TRUE);SetDlgItemInt(w,263,252,TRUE);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(268,BN_CLICKED),0);
    ok=hybrid_project_session.stage_checkpoints().size()==1&&hybrid_project_session.stage_checkpoints().active_id()!=0;
    break;
   case Step::UndoRedo:
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(293,BN_CLICKED),0);
    ok=hybrid_project_session.stage_checkpoints().size()==0&&hybrid_project_session.stage_objects().objects().size()==1;
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(294,BN_CLICKED),0);
    ok=ok&&hybrid_project_session.stage_checkpoints().size()==1;
    break;
   case Step::EditGround:{
    auto& objects=hybrid_project_session.stage_objects();
    if(objects.objects().size()!=1)break;
    const auto ground=objects.objects().front().visual.id;
    select_stage_item(w,static_cast<LPARAM>(ground));
    SetDlgItemInt(w,301,16,FALSE);                                   // grid step
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(298,BN_CLICKED),0);         // nudge right one step
    const auto* moved=objects.find(ground);
    ok=moved&&moved->visual.bounds.x==16;
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(302,BN_CLICKED),0);         // snap: already on the grid
    ok=ok&&objects.find(ground)&&objects.find(ground)->visual.bounds.x==16;
    select_stage_item(w,static_cast<LPARAM>(ground));
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(295,BN_CLICKED),0);         // duplicate beside it
    ok=ok&&objects.objects().size()==2;
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(293,BN_CLICKED),0);         // undo the duplicate
    ok=ok&&hybrid_project_session.stage_objects().objects().size()==1&&
       hybrid_project_session.stage_objects().objects().front().visual.bounds.x==16;
    // The stage view: drag the ground down (the start point would float:
    // refused), then 16 units left (taken), then undo it.
    {
     namespace view=mtb::app::stage_view_window;
     SendMessageW(w,WM_COMMAND,MAKEWPARAM(315,BN_CLICKED),0);
     bool viewed=view::window_handle!=nullptr;
     // Returns the whole stage units the drop should move by, as the view
     // rounds them from the pixels actually sent.
     const auto drag=[&](double dx,double dy){
      const auto& g=hybrid_project_session.stage_objects().objects().front().visual.bounds;
      const auto v=view::view_for(view::window_handle,hybrid_project_session.stage_objects(),hybrid_project_session.stage_checkpoints());
      const int x=int(std::lround(v.screen_x(g.x+g.width/2))),y=int(std::lround(v.screen_y(g.y+g.height/2)));
      const int tx=int(std::lround(x+dx*v.scale)),ty=int(std::lround(y+dy*v.scale));
      SendMessageW(view::window_handle,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
      SendMessageW(view::window_handle,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM((x+tx)/2,(y+ty)/2));
      SendMessageW(view::window_handle,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(tx,ty));
      SendMessageW(view::window_handle,WM_LBUTTONUP,0,MAKELPARAM(tx,ty));
      return std::round((tx-x)/v.scale);
     };
     if(viewed){
      // A known size, whatever the desktop gives a new tool window here.
      if(IsIconic(view::window_handle))ShowWindow(view::window_handle,SW_RESTORE);
      SetWindowPos(view::window_handle,nullptr,0,0,960,520,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
      {
       RECT rc{};GetClientRect(view::window_handle,&rc);
       const auto v=view::view_for(view::window_handle,hybrid_project_session.stage_objects(),hybrid_project_session.stage_checkpoints());
       window_self_test_runner.note("stage view client "+std::to_string(rc.right)+" x "+std::to_string(rc.bottom)+", scale "+std::to_string(v.scale));
      }
      const auto undo_before=stage_history.undo_count();
      const double ground_y=objects.objects().front().visual.bounds.y;  // Snap above put it on the grid
      drag(0,300);                                                  // beyond the 4 player heights a start point may drop
      viewed=objects.objects().front().visual.bounds.y==ground_y&&stage_history.undo_count()==undo_before;
      const double moved_by=drag(-16,0);
      const auto& b=objects.objects().front().visual.bounds;
      if(b.x!=16+moved_by)window_self_test_runner.note("stage view: ground at x "+std::to_string(b.x)+", expected "+std::to_string(16+moved_by));
      if(!(moved_by<0)||b.y!=ground_y||stage_history.undo_count()!=undo_before+1)
       window_self_test_runner.note("stage view: moved by "+std::to_string(moved_by)+", y "+std::to_string(b.y)+
        ", undo steps "+std::to_string(stage_history.undo_count()-undo_before));
      viewed=viewed&&moved_by<0&&b.x==16+moved_by&&b.y==ground_y&&stage_history.undo_count()==undo_before+1;
      SendMessageW(w,WM_COMMAND,MAKEWPARAM(293,BN_CLICKED),0);       // undo the drag
      viewed=viewed&&objects.objects().front().visual.bounds.x==16;
      if(objects.objects().front().visual.bounds.x!=16)window_self_test_runner.note("stage view: undo left the ground at x "+
        std::to_string(objects.objects().front().visual.bounds.x));
      view::close();
     }
     if(!viewed)window_self_test_runner.note("stage view drag failed");
     ok=ok&&viewed;
    }
    break;}
   // Dialogue panel through its buttons: add two lines (one with non-English
   // text, one placed at the playhead), refuse a backwards line, change the
   // first, remove the second. ReopenProject checks the result was saved.
   case Step::EditDialogue:{
    const auto& track=hybrid_project_session.dialogue();
    if(track.size()!=0)break;
    const auto click=[w](int id){SendMessageW(w,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),0);};
    show_dialogue_fields(w,{L"400",L"2500",L"fr-CA",self_test_dialogue_text});
    click(308);                                                      // Add line
    ok=track.size()==1&&track.cues().front().locale=="fr-CA";
    show_dialogue_fields(w,{L"",L"",L"en",L"Second line"});
    click(311);                                                      // Start at playhead
    ok=ok&&control_text(w,304)==std::to_wstring(hybrid_project_session.media_playback().position_ms());
    click(308);
    ok=ok&&track.size()==2;
    const auto first=track.find(1);
    show_dialogue_fields(w,{L"3000",L"400",L"fr-CA",self_test_dialogue_text});
    refresh_dialogue(w,1);click(309);                                // backwards: refused
    ok=ok&&first&&track.find(1)->end_ms==2500&&control_text(w,312).find(L"after start")!=std::wstring::npos;
    show_dialogue_fields(w,{L"400",L"3000",L"fr-CA",self_test_dialogue_text});
    refresh_dialogue(w,1);click(309);                                // Change selected
    refresh_dialogue(w,2);click(310);                                // Remove selected
    ok=ok&&track.size()==1&&track.cues().front().id==1&&track.cues().front().end_ms==3000&&
       mtb::text::utf8_to_wide(track.cues().front().text)==self_test_dialogue_text;
    // The Video scenes window: change a scene through its fields, undo it in
    // one step, copy it, undo the copy, and leave the project as it was.
    {
     namespace scenes=mtb::app::clone_mode_window;
     auto& list=hybrid_project_session.video_scenes();
     const bool added=list.add({9001,9001,0,4000,0,"SelfTest scene",""});
     SendMessageW(w,WM_COMMAND,MAKEWPARAM(316,BN_CLICKED),0);
     bool fine=added&&scenes::window_handle!=nullptr;
     if(fine){
      HWND sw=scenes::window_handle;
      scenes::refresh();
      SendDlgItemMessageW(sw,scenes::List,LB_SETCURSEL,0,0);
      SendMessageW(sw,WM_COMMAND,MAKEWPARAM(scenes::List,LBN_SELCHANGE),0);
      fine=scenes::field(scenes::Name)=="SelfTest scene"&&scenes::field(scenes::To)=="0:04.000";
      SetDlgItemTextW(sw,scenes::Name,L"Sc\u00e8ne d'essai");
      SetDlgItemTextW(sw,scenes::From,L"0:01");
      SetDlgItemTextW(sw,scenes::Place,L"0:02.500");
      SendMessageW(sw,WM_COMMAND,MAKEWPARAM(scenes::Apply,BN_CLICKED),0);
      const auto* s=list.find(9001);
      fine=fine&&s&&s->name=="Sc\xC3\xA8ne d'essai"&&s->source_start_ms==1000&&s->timeline_start_ms==2500;
      SetDlgItemTextW(sw,scenes::To,L"0:00.500");                   // before From: refused
      SendMessageW(sw,WM_COMMAND,MAKEWPARAM(scenes::Apply,BN_CLICKED),0);
      fine=fine&&list.find(9001)->source_end_ms==4000&&scenes::status.rfind(L"Not changed",0)==0;
      SendMessageW(sw,WM_COMMAND,MAKEWPARAM(scenes::Undo,BN_CLICKED),0);   // one step back
      s=list.find(9001);
      fine=fine&&s&&s->name=="SelfTest scene"&&s->source_start_ms==0&&s->timeline_start_ms==0;
      SendMessageW(sw,WM_COMMAND,MAKEWPARAM(scenes::Duplicate,BN_CLICKED),0);
      fine=fine&&list.scenes().size()==2&&SendDlgItemMessageW(sw,scenes::List,LB_GETCOUNT,0,0)==2;
      SendMessageW(sw,WM_COMMAND,MAKEWPARAM(scenes::Undo,BN_CLICKED),0);
      fine=fine&&list.scenes().size()==1;
      window_self_test_runner.note("video scenes: "+mtb::text::wide_to_utf8(scenes::status));
      scenes::close();
     }
     list.remove(9001);
     reset_clone_mode(w,false);
     ok=ok&&fine&&list.scenes().empty();
    }
    break;}
   // Speak the remaining line with Windows' default voice (skipped when the
   // machine has no voices).
   case Step::SpeakDialogue:{
    const auto voices=mtb::audio::WindowsSpeechProvider::voices();
    window_self_test_runner.note(std::to_string(voices.size())+" Windows voice(s)"+(voices.empty()?": skipped":""));
    if(voices.empty()){ok=true;break;}
    refresh_dialogue(w,1);
    SendDlgItemMessageW(w,313,CB_SETCURSEL,0,0);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(314,BN_CLICKED),0);
    ok=control_text(w,312).rfind(L"Spoke line 1 (",0)==0;
    window_self_test_runner.note(mtb::text::wide_to_utf8(control_text(w,312)));
    stop_spoken_preview();
    break;}
   // Save through the Save Project button to a temporary folder whose name
   // has spaces and non-English characters.
   case Step::SaveProject:{
    std::error_code error;
    std::filesystem::remove_all(window_self_test_folder(),error);
    std::filesystem::create_directories(window_self_test_folder(),error);
    save_without_dialog=window_self_test_folder()/L"Self-test stage.mtbx";
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(160,BN_CLICKED),0);
    ok=active_project_file==window_self_test_folder()/L"Self-test stage.mtbx"&&std::filesystem::is_regular_file(active_project_file,error);
    ok=write_self_test_blueprint(window_self_test_folder())&&ok;
    break;}
   // Now the project has a folder: speaking keeps the take there and links it
   // to the line, and "Play kept voice" loads that file back and plays it on
   // the mixer. Saving again keeps the project clean for the steps after this.
   case Step::PlayKeptVoice:{
    const auto voices=mtb::audio::WindowsSpeechProvider::voices();
    if(voices.empty()){window_self_test_runner.note("no Windows voices: skipped");ok=true;break;}
    refresh_dialogue(w,1);
    SendDlgItemMessageW(w,313,CB_SETCURSEL,0,0);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(314,BN_CLICKED),0);
    stop_spoken_preview();
    const auto* line=hybrid_project_session.dialogue().find(1);
    ok=line&&line->voice_asset_id&&control_text(w,312).find(L"Kept in the project as voice asset")!=std::wstring::npos;
    window_self_test_runner.note(mtb::text::wide_to_utf8(control_text(w,312)));
    if(!ok)break;
    refresh_dialogue(w,1);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(317,BN_CLICKED),0);
    ok=control_text(w,312).rfind(L"Playing kept voice ",0)==0&&kept_voice_preview.valid();
    window_self_test_runner.note(mtb::text::wide_to_utf8(control_text(w,312)));
    if(kept_voice_preview.valid())(void)hybrid_engine.audio_mixer().stop(kept_voice_preview);
    kept_voice_preview={};
    {
     const auto saved=active_project_file;
     save_without_dialog=saved; // a second Save would otherwise open the file dialog
     SendMessageW(w,WM_COMMAND,MAKEWPARAM(160,BN_CLICKED),0);
     std::error_code error;
     ok=ok&&active_project_file==saved&&save_without_dialog.empty()&&std::filesystem::is_regular_file(saved,error);
    }
    break;}
   case Step::PlayProjectStage:{
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(260,BN_CLICKED),0);
    const auto& points=mtb::app::stage_play_window::game.checkpoints();
    ok=mtb::app::stage_play_window::window_handle&&points.size()==1&&points.front().x==20;  // ours, not the test level
    // The project's Blueprint ran its On Start: Print(2 + 3).
    const auto& blueprints=mtb::app::stage_play_window::blueprints;
    const bool ran=blueprints.graph_count()==1&&blueprints.problems().empty()&&!blueprints.output().empty()&&blueprints.output().front()=="Self-test: 5";
    window_self_test_runner.note("Blueprint: "+mtb::app::blueprint_runtime::status_line(blueprints)+(ran?"":" (FAILED)"));
    ok=ok&&ran;
    break;}
   // A repaint every frame while it ran must not have stopped the graph.
   case Step::CloseProjectStage:
    ok=mtb::app::stage_play_window::blueprints.problems().empty()&&mtb::app::stage_play_window::blueprints.printed()>1;
    ok=close_window(mtb::app::stage_play_window::window_handle)&&ok&&!mtb::app::stage_play_window::blueprints.running();
    break;
   // The Play button follows the project's engine: Survival Horror opens its
   // own level, not the platformer.
   case Step::PlaySurvivalProject:
    SendMessageW(sim_make_engine_control,CB_SETCURSEL,static_cast<int>(mtb::sim_make::EngineId::SurvivalHorror),0);
    if(project_name_control)SetWindowTextW(project_name_control,L"Self-test survival");
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(159,BN_CLICKED),0);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(260,BN_CLICKED),0);
    ok=hybrid_project_session.open()&&mtb::app::survival_play_window::window_handle&&!mtb::app::stage_play_window::window_handle;
    break;
   case Step::CloseSurvivalProject:ok=close_window(mtb::app::survival_play_window::window_handle);break;
   // The same Play button in an FPS Engine project opens the first-person level.
   case Step::PlayFpsProject:
    SendMessageW(sim_make_engine_control,CB_SETCURSEL,static_cast<int>(mtb::sim_make::EngineId::Fps),0);
    if(project_name_control)SetWindowTextW(project_name_control,L"Self-test FPS");
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(159,BN_CLICKED),0);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(260,BN_CLICKED),0);
    ok=hybrid_project_session.open()&&hybrid_engine.project().setup().engine==mtb::sim_make::EngineId::Fps&&
       mtb::app::fps_play_window::window_handle&&!mtb::app::stage_play_window::window_handle&&
       !mtb::app::survival_play_window::window_handle;
    break;
   // It ran meanwhile: the level is still in play and nothing went non-finite.
   case Step::CloseFpsProject:{
    const auto& body=mtb::app::fps_play_window::game.player().body;
    ok=body.valid()&&close_window(mtb::app::fps_play_window::window_handle);
    break;
   }
   // Reopen the saved stage through the Open Project button.
   case Step::ReopenProject:
    open_without_dialog=window_self_test_folder()/L"Self-test stage.mtbx";
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(161,BN_CLICKED),0);
    ok=hybrid_project_session.open()&&
       hybrid_engine.project().setup().engine==mtb::sim_make::EngineId::Platformer&&
       hybrid_project_session.stage_objects().objects().size()==1&&
       hybrid_project_session.stage_objects().objects().front().visual.bounds.x==16&&
       hybrid_project_session.stage_checkpoints().size()==1&&
       hybrid_project_session.dialogue().size()==1&&
       hybrid_project_session.dialogue().cues().front().end_ms==3000&&
       mtb::text::utf8_to_wide(hybrid_project_session.dialogue().cues().front().text)==self_test_dialogue_text;
    break;
   // Autosave recovery: a checkpoint with the ground nudged left to x=0, a
   // later unsaved nudge to x=-16, then Recover Autosave must bring back x=0.
   // (Nudging right would pull the ground from under the start point at x=20,
   // which the editor refuses.)
   case Step::RecoverAutosave:{
    const auto& objects=hybrid_project_session.stage_objects();
    if(objects.objects().size()!=1)break;
    const auto ground=static_cast<LPARAM>(objects.objects().front().visual.id);
    SetDlgItemInt(w,301,16,FALSE);
    select_stage_item(w,ground);SendMessageW(w,WM_COMMAND,MAKEWPARAM(297,BN_CLICKED),0);
    SendMessageW(w,WM_TIMER,4,0);                                    // the one-minute checkpoint, now
    select_stage_item(w,ground);SendMessageW(w,WM_COMMAND,MAKEWPARAM(297,BN_CLICKED),0);
    const bool moved=hybrid_project_session.stage_objects().objects().front().visual.bounds.x==-16;
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(162,BN_CLICKED),0);
    const auto& after=hybrid_project_session.stage_objects().objects();
    ok=moved&&recovered_unsaved&&after.size()==1&&after.front().visual.bounds.x==0;
    break;}
   // Saving the recovered project clears the recovered state, so closing
   // the window needs no question.
   // Timeline video, when MTB_SELF_TEST_MP4 names an MP4 (CI passes the test
   // fixture); without it these steps pass as skipped.
   case Step::AddTimelineVideo:{
    wchar_t movie[32768]{};
    const DWORD length=GetEnvironmentVariableW(L"MTB_SELF_TEST_MP4",movie,32768);
    if(!length||length>=32768){window_self_test_video=false;window_self_test_runner.note("MTB_SELF_TEST_MP4 not set: timeline steps skipped");ok=true;break;}
    window_self_test_video=true;
    const auto before=hybrid_project_session.media_timeline().clips().size();
    video_without_dialog=std::filesystem::path(movie);
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(259,BN_CLICKED),0);
    ok=hybrid_project_session.media_timeline().clips().size()==before+1;
    break;}
   case Step::PlayTimeline:
    if(!window_self_test_video){ok=true;break;}
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(252,BN_CLICKED),0);   // from the start
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(250,BN_CLICKED),0);
    ok=hybrid_project_session.media_playback().playing();
    break;
   case Step::CheckTimelineVideo:{
    if(!window_self_test_video){ok=true;break;}
    const auto& clock=hybrid_project_session.media_playback();
    ok=clock.position_ms()>0&&timeline_viewport.showing_video()&&timeline_viewport.frame().width>0;
    // Name what was missing, so a failure on a slow runner can be told apart
    // from a broken picture (eaa2470 failed this step once with no detail).
    if(!ok)window_self_test_runner.note("timeline video: playhead "+std::to_string(clock.position_ms())+
      " ms, video "+(timeline_viewport.showing_video()?"shown":"not shown")+
      ", frame width "+std::to_string(timeline_viewport.frame().width));
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(252,BN_CLICKED),0);
    ok=ok&&!hybrid_project_session.media_playback().playing();
    // The project's dialogue line (400-3000 ms) shows with the subtitles once
    // the playhead is inside it, and not before.
    ok=ok&&control_text(w,256).find(self_test_dialogue_text)==std::wstring::npos;
    SetDlgItemInt(w,253,600,FALSE);SendMessageW(w,WM_COMMAND,MAKEWPARAM(254,BN_CLICKED),0);   // seek
    ok=ok&&hybrid_project_session.media_playback().position_ms()==600&&
       control_text(w,256).find(self_test_dialogue_text)!=std::wstring::npos;
    // ... and is drawn on the picture the viewport shows.
    {
     const auto& picture=timeline_picture();
     const bool drawn=timeline_viewport.showing()&&timeline_subtitles.drawing()&&
                      &picture!=&timeline_viewport.frame()&&picture.pixels!=timeline_viewport.frame().pixels;
     window_self_test_runner.note(drawn?"Dialogue line drawn on the timeline picture":"Dialogue line NOT drawn on the timeline picture");
     ok=ok&&drawn;
    }
    // Video scenes window: Find scenes on the imported fixture (Media
    // Foundation on the job's worker thread), then put the list back.
    {
     namespace scenes=mtb::app::clone_mode_window;
     auto& list=hybrid_project_session.video_scenes();
     const auto before=list;
     SendMessageW(w,WM_COMMAND,MAKEWPARAM(316,BN_CLICKED),0);
     bool fine=scenes::window_handle!=nullptr;
     if(fine){
      HWND sw=scenes::window_handle;
      scenes::refresh();
      const auto asset=scenes::selected_video();
      fine=asset!=0;
      if(fine){
       SendMessageW(sw,WM_COMMAND,MAKEWPARAM(scenes::Find,BN_CLICKED),0);
       fine=scenes::find_job.busy()&&scenes::find_job.wait_for(std::chrono::seconds(30));
       SendMessageW(sw,WM_TIMER,scenes::find_timer,0);                 // commit
       std::size_t found=0;
       for(const auto& scene:list.scenes())found+=scene.source_video_asset_id==asset?1U:0U;
       fine=fine&&found>0&&!scenes::find_job.busy()&&scenes::status.find(L"found in")!=std::wstring::npos;
       window_self_test_runner.note("find scenes: "+mtb::text::wide_to_utf8(scenes::status));
       // Preview: pick the first scene, drag the slider to its end and back
       // to the start; a decoded frame of the fixture arrives each time.
       std::uint64_t first=0;
       for(const auto& scene:list.scenes())if(scene.source_video_asset_id==asset){first=scene.id;break;}
       for(int i=0,n=int(SendDlgItemMessageW(sw,scenes::List,LB_GETCOUNT,0,0));i<n;++i)
        if(static_cast<std::uint64_t>(SendDlgItemMessageW(sw,scenes::List,LB_GETITEMDATA,i,0))==first){
         SendDlgItemMessageW(sw,scenes::List,LB_SETCURSEL,i,0);break;
        }
       SendMessageW(sw,WM_COMMAND,MAKEWPARAM(scenes::List,LBN_SELCHANGE),0);
       auto preview_ok=[&]{
        // Short waits: a stuck reader is reported here rather than running
        // the whole self-test past its time limit.
        const bool idle=scenes::preview_job.wait_idle(std::chrono::seconds(4));
        SendMessageW(sw,WM_TIMER,scenes::preview_timer,0);
        return idle&&scenes::preview_picture.width>0&&scenes::preview_note.empty();
       };
       bool seen=fine&&first!=0&&preview_ok();
       HWND bar=GetDlgItem(sw,scenes::Slider);
       SendMessageW(sw,WM_HSCROLL,MAKEWPARAM(SB_RIGHT,0),reinterpret_cast<LPARAM>(bar));
       seen=seen&&preview_ok()&&GetScrollPos(bar,SB_CTL)==mtb::app::clone_preview_slider_max;
       SendMessageW(sw,WM_HSCROLL,MAKEWPARAM(SB_LEFT,0),reinterpret_cast<LPARAM>(bar));
       seen=seen&&preview_ok()&&GetScrollPos(bar,SB_CTL)==0;
       window_self_test_runner.note("scene preview: "+std::string(seen?"frames shown":"no frame: ")+
         (seen?std::string():mtb::text::wide_to_utf8(scenes::preview_note)));
       fine=fine&&seen;
      }else window_self_test_runner.note("find scenes: "+mtb::text::wide_to_utf8(scenes::status));
      scenes::close();
     }
     list=before;
     reset_clone_mode(w,false);
     if(clone_workspace)clone_workspace->retire_snapshot();  // Find wrote one
     ok=ok&&fine;
    }
    break;}
   // Timeline edit buttons: seek to 500 ms, Split, select the new second
   // half and Remove it; the first half must still preview video when paused.
   case Step::EditTimeline:{
    if(!window_self_test_video){ok=true;break;}
    auto& timeline=hybrid_project_session.media_timeline();
    const auto before=timeline.clips().size();
    std::vector<std::uint64_t> ids_before;for(const auto& clip:timeline.clips())ids_before.push_back(clip.id);
    SetDlgItemInt(w,253,500,FALSE);SendMessageW(w,WM_COMMAND,MAKEWPARAM(254,BN_CLICKED),0);   // seek
    const auto list=GetDlgItem(w,282);
    auto select_clip=[&](std::uint64_t id){
     const auto count=SendMessageW(list,LB_GETCOUNT,0,0);
     for(LRESULT i=0;i<count;++i)
      if(static_cast<std::uint64_t>(SendMessageW(list,LB_GETITEMDATA,static_cast<WPARAM>(i),0))==id){SendMessageW(list,LB_SETCURSEL,static_cast<WPARAM>(i),0);return true;}
     return false;
    };
    if(!list||ids_before.empty()||!select_clip(ids_before.back()))break;
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(283,BN_CLICKED),0);                                // Split
    if(timeline.clips().size()!=before+1)break;
    std::uint64_t added=0;
    for(const auto& clip:timeline.clips())
     if(std::find(ids_before.begin(),ids_before.end(),clip.id)==ids_before.end())added=clip.id;
    if(!added||!select_clip(added))break;
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(287,BN_CLICKED),0);                                // Remove
    if(timeline.clips().size()!=before)break;
    SetDlgItemInt(w,253,100,FALSE);SendMessageW(w,WM_COMMAND,MAKEWPARAM(254,BN_CLICKED),0);
    ok=timeline_viewport.showing_video()&&timeline_viewport.frame().width>0;
    break;}
   case Step::SaveRecovered:
    save_without_dialog=window_self_test_folder()/L"Self-test stage.mtbx";
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(160,BN_CLICKED),0);
    ok=!recovered_unsaved&&active_project_file==window_self_test_folder()/L"Self-test stage.mtbx";
    break;
   case Step::CheckHardware:{
    // Background detection must finish; the NPU capability must match what
    // Windows reported, and the status text must show the hardware line.
    if(hardware_detection.valid())hardware_detection.wait_for(std::chrono::seconds(15));
    collect_hardware();refresh_status();
    std::wstring shown;
    if(status_label){shown.resize(size_t(GetWindowTextLengthW(status_label))+1);shown.resize(size_t(GetWindowTextW(status_label,shown.data(),int(shown.size()))));}
    ok=hardware_ready&&system_info.logical_cores>=1&&system_info.total_ram>0&&
       hardware.npu==(system_info.npu==mtb::system::Detection::Detected)&&
       hardware_line.find(L"NPU: ")!=std::wstring::npos&&shown.find(L"Hardware: ")!=std::wstring::npos;
    window_self_test_runner.note(mtb::text::wide_to_utf8(hardware_line));
    const bool temporal_ok=temporal_preview_self_test();
    window_self_test_runner.note(temporal_ok?"WARP HDR temporal 48x32 to 96x64: four frames, pixel readback and smaller chain restart passed":"WARP HDR temporal failed");
    ok=ok&&temporal_ok;
#ifdef MTB_PREVIEW_DXR
    if(mtb::graphics::preview_dxc_module()){
     bool compiled=!mtb::graphics::preview_bytecode(true).empty();
     window_self_test_runner.note(compiled?"DXR inline shadow shader compiled (cs_6_5)":"DXR shader compilation failed");
     ok=ok&&compiled;
    }else window_self_test_runner.note("DXR compilation skipped: compiler unavailable");
#else
    window_self_test_runner.note("DXR compilation skipped: SDK headers unavailable");
#endif
    // The graphics quality governor: never more than one update per frame.
    if(graphics_quality.started()){
     ok=ok&&graphics_quality.refused_updates()==0&&graphics_quality.governor_updates()>0;
     window_self_test_runner.note(mtb::text::wide_to_utf8(graphics_quality.status_text())+
      " | governor updates "+std::to_string(graphics_quality.governor_updates())+
      ", refused "+std::to_string(graphics_quality.refused_updates()));
    }else window_self_test_runner.note("graphics quality: not started (no presented DX12 preview frame)");
    break;}
   case Step::CloseMainWindow:
    KillTimer(w,90);
    window_self_test_runner.record(true);
    try{
     std::ofstream log(std::filesystem::temp_directory_path()/L"MTBStudioX-window-self-test.txt",std::ios::binary);
     log<<window_self_test_runner.log();
    }catch(...){}
    PostMessageW(w,WM_CLOSE,0,0);
    return 0;
   case Step::Finished:KillTimer(w,90);return 0;
  }
  window_self_test_runner.record(ok);
  return 0;
 }
 if(m==WM_HSCROLL&&b&&reinterpret_cast<HWND>(b)==GetDlgItem(w,288)){
  auto& clock=hybrid_project_session.media_playback();
  const auto bar=reinterpret_cast<HWND>(b);
  SCROLLINFO info{};info.cbSize=sizeof(info);info.fMask=SIF_ALL;
  if(!GetScrollInfo(bar,SB_CTL,&info))return 0;
  long long position=info.nPos;
  const long long step=(std::max)(1LL,static_cast<long long>(info.nMax)/50);
  switch(LOWORD(a)){
   case SB_LINELEFT:position-=1000;break;case SB_LINERIGHT:position+=1000;break;
   case SB_PAGELEFT:position-=step;break;case SB_PAGERIGHT:position+=step;break;
   case SB_THUMBTRACK:case SB_THUMBPOSITION:position=info.nTrackPos;break;
   case SB_LEFT:position=0;break;case SB_RIGHT:position=info.nMax;break;
   default:return 0;
  }
  position=(std::max)(0LL,(std::min)(position,static_cast<long long>(info.nMax)));
  if(clock.duration_ms()&&clock.seek(static_cast<std::uint64_t>(position))){
   timeline_tick=GetTickCount64();
   refresh_timeline(w);update_timeline_media();
  }
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==303&&HIWORD(a)==LBN_SELCHANGE){
  if(const auto* cue=hybrid_project_session.dialogue().find(selected_dialogue_id(w)))
   show_dialogue_fields(w,mtb::app::dialogue_edit::fields_of(*cue));
  return 0;
 }
 // Speak the selected dialogue line with the chosen Windows voice (free,
 // offline) and play it as a preview.
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&LOWORD(a)==314){
  const auto id=selected_dialogue_id(w);
  const auto* cue=id?hybrid_project_session.dialogue().find(id):nullptr;
  if(!cue){SetDlgItemTextW(w,312,L"Select a dialogue line to speak.");return 0;}
  const auto choice=SendDlgItemMessageW(w,313,CB_GETCURSEL,0,0);
  const std::wstring voice=choice>=0&&static_cast<std::size_t>(choice)<windows_voice_ids.size()?windows_voice_ids[static_cast<std::size_t>(choice)]:L"default";
  std::vector<std::uint8_t> wav;
  const auto spoken=windows_speech.synthesize({cue->text,cue->locale,mtb::text::wide_to_utf8(voice),"line.wav"},wav)?
   mtb::audio::AudioAssetImporter::import_bytes("line.wav",wav):mtb::audio::AudioImportResult{};
  if(!spoken){
   SetDlgItemTextW(w,312,windows_voice_ids.size()>1?L"That voice could not speak this line.":L"No Windows voices are installed (Settings > Time & language > Speech).");
   return 0;
  }
  // Keep the take in the saved project and link it to the line.
  std::uint64_t kept=0;std::wstring why;
  const bool keep_ok=mtb::app::dialogue_voice::keep(hybrid_project_session,active_project_file,id,wav,kept,why);
  if(keep_ok)refresh_dialogue(w,static_cast<LPARAM>(id));
  stop_spoken_preview();
  spoken_preview=std::move(wav);
  const bool playing=PlaySoundW(reinterpret_cast<LPCWSTR>(spoken_preview.data()),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT)!=FALSE;
  wchar_t text[320]{};
  swprintf_s(text,L"Spoke line %llu (%.1f s)%s %s",static_cast<unsigned long long>(id),
             spoken.asset.metadata.duration_seconds,playing?L".":L"; no sound device to play it on.",
             keep_ok?(L"Kept in the project as voice asset "+std::to_wstring(kept)+L"; save to keep it.").c_str():why.c_str());
  SetDlgItemTextW(w,312,text);
  return 0;
 }
 // Play the selected line's kept voice from the saved project through the
 // app's mixer (the Voice bus), the same path the timeline uses.
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&LOWORD(a)==317){
  const auto id=selected_dialogue_id(w);
  const auto* cue=id?hybrid_project_session.dialogue().find(id):nullptr;
  if(!cue){SetDlgItemTextW(w,312,L"Select a dialogue line to play.");return 0;}
  if(!cue->voice_asset_id){SetDlgItemTextW(w,312,L"This line has no kept voice yet. Save the project, then use Speak selected line.");return 0;}
  if(active_project_file.empty()){SetDlgItemTextW(w,312,L"Save the project first; kept voices live in its folder.");return 0;}
  auto& mixer=hybrid_engine.audio_mixer();
  if(kept_voice_preview.valid())(void)mixer.stop(kept_voice_preview);
  kept_voice_preview={};
  const auto& session=hybrid_project_session;
  mtb::app::KeptDialogueVoices voices(active_project_file.parent_path(),session.assets(),session.setup().engine);
  auto audio=voices.ready()?voices.load_voice(cue->voice_asset_id):nullptr;
  if(!audio){
   SetDlgItemTextW(w,312,(L"Voice asset "+std::to_wstring(cue->voice_asset_id)+L" could not be loaded from the project folder. Speak the line again to replace it.").c_str());
   return 0;
  }
  const double seconds=static_cast<double>(audio->samples.size()/audio->channels)/audio->sample_rate;
  kept_voice_preview=mtb::audio::preview_dialogue_cue(session.dialogue(),id,session.assets(),session.setup().engine,std::move(audio),mixer);
  wchar_t text[200]{};
  if(kept_voice_preview.valid())
   swprintf_s(text,L"Playing kept voice %llu for line %llu (%.1f s)%s",static_cast<unsigned long long>(cue->voice_asset_id),static_cast<unsigned long long>(id),seconds,
              hybrid_engine.audio().status()==mtb::audio::AudioStatus::Running?L".":L"; no sound device is running, so it is silent.");
  else swprintf_s(text,L"Kept voice %llu loaded but could not be played.",static_cast<unsigned long long>(cue->voice_asset_id));
  SetDlgItemTextW(w,312,text);
  return 0;
 }
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&LOWORD(a)>=308&&LOWORD(a)<=311){
  if(!hybrid_project_session.open()){SetDlgItemTextW(w,312,L"Create or open a project first.");return 0;}
  auto& track=hybrid_project_session.dialogue();
  std::wstring why;std::uint64_t keep=selected_dialogue_id(w);bool ok=true;
  switch(LOWORD(a)){
   case 308:{std::uint64_t id=0;ok=mtb::app::dialogue_edit::add(track,dialogue_fields(w),id,why);if(ok)keep=id;break;}
   case 309:ok=mtb::app::dialogue_edit::update(track,keep,dialogue_fields(w),why);break;
   case 310:ok=mtb::app::dialogue_edit::remove(track,keep,why);if(ok)keep=0;break;
   case 311:show_dialogue_fields(w,mtb::app::dialogue_edit::at_playhead(hybrid_project_session.media_playback().position_ms(),dialogue_fields(w)));return 0;
  }
  if(!ok){SetDlgItemTextW(w,312,why.c_str());return 0;}
  refresh_dialogue(w,keep);refresh_timeline(w);
  return 0;
 }
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&LOWORD(a)>=283&&LOWORD(a)<=287){
  using mtb::app::timeline_edit::Edit;
  const Edit edits[]={Edit::Split,Edit::MoveHere,Edit::TrimStart,Edit::TrimEnd,Edit::Remove};
  const auto edit=edits[LOWORD(a)-283];
  const auto list=GetDlgItem(w,282);
  const auto index=list?SendMessageW(list,LB_GETCURSEL,0,0):LB_ERR;
  const auto id=index==LB_ERR?0:SendMessageW(list,LB_GETITEMDATA,static_cast<WPARAM>(index),0);
  auto& clock=hybrid_project_session.media_playback();
  // Edits are made with the timeline paused, then the sound starts again from
  // the edited clips.
  const bool was_playing=clock.playing();
  if(was_playing)clock.pause();
  std::wstring why;
  if(!mtb::app::timeline_edit::apply(hybrid_project_session,edit,id==LB_ERR?0:static_cast<std::uint64_t>(id),clock.position_ms(),why)){
   SetDlgItemTextW(w,255,why.c_str());
   if(was_playing)clock.play();
   return 0;
  }
  timeline_audio.stop();
  if(clock.position_ms()>clock.duration_ms())clock.stop();
  else if(was_playing)clock.play();
  refresh_timeline(w);update_timeline_media();
  const auto done=std::wstring(mtb::app::timeline_edit::edit_name(edit))+L" done. Save the project to keep it.";
  SetDlgItemTextW(w,255,done.c_str());
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==259&&HIWORD(a)==BN_CLICKED){
  if(active_project_file.empty()||!hybrid_project_session.open()||hybrid_engine.asset_imports().busy()){
   SetDlgItemTextW(w,255,L"Save the project and finish other imports first.");return 0;
  }
  wchar_t video_file[32768]{};
  OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=w;
  dialog.lpstrFile=video_file;dialog.nMaxFile=32768;
  dialog.lpstrFilter=L"MP4 video\0*.mp4\0";
  dialog.lpstrTitle=L"Add video to timeline (picture only)";
  dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
  if(!video_without_dialog.empty()){
   const auto known=video_without_dialog.wstring();video_without_dialog.clear();
   if(known.size()>=32768)return 0;
   std::copy(known.begin(),known.end(),video_file);video_file[known.size()]=L'\0';
  }else if(!GetOpenFileNameW(&dialog))return 0;
  if(!mtb::app::import_mp4(hybrid_project_session,active_project_file,video_file)){
   SetDlgItemTextW(w,255,L"Import failed. Use a readable H.264 MP4 up to 128 MiB.");return 0;
  }
  SendMessageW(w,WM_COMMAND,MAKEWPARAM(231,BN_CLICKED),0);
  refresh_timeline(w);
  SetDlgItemTextW(w,255,L"Video appended without audio. Save project to keep it.");
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==257&&HIWORD(a)==BN_CLICKED){
  const auto list=GetDlgItem(w,232);
  int selected=-1;
  const auto count=SendMessageW(list,LB_GETSELITEMS,1,reinterpret_cast<LPARAM>(&selected));
  const auto id=count==1?SendMessageW(list,LB_GETITEMDATA,selected,0):LB_ERR;
  const auto* asset=id==LB_ERR?nullptr:hybrid_project_session.assets().find(static_cast<std::uint64_t>(id));
  if(!asset||asset->state!=mtb::sim_make::AssetState::Imported||active_project_file.empty()){
   SetDlgItemTextW(w,235,L"Save the project, then select one imported asset.");return 0;
  }
  const auto video_path=app_media_source.video_path(asset->id);
  if(!video_path.empty()){
   const bool added=mtb::app::append_mp4(hybrid_project_session,asset->id,video_path);
   refresh_timeline(w);
   SetDlgItemTextW(w,255,added?L"Video appended. Save project.":L"Could not add the selected video.");
   return 0;
  }
  const auto& timeline=hybrid_project_session.media_timeline();
  mtb::sim_make::MediaTimelineClip clip;
  clip.id=1;while(timeline.find(clip.id))++clip.id;
  clip.asset_id=static_cast<std::uint64_t>(id);
  clip.start_ms=hybrid_project_session.media_playback().clips_end_ms();
  if(asset->kind==mtb::sim_make::AssetKind::Audio){
   clip.track_id=1;clip.kind=mtb::sim_make::MediaClipKind::Audio;
   if(mtb::audio::project_wav(*asset)){
    // A WAV's length is in its header; a long recording is never decoded here.
    mtb::audio::WavStreamDecoder header;
    if(!header.open(active_project_file.parent_path()/mtb::utf8_path(asset->relative_source))||
       !header.duration_ms()||header.channels()>2){
     SetDlgItemTextW(w,235,L"That WAV could not be read. Use mono or stereo PCM or float.");return 0;
    }
    clip.duration_ms=header.duration_ms();
   }else{
    mtb::audio::DecodedWav decoded;
    if(!load_timeline_clip(clip.asset_id,decoded)||!decoded.format.channels||!decoded.format.sample_rate){
     SetDlgItemTextW(w,235,L"That audio asset could not be decoded.");return 0;
    }
    clip.duration_ms=(std::max<std::uint64_t>)(1,static_cast<std::uint64_t>(decoded.samples.size()/decoded.format.channels)*1000/decoded.format.sample_rate);
   }
  }else{
   // Stills hold the viewport for two seconds each.
   mtb::RgbaImage preview;
   if(!app_media_source.load_image(clip.asset_id,preview)){
    SetDlgItemTextW(w,235,L"That image asset could not be decoded.");return 0;
   }
   clip.track_id=2;clip.kind=mtb::sim_make::MediaClipKind::Image;clip.duration_ms=2000;
  }
  SetDlgItemTextW(w,235,hybrid_project_session.add_media_clip(clip)?L"Added to the end of the timeline. Save project.":L"The clip could not be added to the timeline.");
  refresh_timeline(w);
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==258&&HIWORD(a)==BN_CLICKED){
  const mtb::sim_make::MediaTimelineClip* last=nullptr;
  for(const auto& clip:hybrid_project_session.media_timeline().clips())if(!last||clip.end_ms()>=last->end_ms())last=&clip;
  if(!last){SetDlgItemTextW(w,235,L"The timeline is empty.");return 0;}
  if(!hybrid_project_session.remove_media_clip(last->id))return 0;
  auto& clock=hybrid_project_session.media_playback();
  if(clock.position_ms()>=clock.duration_ms())clock.stop();
  update_timeline_media();refresh_timeline(w);
  SetDlgItemTextW(w,235,L"Last timeline clip removed. Save project.");
  return 0;
 }
 if(m==WM_TIMER&&a==4){
  if(!recovered_unsaved&&!active_project_file.empty()&&hybrid_engine.project().open()){
   const auto recovery=mtb::app::autosave_path(active_project_file);
   if((!sync_project_stage(active_project_file)||!hybrid_engine.save_project_file(recovery,mtb::app::autosave_backups))&&status_label)
    SetWindowTextW(status_label,L"Autosave checkpoint failed; the last project file and backups remain intact.");
  }
  return 0;
 }
 if(m==WM_TIMER&&a==3&&studio_mode&&studio_inspector){
  // The inspector follows the project about once a second.
  static unsigned ticks=0;
  if(++ticks>=100){
   ticks=0;
   const auto text=studio_inspector_text();
   if(text!=control_text(w,studio_inspector_id))SetWindowTextW(studio_inspector,text.c_str());
  }
 }
 if(m==WM_TIMER&&a==3&&clone_workspace){
  // Video scenes autosave a moment after the last edit (Recovery folder).
  try{clone_workspace->poll(std::chrono::steady_clock::now());}catch(...){}
 }
 if(m==WM_TIMER&&a==3){
  auto& playhead=hybrid_project_session.media_playback();
  if(playhead.playing()){
   const auto now=GetTickCount64();
   if(now-timeline_tick>=33){
    playhead.advance(now-timeline_tick);
    timeline_tick=now;
    refresh_timeline(w);
    update_timeline_media();
   }
  }
  if(hybrid_engine.asset_imports().busy()){
   mtb::hybrid::AssetImportCompletion<std::vector<std::uint8_t>> result;
   if(hybrid_engine.asset_imports().poll(result)){
    SetDlgItemTextW(w,235,result.state==mtb::sim_make::AssetState::Imported?L"File imported. Save project.":L"Import failed.");
    SendMessageW(w,WM_COMMAND,MAKEWPARAM(231,BN_CLICKED),0);
   }
  }

  if(hybrid_engine.audio().status()==mtb::audio::AudioStatus::Running &&
     !hybrid_engine.render_audio_block()){
   timeline_audio.stop();hybrid_engine.audio().stop();
   SendMessageW(audio_device_control,CB_SETCURSEL,static_cast<WPARAM>(-1),0);
   SetWindowTextW(status_label,L"Audio output stopped. Select an output device to reconnect.");
  }
 using InputClock=std::chrono::steady_clock;
 static auto window_start=InputClock::now(),previous=window_start;
 static unsigned polls=0;static double worst_gap=0;
 const auto poll_start=InputClock::now();
 worst_gap=(std::max)(worst_gap,std::chrono::duration<double,std::milli>(poll_start-previous).count());previous=poll_start;++polls;
 for(unsigned i=0;i<4;++i)if(custom_sessions[i].expire(custom_bridge,GetTickCount64()))custom_devices[i]=nullptr;
 auto states=input_devices.read_all();
 std::array<mtb::input::GamepadState,4> sdl_states{};
#ifdef MTB_ENABLE_SDL3
 sdl_states=sdl_devices.read_all();
#endif
 for(unsigned i=0;i<4;++i){selected_inputs[i]=player_providers.read(i,{states[i],sdl_states[i],custom_bridge.read(i)});mtb::input::map_gamepad(selected_inputs[i],controller_profiles[i].mapping,mapped_inputs[i]);}
  hybrid_engine.update_inputs(selected_inputs);
  if(hybrid_engine.project().open()){
   static bool previous_primary=false,previous_jump=false,previous_interact=false;
   const auto& actions=hybrid_engine.routed_inputs()[0];
   const auto engine=hybrid_engine.project().setup().engine;
   if(engine==mtb::sim_make::EngineId::Fighting&&actions.primary&&!previous_primary)
    hybrid_engine.play_sound_event(mtb::audio::SpecialistAudioEngine::Fighting,mtb::audio::SoundEvent::FightingStrike);
   else if(engine==mtb::sim_make::EngineId::Platformer&&actions.jump&&!previous_jump)
    hybrid_engine.play_sound_event(mtb::audio::SpecialistAudioEngine::Platformer,mtb::audio::SoundEvent::PlatformerJump);
   else if(engine==mtb::sim_make::EngineId::SurvivalHorror&&actions.interact&&!previous_interact)
    hybrid_engine.play_sound_event(mtb::audio::SpecialistAudioEngine::SurvivalHorror,mtb::audio::SoundEvent::HorrorDoor);
   else if(engine==mtb::sim_make::EngineId::TransportTycoon&&actions.interact&&!previous_interact)
    hybrid_engine.play_sound_event(mtb::audio::SpecialistAudioEngine::SimMake,mtb::audio::SoundEvent::SimMakeConstruction);
   previous_primary=actions.primary;previous_jump=actions.jump;previous_interact=actions.interact;
  }
 if(fighting_preview_active&&fighting_preview.match().roster().round().state()==mtb::fighting::RoundState::Fighting){
 mtb::fighting::HitboxWorld world;
 std::array<mtb::input::GamepadState,2> pads{{selected_inputs[0],selected_inputs[1]}};
 const auto now=std::chrono::steady_clock::now();
 fighting_accumulator+=std::clamp(std::chrono::duration<double>(now-fighting_clock).count(),0.0,0.08);fighting_clock=now;
 for(unsigned steps=0;steps<8&&fighting_accumulator>=0.01&&fighting_preview.match().roster().round().state()==mtb::fighting::RoundState::Fighting;++steps){
 fighting_accumulator-=0.01;
 mtb::fighting::move_fighters(fighting_positions,pads,640,180,0.01);
 // Knockback slides on top of walking; a refused step starts it over from here.
 if(!fighting_knockback.ready()||!fighting_knockback.step(fighting_positions,0.01))fighting_knockback.reset(fighting_positions,640);
 fighting_preview.step(0.01,fighting_positions[0],fighting_positions[1]);
 if(mtb::fighting::build_fighter_hitboxes(fighting_positions,60,world)){
 auto centre=[](unsigned i){return fighting_positions[i].x+fighting_positions[i].width*.5;};
 ++fighting_preview_frame;
 fighting_facing.update(fighting_positions);
 const std::array<mtb::input::GamepadState,2> relative{{mtb::fighting::facing_relative(pads[0],fighting_facing.faces_left(1)),mtb::fighting::facing_relative(pads[1],fighting_facing.faces_left(2))}};
 // The match says which attack landed; a finishing blow slides too, although
 // the next fighter of the team comes in at full health.
 fighting_preview.match().tick(1,fighting_preview_frame,relative[0],world,1,4,100);
 if(fighting_preview.match().last_hit(1).landed)fighting_knockback.hit(2,centre(0));
 fighting_preview.match().tick(2,fighting_preview_frame,relative[1],world,3,2,100);
 if(fighting_preview.match().last_hit(2).landed)fighting_knockback.hit(1,centre(1));
 }
 }
 auto h1=fighting_preview.match().roster().active_health(1),h2=fighting_preview.match().roster().active_health(2);wchar_t msg[128]{};swprintf_s(msg,L"P1 F%u HP %u / P2 F%u HP %u",h1?fighting_preview.match().roster().round().active(1)+1:0,h1?h1->hp:0,h2?fighting_preview.match().roster().round().active(2)+1:0,h2?h2->hp:0);if(fighting_preview.finishers().active(1))wcscat_s(msg,L" - FINISHER");SetDlgItemTextW(w,143,msg);for(int id=150;id<=151;++id)InvalidateRect(GetDlgItem(w,id),nullptr,FALSE);
 }
 static ULONGLONG last_test=0;
 const auto test_now=GetTickCount64();
 if(test_now-last_test>=100){
 last_test=test_now;
 auto player=SendDlgItemMessageW(w,132,CB_GETCURSEL,0,0);
 if(player>=0&&player<4){const auto& state=selected_inputs[player];wchar_t report[256]{};
 if(state.connected)swprintf_s(report,L"P%u  LX %.2f LY %.2f RX %.2f RY %.2f\nLT %.2f RT %.2f Buttons %08X",unsigned(player+1),state.lx,state.ly,state.rx,state.ry,state.lt,state.rt,unsigned(state.buttons));
 else swprintf_s(report,L"P%u disconnected",unsigned(player+1));
 SetDlgItemTextW(w,290,report);}
 }
 const double processing_ms=std::chrono::duration<double,std::milli>(InputClock::now()-poll_start).count();
 static ULONGLONG last_diagnostics=0;
 const auto now=GetTickCount64();
 if(now-last_diagnostics<1000)return 0;
 last_diagnostics=now;
 std::wstring status=L"XInput: ";
 for(unsigned i=0;i<4;++i){status+=L"P"+std::to_wstring(i+1)+(states[i].connected?L" connected  ":L" --  ");}
 std::vector<mtb::input::HidDeviceInfo> devices;
 if(mtb::input::discover_hid_devices(devices))status+=L" HID: "+std::to_wstring(devices.size());
 else status+=L" HID scan failed";
 if(custom_registered){status+=L" Custom:";for(unsigned i=0;i<4;++i)if(custom_sessions[i].connected())status+=L" P"+std::to_wstring(i+1);}
 status+=L" Active:";for(unsigned i=0;i<4;++i)if(selected_inputs[i].connected){status+=L" P"+std::to_wstring(i+1);if(mapped_inputs[i].attack)status+=L"(attack)";if(mapped_inputs[i].walk)status+=L"(walk)";}
 const double elapsed=std::chrono::duration<double>(poll_start-window_start).count();
 if(elapsed>0){wchar_t metrics[128]{};swprintf_s(metrics,L" | %.1f Hz / max gap %.1f ms / work %.2f ms",polls/elapsed,worst_gap,processing_ms);status+=metrics;}
 polls=0;worst_gap=0;window_start=poll_start;
 if(input_diagnostics)SetWindowTextW(input_diagnostics,status.c_str());
 return 0;
 }
 if(m==WM_ERASEBKGND){
  RECT rc{};GetClientRect(w,&rc);
  if(HBRUSH back=app_theme::brush(mtb::app::theme::window))FillRect(reinterpret_cast<HDC>(a),&rc,back);
  if(studio_mode){
   const auto f=mtb::app::studio::frame(rc.right,rc.bottom);
   const auto dc=reinterpret_cast<HDC>(a);
   for(const auto& r:{f.nav,f.inspector}){
    if(r.width<=0)continue;
    RECT box{r.x,r.y,r.x+r.width,r.y+r.height};
    if(HBRUSH panel=app_theme::brush(mtb::app::theme::panel))FillRect(dc,&box,panel);
    if(HBRUSH edge=app_theme::brush(mtb::app::theme::line))FrameRect(dc,&box,edge);
   }
  }
  return 1;
 }
 if(m==WM_CTLCOLORSTATIC&&studio_mode&&is_studio_static(reinterpret_cast<HWND>(b))){
  const auto dc=reinterpret_cast<HDC>(a);const auto h=reinterpret_cast<HWND>(b);
  SetBkColor(dc,app_theme::rgb(mtb::app::theme::panel));
  const bool heading=h==studio_brand||h==studio_workspace_label||h==studio_inspector_label;
  SetTextColor(dc,app_theme::rgb(heading?mtb::app::theme::accent:mtb::app::theme::text));
  return reinterpret_cast<LRESULT>(app_theme::brush(mtb::app::theme::panel));
 }
 if(m==WM_CTLCOLORSTATIC||m==WM_CTLCOLORBTN){
  const auto dc=reinterpret_cast<HDC>(a);
  SetBkColor(dc,app_theme::rgb(mtb::app::theme::window));
  SetTextColor(dc,app_theme::rgb(mtb::app::theme::text));
  return reinterpret_cast<LRESULT>(app_theme::brush(mtb::app::theme::window));
 }
 if(m==WM_CTLCOLOREDIT||m==WM_CTLCOLORLISTBOX){
  const auto dc=reinterpret_cast<HDC>(a);
  SetBkColor(dc,app_theme::rgb(mtb::app::theme::field));
  SetTextColor(dc,app_theme::rgb(mtb::app::theme::text));
  return reinterpret_cast<LRESULT>(app_theme::brush(mtb::app::theme::field));
 }
 if(m==WM_DRAWITEM){
  const auto* item=reinterpret_cast<const DRAWITEMSTRUCT*>(b);
  // Workspace list: the open page in cyan. Studio tiles: title and a note.
  if(item&&item->CtlType==ODT_BUTTON&&item->CtlID>=studio_nav_base&&item->CtlID<studio_nav_base+studio_nav.size()){
   using namespace mtb::app::theme;
   const auto pages=mtb::app::studio::pages(panel_sections);
   const bool open=pages[item->CtlID-studio_nav_base]==studio_page;
   RECT rc=item->rcItem;
   const bool down=(item->itemState&ODS_SELECTED)!=0;
   if(HBRUSH face=app_theme::brush(open?Colour{24,40,66}:down?pressed:Colour{22,31,56}))FillRect(item->hDC,&rc,face);
   if(HBRUSH edge=app_theme::brush(open?accent:line))FrameRect(item->hDC,&rc,edge);
   wchar_t label[128]{};GetWindowTextW(item->hwndItem,label,127);
   SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,app_theme::rgb(open?accent:text));
   RECT inner=rc;inner.left+=12;
   DrawTextW(item->hDC,label,-1,&inner,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
   return TRUE;
  }
  if(item&&item->CtlType==ODT_BUTTON&&item->CtlID>=studio_tile_base&&item->CtlID<studio_tile_base+studio_tiles.size()){
   using namespace mtb::app::theme;
   const auto& section=panel_sections[item->CtlID-studio_tile_base];
   RECT rc=item->rcItem;
   const bool down=(item->itemState&ODS_SELECTED)!=0;
   if(HBRUSH face=app_theme::brush(down?pressed:Colour{22,31,56}))FillRect(item->hDC,&rc,face);
   if(HBRUSH edge=app_theme::brush(down?accent:line))FrameRect(item->hDC,&rc,edge);
   SetBkMode(item->hDC,TRANSPARENT);
   RECT title=rc;title.left+=16;title.top+=14;title.bottom=title.top+26;
   SetTextColor(item->hDC,app_theme::rgb(text));
   DrawTextW(item->hDC,mtb::app::panel_title(section.id),-1,&title,DT_LEFT|DT_SINGLELINE|DT_END_ELLIPSIS);
   RECT note=rc;note.left+=16;note.top+=42;note.bottom=note.top+20;note.right-=12;
   SetTextColor(item->hDC,app_theme::rgb(accent));
   DrawTextW(item->hDC,mtb::app::studio::tile_note(section.id),-1,&note,DT_LEFT|DT_SINGLELINE|DT_END_ELLIPSIS);
   return TRUE;
  }
  if(item&&item->CtlType==ODT_BUTTON){app_theme::draw_button(*item);return TRUE;}
 }
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&LOWORD(a)>=studio_nav_base&&LOWORD(a)<studio_nav_base+studio_nav.size()){
  show_studio_page(w,mtb::app::studio::pages(panel_sections)[LOWORD(a)-studio_nav_base]);return 0;
 }
 if(m==WM_COMMAND&&HIWORD(a)==BN_CLICKED&&LOWORD(a)>=studio_tile_base&&LOWORD(a)<studio_tile_base+studio_tiles.size()){
  show_studio_page(w,{false,panel_sections[LOWORD(a)-studio_tile_base].id});return 0;
 }
 if(m==WM_COMMAND&&b==0&&LOWORD(a)==panel_menu_studio){
  studio_mode=!studio_mode;
  scroll_y=0;SetScrollPos(w,SB_VERT,0,TRUE);
  apply_panel_layout(w,0);refresh_menu(w);return 0;
 }
 if(m==WM_COMMAND&&b==0&&studio_mode&&LOWORD(a)>=panel_menu_base&&LOWORD(a)<panel_menu_base+mtb::app::panel_count){
  const auto id=static_cast<mtb::app::PanelId>(LOWORD(a)-panel_menu_base);
  if(panel_has_section(id))show_studio_page(w,{false,id});
  return 0;
 }
 if(m==WM_COMMAND&&b==0&&LOWORD(a)>=panel_menu_base&&LOWORD(a)<=panel_menu_standard){
  const UINT item=LOWORD(a);
  if(item==panel_menu_show_all)panel_layout.show_all();
  else if(item==panel_menu_hide_all)panel_layout.hide_all();
  else if(item==panel_menu_standard)panel_layout=mtb::app::PanelLayout::standard();
  else{
   const auto id=static_cast<mtb::app::PanelId>(item-panel_menu_base);
   panel_layout.set_visible(id,!panel_layout.visible(id));
  }
  scroll_y=0;SetScrollPos(w,SB_VERT,0,TRUE);
  apply_panel_layout(w,scroll_y);
  refresh_menu(w);
  save_panel_layout();
  return 0;
 }
 if(m==WM_TIMER&&a==1){
  if(viewport_window&&!IsWindowVisible(viewport_window))return 0; // the scene panel is hidden
  if(resizing){character_tick=std::chrono::steady_clock::now();return 0;}
  if(IsIconic(w)){character_tick=std::chrono::steady_clock::now();frames=0;fps=0;sample_start=std::chrono::steady_clock::now();cpu_monitor.reset();return 0;}
  auto start=std::chrono::steady_clock::now();
  RECT preview_rect{};GetClientRect(viewport_window,&preview_rect);
  if(preview_rect.right<=0||preview_rect.bottom<=0)return 0;
  if(character_mode&&graphics_quality.started())
   character_preview.set_render_scale((std::min)(1.f,graphics_quality.plan().config.render_scale));
  character_preview.request_ray_shadows(ray_shadows_requested&&graphics_quality.started()&&
   graphics_quality.plan().config.raytracing.tier!=mtb::RtTier::Disabled);
  if(!preview_output.update(viewport_window,viewport,dx12,character_preview,character_mode&&hdr_opt_in,
                            UINT(preview_rect.right),UINT(preview_rect.bottom))){
   frame_ok=false;KillTimer(w,1);refresh_status();return 0;
  }
  const double animation_delta=(std::min)(250.0,std::chrono::duration<double,std::milli>(start-character_tick).count());character_tick=start;
  if(character_mode&&fighting_preview_active&&!preview_characters.empty()){
 std::uint64_t decoded_id=0;std::optional<mtb::RgbaImage> decoded;
 if(roster_queue.poll(decoded_id,decoded)&&decoded&&roster_job_generation==roster_generation&&decoded_id>=3&&decoded_id<15){
 unsigned team=static_cast<unsigned>((decoded_id-3)/6),slot=static_cast<unsigned>((decoded_id-3)%6);
 const auto& entry=roster_config[team][slot];mtb::sprites::Atlas atlas;
 if(mtb::sprites::directional_grid_atlas(decoded->width,decoded->height,entry.columns,entry.rows,entry.duration,entry.facings,atlas)&&character_preview.add_texture(viewport,dx12,decoded_id,*decoded)){roster_atlases[team][slot]=std::move(atlas);roster_loaded[team][slot]=true;}
 }
 for(unsigned team=0;team<2&&!roster_queue.busy();++team){
 auto slot=fighting_preview.match().roster().round().active(team+1);
 if(slot>=6||roster_attempted[team][slot]||roster_config[team][slot].path.empty())continue;
 auto path=roster_config[team][slot].path;
 if(roster_queue.start(3+team*6+slot,[path=std::move(path)]()->std::optional<mtb::RgbaImage>{
 mtb::RgbaImage image;bool ok=false;HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(SUCCEEDED(hr)){ {Microsoft::WRL::ComPtr<IWICImagingFactory> factory;if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))ok=mtb::load_image(factory.Get(),path.c_str(),image);}CoUninitialize();}
 if(!ok)return std::nullopt;return image;
 })){roster_attempted[team][slot]=true;roster_job_generation=roster_generation;}
 }

 mtb::scene2d::Scene scene;
 if(fighting_animations.size()!=2){fighting_animations.assign(2,preview_characters.front());for(unsigned i=0;i<2;++i){fighting_animations[i].binding.id=i+1;fighting_animations[i].binding.atlas=nullptr;}}
 auto& fighters=fighting_animations;
 std::vector<mtb::sprites::TextureBinding> bindings;
 for(unsigned i=0;i<2;++i){
 auto p=fighting_positions[i];p.x*=preview_rect.right/640.0;p.width*=preview_rect.right/640.0;p.y=preview_rect.bottom*0.65;p.height=preview_rect.bottom*0.25;
 fighters[i].binding.id=i+1;
 fighters[i].animations=(i==1&&opponent_loaded)?mtb::sprites::AnimationSet{&opponent_atlas,&opponent_atlas,&opponent_atlas,&opponent_atlas}:preview_characters.front().animations;
 if(fighter_clips_ready[i])fighters[i].animations=fighter_clips[i].animations();
 const auto slot=fighting_preview.match().roster().round().active(i+1);
 const bool roster_asset=slot<6&&roster_loaded[i][slot];
 if(roster_asset){auto* atlas=&roster_atlases[i][slot];fighters[i].animations={atlas,atlas,atlas,atlas};}

 fighters[i].moving=selected_inputs[i].connected&&std::abs(selected_inputs[i].lx)>0.15;
 // Face the other fighter; when they stand on the same spot each keeps its facing.
 const double own_x=fighting_positions[i].x,other_x=fighting_positions[1-i].x;
 fighters[i].facing=(i==1&&opponent_loaded)?0:mtb::sprites::face_toward(own_x,other_x,character_facings,fighters[i].facing);
 if(roster_asset)fighters[i].facing=mtb::sprites::face_toward(own_x,other_x,roster_atlases[i][slot].facings,fighters[i].facing);
 if(fighting_preview.match().attacking(i+1)){if(!fighters[i].controller.attack_active())fighters[i].controller.begin_attack();}else if(fighters[i].controller.attack_active())fighters[i].controller.finish_attack(fighters[i].moving,false);
 if(fighting_preview.match().roster().active_health(i+1)){scene.add({i+1,p,0.5,true,true});bindings.push_back(roster_asset?mtb::sprites::TextureBinding{i+1,3+i*6+slot,roster_atlases[i][slot].width,roster_atlases[i][slot].height}:i==1&&opponent_loaded?mtb::sprites::TextureBinding{i+1,2,opponent_atlas.width,opponent_atlas.height}:mtb::sprites::TextureBinding{i+1,1,preview_atlas.width,preview_atlas.height});}
 }
 std::vector<mtb::sprites::RenderSprite> sparks;
 if(!fighting_preview.effects().all().empty()&&fighting_preview.match().roster().round().state()==mtb::fighting::RoundState::Fighting){
 constexpr std::uint64_t spark_texture=100;
 if(!character_preview.has_texture(spark_texture))character_preview.add_texture(viewport,dx12,spark_texture,mtb::RgbaImage{1,1,{255,140,0,255}});
 if(character_preview.has_texture(spark_texture))sparks=mtb::fighting::effect_sprites(fighting_preview.effects(),spark_texture,preview_rect.right/640.0,preview_rect.bottom*0.65,preview_rect.bottom*0.0025,6.0);
 }
 frame_ok=mtb::sprites::update_characters(fighters,animation_delta)&&character_preview.stage_frame(viewport,dx12,stage_background,stage_camera,stage_zoom,scene,fighters,bindings,preview_rect.right,preview_rect.bottom,monitoring,sparks);
 }
 else if(character_mode){frame_ok=mtb::sprites::update_characters(preview_characters,character_playing?animation_delta:0)&&character_preview.frame(viewport,dx12,character_scene,preview_characters,{{1,1,preview_atlas.width,preview_atlas.height}},preview_rect.right,preview_rect.bottom,monitoring);}
  else if(timeline_viewport.showing()){
   const auto& picture=timeline_picture();   // with the captions on it
   if(shown_timeline_revision!=timeline_subtitles.revision()){timeline_preview.reset();shown_timeline_revision=timeline_subtitles.revision();}
   frame_ok=timeline_preview.frame(viewport,dx12,picture,UINT(preview_rect.right),UINT(preview_rect.bottom),monitoring);
  }
  else frame_ok=gpu_preview.frame(viewport,dx12,imported_image,UINT(preview_rect.right),UINT(preview_rect.bottom),monitoring);
  if(character_mode&&frame_ok&&!preview_characters.empty()){
   const auto frame=preview_atlas.frame_for(preview_characters.front().facing,preview_characters.front().binding.time_ms);
   const auto count=preview_atlas.frames.size()/character_facings;
   if(frame<preview_atlas.frames.size()){const auto index=frame%count;SetScrollRange(GetDlgItem(w,124),SB_CTL,0,static_cast<int>(count-1),FALSE);SetScrollPos(GetDlgItem(w,124),SB_CTL,static_cast<int>(index),TRUE);const auto label=L"Frame: "+std::to_wstring(index+1)+L" / "+std::to_wstring(count);SetDlgItemTextW(w,123,label.c_str());}
  }else SetDlgItemTextW(w,123,L"Frame: -");
  auto end=std::chrono::steady_clock::now();
  frame_ms=std::chrono::duration<double,std::milli>(end-start).count();
  if(!frame_ok){KillTimer(w,1);fps=0;frames=0;cpu_monitor.reset();refresh_status();return 0;}
  graphics_quality_tick(UINT(preview_rect.right),UINT(preview_rect.bottom));
  if(!monitoring)return 0;
  history.add(frame_ms);
  ++frames;double elapsed=std::chrono::duration<double>(end-sample_start).count();
  if(elapsed>=sample_seconds){fps=frames/elapsed;frames=0;sample_start=end;refresh_status();if(graph_window)InvalidateRect(graph_window,nullptr,FALSE);}
  return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==101&&HIWORD(a)==BN_CLICKED){
 monitoring=IsDlgButtonChecked(w,101)==BST_CHECKED;
 preferences.monitoring=monitoring;
 cpu_monitor.reset();
 history.reset();if(graph_window)InvalidateRect(graph_window,nullptr,FALSE);frames=0;fps=0;sample_start=std::chrono::steady_clock::now();refresh_status();return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==103&&HIWORD(a)==BN_CLICKED){
 if(!history.size()){MessageBoxW(w,L"No frame measurements available.",L"Performance export",MB_OK);return 0;}
 try{auto p=config_path();if(p.empty())throw 1;std::filesystem::create_directories(p.parent_path());p=p.parent_path()/L"performance.csv";
 if(std::filesystem::exists(p)&&MessageBoxW(w,L"Replace previous performance.csv?",L"Performance export",MB_YESNO)!=IDYES)return 0;
 std::ofstream out(p);bool ok=history.export_csv(out);out.close();if(!ok||!out)throw 1;MessageBoxW(w,p.c_str(),L"Performance report saved",MB_OK);
 }catch(...){MessageBoxW(w,L"Could not save performance report.",L"Performance export",MB_OK|MB_ICONERROR);}return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==102&&HIWORD(a)==CBN_SELCHANGE){
 const auto i=SendMessageW(interval_control,CB_GETCURSEL,0,0);
 const double intervals[]={0.5,1.0,2.0,5.0};
 if(i>=0&&i<4){preferences.interval=static_cast<unsigned>(i);sample_seconds=intervals[i];frames=0;sample_start=std::chrono::steady_clock::now();}
 return 0;
 }
 if(m==WM_COMMAND&&LOWORD(a)==170&&HIWORD(a)==CBN_SELCHANGE){
  timeline_audio.stop();hybrid_engine.audio().stop();
  const auto devices=hybrid_engine.audio().devices();
  const int selected=static_cast<int>(SendMessageW(audio_device_control,CB_GETCURSEL,0,0));
  if(selected>=0&&static_cast<std::size_t>(selected)<devices.size()){
   const auto& device=devices[static_cast<std::size_t>(selected)];
   auto audio_format=device.preferred;audio_format.frames_per_buffer=480;
   if(hybrid_engine.configure_audio_output(device.id,audio_format)&&hybrid_engine.start_audio())
    SetWindowTextW(status_label,L"Windows audio output changed successfully.");
   else SetWindowTextW(status_label,L"Could not open selected audio output.");
  }
  return 0;
 }
 if(m==WM_COMMAND && HIWORD(a)==CBN_SELCHANGE){
  using namespace mtb::settings;
  const HWND source=reinterpret_cast<HWND>(b);
  Preferences p=preferences;
  if(source==controls[0]){
   const int selected=static_cast<int>(SendMessageW(controls[0],CB_GETCURSEL,0,0));
   if(selected<0||selected>=3)return 0;
   p.graphics=static_cast<Graphics>(selected);
   const auto changed=hybrid_engine.change_graphics(p.graphics);
   if(changed!=mtb::Activation::Active&&changed!=mtb::Activation::AlreadyActive){
    SendMessageW(controls[0],CB_SETCURSEL,static_cast<WPARAM>(preferences.graphics),0);
    const wchar_t* reason=changed==mtb::Activation::Unregistered?L"The selected graphics provider is not connected yet.":changed==mtb::Activation::Unavailable?L"The selected graphics provider is not available on this PC.":changed==mtb::Activation::Busy?L"Stop the active renderer before changing graphics APIs.":L"The graphics provider could not be activated; the previous renderer was restored.";
    MessageBoxW(w,reason,L"Graphics provider",MB_OK|MB_ICONWARNING);
    refresh_status();return 0;
   }
  }else if(source==controls[1]){
   const int selected=static_cast<int>(SendMessageW(controls[1],CB_GETCURSEL,0,0));
   if(selected<0||selected>=4)return 0;
   p.physics=static_cast<Physics>(selected);
   const auto changed=hybrid_engine.change_physics(p.physics);
   if(changed!=mtb::Activation::Active&&changed!=mtb::Activation::AlreadyActive){
    SendMessageW(controls[1],CB_SETCURSEL,static_cast<WPARAM>(preferences.physics),0);
    const wchar_t* reason=changed==mtb::Activation::Unregistered?L"The selected physics provider is not connected yet.":changed==mtb::Activation::Unavailable?L"The selected physics provider is not supported by this project or is unavailable.":L"The selected physics provider could not be activated; the previous provider was retained.";
    MessageBoxW(w,reason,L"Physics provider",MB_OK|MB_ICONWARNING);
    refresh_status();return 0;
   }
  }else if(source==controls[2]){
   const int selected=static_cast<int>(SendMessageW(controls[2],CB_GETCURSEL,0,0));
   if(selected<0||selected>=4)return 0;
   p.compute=static_cast<Compute>(selected);
  }else if(source==controls[3]){
   p.online=SendMessageW(controls[3],CB_GETCURSEL,0,0)==1;
  }else return 0;
  if(!hybrid_engine.update_preferences(p)){
   for(unsigned i=0;i<4;++i){
    const int value=i==0?static_cast<int>(preferences.graphics):i==1?static_cast<int>(preferences.physics):i==2?static_cast<int>(preferences.compute):(preferences.online?1:0);
    SendMessageW(controls[i],CB_SETCURSEL,static_cast<WPARAM>(value),0);
   }
   MessageBoxW(w,L"The selected preference conflicts with the current project policy.",L"MTBStudioX Pro",MB_OK|MB_ICONWARNING);
   return 0;
  }
  preferences=p;
  refresh_status();
  return 0;
 }
 if(m==WM_DESTROY){
 stop_spoken_preview();
#ifdef MTB_ENABLE_SDL3
 sdl_devices.stop();
#endif
 KillTimer(w,3);KillTimer(w,4);input_diagnostics=nullptr;
 {
  const auto p=config_path();
  for(unsigned i=0;i<4;++i)controller_profiles[i].axes=custom_calibration[i];
  if(!p.empty()&&!mtb::app::save_atomically(p.parent_path()/L"controllers.cfg",[&](const std::filesystem::path& temporary){
   std::ofstream out(temporary);
   const bool written=mtb::input::save_profiles(out,controller_profiles);out.close();
   return written&&bool(out);
  },replace_file))MessageBoxW(w,L"Controller settings could not be saved. The previous settings were left in place.",L"Controllers",MB_OK|MB_ICONWARNING);
 }
 for(auto& session:custom_sessions)session.disconnect(custom_bridge);custom_bridge.enable(false);
 if(custom_registered){RAWINPUTDEVICE rid{0xff00,1,RIDEV_REMOVE,nullptr};RegisterRawInputDevices(&rid,1,sizeof(rid));}
 KillTimer(w,1);
 if(frame_ok||!dx12.active()){opponent_loaded=false;stage_background={};stage_layers=0;stage_slots={};roster_loaded={};roster_attempted={};++roster_generation;fighter_clips_ready={};character_preview.reset_after_fence();gpu_preview.reset();}
 viewport.stop();
 resize_pipeline.stop();
 if(!recovered_unsaved&&!active_project_file.empty()&&(!sync_project_stage(active_project_file)||!hybrid_engine.save_project_file(active_project_file,mtb::app::project_backups)))
  MessageBoxW(w,L"Automatic project save failed. The last saved project and backups were left intact.",L"Hybrid Engine",MB_OK|MB_ICONWARNING);
 timeline_audio.reset();timeline_viewport.clear();
  hybrid_engine.shutdown();
 {
  const auto p=config_path();
  if(!p.empty()&&!mtb::app::save_atomically(p,[&](const std::filesystem::path& temporary){
   std::ofstream out(temporary);
   const bool written=mtb::settings::save(out,preferences);out.close();
   return written&&bool(out);
  },replace_file))MessageBoxW(w,L"Your settings could not be saved. They are as they were the last time they saved.",L"MTBStudioX Pro",MB_OK|MB_ICONWARNING);
 }
 PostQuitMessage(0);return 0;}return DefWindowProcW(w,m,a,b);
}
static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b) noexcept {
 try {
  return proc_impl(w,m,a,b);
 } catch(const std::exception& e) {
  OutputDebugStringA("MTBStudioX Pro window callback exception: ");
  OutputDebugStringA(e.what());
  OutputDebugStringA("\n");
  try {
   auto path=std::filesystem::temp_directory_path()/L"MTBStudioX-startup-error.txt";
   std::ofstream log(path,std::ios::app);
   log<<"window-message="<<m<<" exception="<<e.what()<<"\n";
  } catch(...) {}
  if(m==WM_CREATE)return -1;
  MessageBoxW(w,L"An internal error occurred in the MTBStudioX Pro window callback. A diagnostic was saved in the temporary folder.",L"MTBStudioX Pro",MB_OK|MB_ICONERROR);
  PostQuitMessage(1);
  return 0;
 } catch(...) {
  OutputDebugStringA("MTBStudioX Pro window callback: unknown exception\n");
  try {
   auto path=std::filesystem::temp_directory_path()/L"MTBStudioX-startup-error.txt";
   std::ofstream log(path,std::ios::app);
   log<<"window-message="<<m<<" unknown exception\n";
  } catch(...) {}
  if(m==WM_CREATE)return -1;
  MessageBoxW(w,L"An unknown internal error occurred in MTBStudioX Pro. A diagnostic was saved in the temporary folder.",L"MTBStudioX Pro",MB_OK|MB_ICONERROR);
  PostQuitMessage(1);
  return 0;
 }
}

// Where crash reports go: %LOCALAPPDATA%\MTBStudioX Pro\crashes, or a temp
// folder when LOCALAPPDATA is unavailable.
static std::filesystem::path crash_folder(){
 wchar_t local[MAX_PATH]{};
 const DWORD length=GetEnvironmentVariableW(L"LOCALAPPDATA",local,MAX_PATH);
 if(length&&length<MAX_PATH)return std::filesystem::path(local)/L"MTBStudioX Pro"/L"crashes";
 return std::filesystem::temp_directory_path()/L"MTBStudioX Pro crashes";
}
// At start-up, keep only the newest 20 crashes (report and dump each).
static void prune_crash_folder()noexcept{
 try{
  const auto folder=crash_folder();
  std::error_code error;
  if(!std::filesystem::is_directory(folder,error))return;
  std::vector<std::string> names;
  for(const auto& entry:std::filesystem::directory_iterator(folder,error)){
   if(!entry.is_regular_file(error))continue;
   try{names.push_back(entry.path().filename().string());}catch(...){}
  }
  for(const auto& name:mtb::app::crash::crash_files_to_prune(names,20))
   std::filesystem::remove(folder/name,error);
 }catch(...){}
}

// On a crash: a readable report (version, commit, exception, module+offset)
// and a minidump, both in %LOCALAPPDATA%\MTBStudioX Pro\crashes (or the temp
// folder), named alike. The old one-line temp log still gets a line, pointing
// at the report.
static LONG WINAPI mtb_startup_exception_filter(EXCEPTION_POINTERS* info) noexcept {
 try {
  mtb::app::crash::Facts facts;
  SYSTEMTIME now{};GetSystemTime(&now);
  facts.year=now.wYear;facts.month=now.wMonth;facts.day=now.wDay;facts.hour=now.wHour;facts.minute=now.wMinute;facts.second=now.wSecond;
  facts.thread_id=GetCurrentThreadId();
  if(info&&info->ExceptionRecord){
   const auto* record=info->ExceptionRecord;
   facts.code=record->ExceptionCode;
   facts.address=reinterpret_cast<std::uintptr_t>(record->ExceptionAddress);
   if(record->ExceptionCode==EXCEPTION_ACCESS_VIOLATION&&record->NumberParameters>=2){
    facts.access_kind=static_cast<int>(record->ExceptionInformation[0]);
    facts.access_address=record->ExceptionInformation[1];
   }
  }
  HMODULE module=nullptr;
  if(facts.address&&GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       reinterpret_cast<LPCWSTR>(facts.address),&module)&&module){
   facts.module_base=reinterpret_cast<std::uintptr_t>(module);
   wchar_t path[MAX_PATH]{};
   if(GetModuleFileNameW(module,path,MAX_PATH)){
    try{facts.module=std::filesystem::path(path).filename().string();}catch(...){facts.module="(module name not ASCII)";}
   }
  }
  const std::filesystem::path folder=crash_folder();
  std::error_code error;std::filesystem::create_directories(folder,error);
  const std::string stem=mtb::app::crash::file_stem(facts);
  const auto text_path=folder/(stem+".txt");
  const auto dump_path=folder/(stem+".dmp");
  {std::ofstream text(text_path,std::ios::binary);text<<mtb::app::crash::report(facts);}
  const HANDLE dump=CreateFileW(dump_path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(dump!=INVALID_HANDLE_VALUE){
   MINIDUMP_EXCEPTION_INFORMATION exception{GetCurrentThreadId(),info,FALSE};
   MiniDumpWriteDump(GetCurrentProcess(),GetCurrentProcessId(),dump,
                     static_cast<MINIDUMP_TYPE>(MiniDumpNormal|MiniDumpWithThreadInfo|MiniDumpWithUnloadedModules),
                     info?&exception:nullptr,nullptr,nullptr);
   CloseHandle(dump);
  }
  std::ofstream log(std::filesystem::temp_directory_path()/L"MTBStudioX-crash.txt",std::ios::app);
  log<<"unhandled exception code=0x"<<std::hex<<facts.code<<" report: "<<text_path.string()<<"\n";
 } catch(...) {}
 return EXCEPTION_EXECUTE_HANDLER;
}

// --crash-self-test: a real access violation inside this executable, so the
// report shows "MTBStudioX Pro.exe+offset" exactly as a tester's crash would.
// The pointer is volatile so the compiler cannot drop or move the write.
[[noreturn]] static void mtb_crash_self_test(){
 int* volatile target=nullptr;
 *target=0x4D5442;
 std::abort();
}

int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR command_line,int show){
 SetUnhandledExceptionFilter(mtb_startup_exception_filter);
 if(mtb::app::crash::wants_self_test(command_line))mtb_crash_self_test();
 window_self_test_active=mtb::app::crash::has_flag(command_line,mtb::app::window_self_test::flag);
 prune_crash_folder();
 const HRESULT com_init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(FAILED(com_init)&&com_init!=RPC_E_CHANGED_MODE)return 1;
 WNDCLASSW c{};c.hInstance=h;c.lpfnWndProc=proc;c.lpszClassName=L"MTBNext";c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
 if(!RegisterClassW(&c))return 1;
 WNDCLASSW graph{};graph.hInstance=h;graph.lpfnWndProc=graph_proc;graph.lpszClassName=L"MTBFrameGraph";if(!RegisterClassW(&graph))return 1;
 WNDCLASSW preview{};preview.hInstance=h;preview.lpfnWndProc=image_preview_proc;preview.lpszClassName=L"MTBImagePreview";if(!RegisterClassW(&preview))return 1;
 WNDCLASSW timeline{};timeline.hInstance=h;timeline.lpfnWndProc=timeline_canvas_proc;timeline.lpszClassName=L"MTBTimelineCanvas";timeline.hCursor=LoadCursorW(nullptr,IDC_HAND);timeline.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);if(!RegisterClassW(&timeline))return 1;
 HWND w=CreateWindowW(c.lpszClassName,mtb::app::build_info::window_title(L"Configuration Prototype").c_str(),(WS_OVERLAPPEDWINDOW | WS_VSCROLL),CW_USEDEFAULT,CW_USEDEFAULT,
   studio_mode?mtb::app::studio::default_window_width:660,studio_mode?mtb::app::studio::default_window_height:1020,nullptr,nullptr,h,nullptr);
 if(!w){if(SUCCEEDED(com_init))CoUninitialize();return 2;}ShowWindow(w,show);
 // A .mtbx project on the command line opens through the normal Open
 // handler (161). The Qt editor's "Launch native runtime" passes one.
 if(!window_self_test_active){
  int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
  if(argv){
   for(int i=1;i<argc;++i){
    const std::filesystem::path project(argv[i]);std::error_code error;
    if(_wcsicmp(project.extension().c_str(),L".mtbx")==0&&std::filesystem::is_regular_file(project,error)){
     open_without_dialog=project;PostMessageW(w,WM_COMMAND,MAKEWPARAM(161,BN_CLICKED),0);break;
    }
   }
   LocalFree(argv);
  }
 }
 if(window_self_test_active&&!SetTimer(w,90,mtb::app::window_self_test::tick_ms,nullptr)){DestroyWindow(w);if(SUCCEEDED(com_init))CoUninitialize();return 3;}MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){
  if(msg.message==WM_KEYDOWN&&(GetKeyState(VK_CONTROL)&0x8000)&&(msg.hwnd==w||IsChild(w,msg.hwnd))){
   wchar_t cls[16]{};GetClassNameW(msg.hwnd,cls,16);
   const bool in_text=_wcsicmp(cls,L"Edit")==0;
   const int id=msg.wParam=='Z'?293:msg.wParam=='Y'?294:msg.wParam=='D'?295:0;
   if(id&&!in_text&&IsWindowEnabled(GetDlgItem(w,id))){SendMessageW(w,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),0);continue;}
  }
  TranslateMessage(&msg);DispatchMessageW(&msg);}
 // Release COM objects held by globals while COM is still initialized; their
 // destructors run after CoUninitialize, when the DLLs behind them may already
 // be unloaded (the audio enumerator crashed on exit that way).
 wasapi_audio_backend.close();
 if(SUCCEEDED(com_init))CoUninitialize();
 if(window_self_test_active){std::error_code error;std::filesystem::remove_all(window_self_test_folder(),error);}
 return window_self_test_active?window_self_test_runner.exit_code():0;
}
