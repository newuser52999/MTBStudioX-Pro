#include "../Source/AppShell/long_wav_import.hpp"
#include "../Source/AppShell/autosave.hpp"
#include "../Source/AppShell/stage_object_editor.hpp"
#include "../Source/Core/hybrid_engine.hpp"
#include "../Source/AppShell/timeline_mp4.hpp"
#include <chrono>
#include <thread>
#include <stdexcept>
#include <sstream>
#include <set>
#include "../Source/AppShell/timeline_audio.hpp"
static bool write_test_wav(const std::filesystem::path& path,unsigned frames){
  namespace fs=std::filesystem;
  fs::create_directories(path.parent_path());
  std::ofstream out(path,std::ios::binary);
  auto le=[&](unsigned v,int n=4){for(int i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));};
  out<<"RIFF";le(36+frames*2);out<<"WAVEfmt ";le(16);le(1,2);le(1,2);
  le(8000);le(16000);le(2,2);le(16,2);out<<"data";le(frames*2);
  for(unsigned i=0;i<frames;++i)le(8192,2);
  out.close();return out.good();
}
static int check_wav_recovery(const std::filesystem::path& base){
 namespace fs=std::filesystem;
 using namespace mtb;
 const auto folder=base/"wav-check";
 const auto main=folder/"music.mtbx";
 const auto autosave=app::autosave_path(main);
 const auto good=folder/"full"/"take.wav",shorter=folder/"short"/"take.wav";
 const auto file=folder/"take.wav";
 if(!write_test_wav(good,8000)||!write_test_wav(shorter,7992)||!write_test_wav(file,8000))return 93;
 sim_make::ProjectSetup setup;setup.project_name="Recovery";
 setup.engine=sim_make::EngineId::Fighting;
 auto host=std::make_unique<hybrid::HybridEngine>();
 if(!host->create_project(setup))return 94;
 auto& session=host->project();
 // Legacy records can have no hash. Both clips need the same file,
 // but only the second uses its last millisecond.
 if(!session.add_asset({1,setup.engine,sim_make::AssetKind::Audio,"Recording","take.wav","",sim_make::AssetState::Imported})||
    !session.add_media_clip({1,1,1,sim_make::MediaClipKind::Audio,0,0,250,{}})||
    !sim_make::save_project_file(autosave,session,2)||
    !session.add_media_clip({2,1,1,sim_make::MediaClipKind::Audio,250,750,250,{}})||
    !sim_make::save_project_file(autosave,session,2)||!host->load_project_file(autosave))return 95;
 if(!write_test_wav(file,7992))return 96;
 hybrid::ProjectIntegrityReport integrity;
 if(host->inspect_project_file_integrity(autosave,integrity)||integrity.issues.size()!=1||
    integrity.broken_timeline_clips.empty()||host->load_project_file(autosave))return 97;
 if(session.media_timeline().size()!=2)return 98;
 auto alternate=std::make_unique<hybrid::HybridEngine>();
 auto recovered=app::recover_autosave(main,[&](const auto& p){return alternate->load_project_file(p);});
 auto backup=autosave;backup+=".bak1";
 if(recovered!=backup||alternate->project().media_timeline().size()!=1)return 99;
 {std::ofstream damaged(file,std::ios::binary);damaged<<"broken";}
 if(alternate->load_project_file(backup)||alternate->project().media_timeline().size()!=1)return 100;
 hybrid::MissingAssetRecoveryReport report;
 if(host->recover_missing_assets({shorter.parent_path()},report)||report.complete()||fs::file_size(file)!=6)return 101;
 if(!host->recover_missing_assets({shorter.parent_path(),good.parent_path()},report)||
    !report.complete()||fs::file_size(file)!=fs::file_size(good)||!host->load_project_file(autosave))return 102;
 // Save As must not overwrite a different recording in the destination.
 const auto dest=folder/"destination";
 const auto dest_project=dest/"music.mtbx";
 const auto dest_wav=dest/"take.wav";
 if(!write_test_wav(dest_wav,8000))return 104;
 {std::fstream different(dest_wav,std::ios::binary|std::ios::in|std::ios::out);
  different.seekp(44);different.put('X');}
 if(host->save_project_file(dest_project)||fs::exists(dest_project))return 105;
 {std::ifstream original(dest_wav,std::ios::binary);original.seekg(44);if(original.get()!='X')return 106;}
 // A byte-identical WAV is reusable and needs no extra copy.
 if(!write_test_wav(dest_wav,8000)||!host->save_project_file(dest_project))return 107;
 if(!write_test_wav(file,7992)||host->save_project_file(folder/"bad-source"/"music.mtbx")||
    fs::exists(folder/"bad-source"/"take.wav")||!write_test_wav(file,8000))return 108;
 auto& clock=session.media_playback();
 app::TimelineAudio playback(host->audio_mixer());
 float sample=0;
 if(!clock.seek(499)||!clock.play()||
    !playback.update(session.media_timeline(),clock,[](auto,auto&){return false;})||
    !host->mix_audio(&sample,1,8000,1)||sample!=0.25f)return 103;
 return 0;
}

static int check_publish_recovery(const mtb::app::RecordingImport& imported){
 namespace fs=std::filesystem;
 using namespace mtb::app;
 using namespace mtb::app::recording_detail;
 const auto& project=imported.project;
 const auto& recording=imported.recording;
 const auto pending=pending_project(project);
 const auto token=recording.stem().wstring().substr(std::wstring(L"MTB-Recording-").size());
 const auto staging=project.parent_path()/(L".mtb-import-"+token);
 const auto document=staging/"project.mtbx",audio=staging/recording.filename();
 fs::create_directory(staging);
 fs::rename(project,document);
 fs::rename(recording,audio);
 // Fail each rename once. Rollback must restore both staged files without
 // making a broken project visible to the user.
 for(int fail=1;fail<=3;++fail){
  int call=0;
  if(publish(document,audio,project,recording,[&](const fs::path& from,const fs::path& to){
      return ++call!=fail&&move_new(from,to);
     })||call<fail||!fs::exists(document)||!fs::exists(audio)||
     fs::exists(pending)||fs::exists(project)||fs::exists(recording))return 112;
 }
 for(const auto& occupied:{project,pending,recording}){
  {std::ofstream out(occupied);out<<"keep";}
  if(publish(document,audio,project,recording,move_new)||fs::file_size(occupied)!=4||
     !fs::exists(document)||!fs::exists(audio))return 113;
  fs::remove(occupied);
 }
 // Simulate an abrupt process stop immediately after the WAV is visible.
 // The editor must discover and open the verified copy with its media.
 struct Interrupted{};
 try{
  publish(document,audio,project,recording,[&](const fs::path& from,const fs::path& to){
   if(to==project)throw Interrupted{};
   return move_new(from,to);
  });
  return 114;
 }catch(const Interrupted&){}
 auto recovered=std::make_unique<mtb::hybrid::HybridEngine>();
 const auto copies=recovery_copies(project);
 if(copies.size()!=1||copies.front().path!=pending||recovery_owner(pending)!=project||
    !recovered->load_project_file(pending)||recovered->project().media_timeline().size()!=2||
    !fs::exists(recording)||fs::exists(project))return 115;
 // Earlier interruption: only the snapshot moved. A damaged recording
 // must stay in staging and no existing destination may be replaced.
 if(!move_new(recording,audio))return 116;
 const auto length=fs::file_size(audio);
 {std::ofstream out(audio,std::ios::binary|std::ios::app);out<<"x";}
 auto load=[&](const auto& path){return recovered->load_project_file(path);};
 if(!restore_copy(copies,load).empty()||fs::exists(recording)||!fs::exists(audio))return 121;
 fs::resize_file(audio,length);
 {std::ofstream out(recording);out<<"keep";}
 if(!restore_copy(copies,load).empty()||fs::file_size(recording)!=4||!fs::exists(audio))return 122;
 fs::remove(recording);
 {
  PublishGuard active(staging);
  if(!active.held()||!restore_copy(copies,load).empty()||fs::exists(recording)||!fs::exists(audio))return 125;
 }
 int tries=0;
 if(!restore_copy(copies,[&](const auto&){++tries;return false;}).empty()||
    tries!=2||!fs::exists(audio)||fs::exists(recording))return 123;
 if(restore_copy(copies,load)!=pending||!fs::exists(recording)||fs::exists(staging)||
    !move_new(pending,project))return 124;
 return 0;
}

static int check_wav_stream(const std::filesystem::path& folder){
 using namespace mtb;
 namespace fs=std::filesystem;
 const auto saved=folder/L"\u97f3\u58f0 - recording.mtbx";
 const auto wav=folder/"long.wav";
 constexpr unsigned bytes=48000*2*1500; // 25 minutes, larger than 128 MiB
 {
  std::ofstream out(wav,std::ios::binary);
  auto le=[&](unsigned v,int n=4){for(int i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));};
  out<<"RIFF";le(36+bytes);out<<"WAVEfmt ";le(16);le(1,2);le(1,2);
  le(48000);le(96000);le(2,2);le(16,2);out<<"data";le(bytes);
  out.seekp(44+bytes-96);for(unsigned i=0;i<48;++i)le(8192,2);
  out.close();if(!out)return 60;
 }
 hybrid::HybridEngine engine;
 sim_make::ProjectSetup setup;setup.project_name="Long recording";
 setup.engine=sim_make::EngineId::Fighting;
 if(!engine.create_project(setup))return 61;
 auto& session=engine.project();
 if(!session.add_asset({1,setup.engine,sim_make::AssetKind::Audio,"Recording","long.wav","",sim_make::AssetState::Imported})||
    !session.add_media_clip({1,1,1,sim_make::MediaClipKind::Audio,0,0,1500000,{}}))return 62;
 if(!engine.save_project_file(saved)||!engine.load_project_file(saved))return 63;
 app::TimelineAudio preview(engine.audio_mixer());
 auto check=[&](){
  auto& clock=session.media_playback();
  if(!clock.seek(1499999)||!clock.play()||
     !preview.update(session.media_timeline(),clock,[](auto,auto&){return false;})||
     preview.stream_count()!=1)return false;
  float sample=0;
  const bool ok=engine.mix_audio(&sample,1,48000,1)&&sample==0.25f;
  preview.reset();clock.stop();
  return ok;
 };
 if(!check())return 64;
 auto read_document=[&](){
  std::ifstream in(saved,std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in),{});
 };
 const auto original=read_document();
 if(original.empty()||!app::import_long_wav(saved,saved).project.empty())return 67;
 // Lose space before copying, during a chunked copy.
 // Neither failure may change the original or leak staging.
 auto files=[&](){
  std::set<fs::path> paths;
  for(const auto& entry:fs::directory_iterator(folder))paths.insert(entry.path());
  return paths;
 };
 const auto before=files();
 for(int fail:{1,2}){
  int calls=0;
  app::ImportControl low;
  low.available_bytes=[&](const fs::path&){return ++calls>=fail?0ull:1ull<<32;};
  try{app::import_long_wav(saved,wav,app::AudioPlacement::Append,&low);return 117;}
  catch(const app::RecordingSpaceError&){}
  if(calls!=fail||files()!=before||original!=read_document())return 118;
 }
 const auto imported=app::import_long_wav(saved,wav);
 if(imported.project.empty()||imported.start_ms!=1500000||imported.duration_ms!=1500000||
    fs::file_size(imported.recording)!=bytes+44||original!=read_document())return 68;
 {
  auto copy=std::make_unique<hybrid::HybridEngine>();
  if(!copy->load_project_file(imported.project))return 69;
  auto& project=copy->project();
  auto& clock=project.media_playback();
  app::TimelineAudio player(copy->audio_mixer());
  float sample=0;
  if(project.media_timeline().size()!=2||!clock.seek(2999999)||!clock.play()||
     !player.update(project.media_timeline(),clock,[](auto,auto&){return false;})||
     player.stream_count()!=1||!copy->mix_audio(&sample,1,48000,1)||sample!=0.25f)return 70;
 }
 if(int failure=check_publish_recovery(imported))return failure;
 fs::remove(imported.project);
 fs::remove(imported.recording);
 const auto moved=folder/"moved"/"recording.mtbx";
 if(!engine.save_project_file(moved)||!fs::remove(wav)||
    !engine.load_project_file(moved)||!check())return 65;
 const auto recovery=folder/"recovery";
 fs::create_directories(recovery);
 fs::rename(moved.parent_path()/"long.wav",recovery/"long.wav");
 hybrid::MissingAssetRecoveryReport report;
 if(!engine.recover_missing_assets({recovery},report)||!report.complete()||!check())return 66;
 return 0;
}

static int check_video_import(const std::filesystem::path& folder){
 using namespace mtb;
 const auto init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 if(FAILED(init))return 50;
 struct Cleanup{~Cleanup(){CoUninitialize();}} cleanup;
 const auto movie=std::filesystem::path(__FILE__).parent_path()/"fixtures"/"timeline_colors.mp4";
 const auto project=folder/"video.mtbx";
 hybrid::HybridEngine engine;
 sim_make::ProjectSetup setup;setup.project_name="MP4 round trip";
 setup.engine=sim_make::EngineId::Fighting;
 if(!engine.create_project(setup)||!engine.save_project_file(project))return 51;
 auto& session=engine.project();
 const auto invalid=folder/"invalid.mp4";
 {std::ofstream out(invalid);out<<"no video";}
 if(app::import_mp4(session,project,invalid)||!session.assets().records().empty()||
    !session.media_timeline().clips().empty())return 52;
 for(const auto& item:std::filesystem::directory_iterator(folder))
  if(item.path().filename().wstring().find(L"MTB-Video-")==0)return 53;
 if(!app::import_mp4(session,project,movie))return 54;
 const auto asset=session.assets().records().front();
 const auto copy=app::timeline_mp4_path(asset,project);
 if(copy.empty()||copy==movie||!app::append_mp4(session,asset.id,copy))return 55;
 if(!engine.save_project_file(project)||!engine.load_project_file(project))return 56;
 const auto& clips=engine.project().media_timeline().clips();
 if(clips.size()!=2||clips.front().kind!=sim_make::MediaClipKind::Video||
    clips.front().duration_ms!=1000||clips.back().start_ms!=1000||
    clips.back().asset_id!=asset.id)return 57;
 // A delayed AAC track must not be silently rebased to time zero.
 const auto delayed=movie.parent_path()/"timeline_delay.mp4";
 media::Mp4AudioTiming timing;
 if(timing.leading_silence(delayed,48000)!=2530000||timing.samples()!=31744||
    timing.leading_silence(movie,48000)||timing.samples()||
    timing.leading_silence(invalid,48000))return 89;
 const auto wav=folder/"delayed.wav";
 if(!media::extract_soundtrack(delayed,wav,1000))return 90;
 {
  audio::WavStreamDecoder decoder;
  if(!decoder.open(wav))return 91;
  auto peak=[&](unsigned position){
   audio::AudioStreamBuffer buffer(512,decoder.channels());
   if(!decoder.select_ms(position,position+10)||!decoder.pump(buffer))return -1.0f;
   float left=0,right=0,maximum=0;
   while(buffer.pop_frame(left,right)==audio::StreamRead::Frame)
    maximum=(std::max)(maximum,std::fabs(left));
   return maximum;
  };
  const auto early=peak(340),tone=peak(610);
  if(early<0||early>0.02f||tone<0.2f)return 92;
 }
 // A silent video must fail extraction without changing the saved project.
 using Placement=app::AudioPlacement;
 if(!app::import_long_wav(project,{},Placement::ExtractLastVideo).project.empty())return 81;
 // The fixture changes color at 500 ms and has an AAC tone from 500 to 600 ms.
 if(!app::import_mp4(session,project,movie.parent_path()/"timeline_sound.mp4"))return 82;
 const auto target=session.media_timeline().clips().back().id;
 if(!session.trim_media_clip(target,2350,200,600)||!engine.save_project_file(project))return 83;
 // The editor must be able to cancel during decoding, before publishing
 // either file. A later retry should see the original saved project.
 auto entries=[&](){
  std::set<std::filesystem::path> paths;
  for(const auto& entry:std::filesystem::directory_iterator(folder))paths.insert(entry.path());
  return paths;
 };
 // A trim at the very end of a WAV leaves no audio. The standalone
 // importer should refuse it without copying even the first chunk.
 const auto too_short=folder/"too-short.wav";
 if(!write_test_wav(too_short,1600))return 110;
 const auto before_cancel=entries();
 bool copied=false;
 app::ImportControl probe;
 probe.progress=[&](double value){if(value>0)copied=true;return true;};
 if(!app::import_long_wav(project,too_short,Placement::AlignLastVideo,&probe).project.empty()||
    copied||entries()!=before_cancel)return 111;
 double previous=0;
 bool cancelled=false,ordered=true;
 app::ImportControl control;
 control.progress=[&](double progress){
  if(progress<previous||progress>1)ordered=false;
  previous=progress;
  if(progress>0.05&&progress<0.3)cancelled=true;
  return !cancelled;
 };
 if(!app::import_long_wav(project,{},Placement::ExtractLastVideo,&control).project.empty()||
    !ordered||!cancelled||entries()!=before_cancel)return 109;
 // Reject an extraction before any PCM is written, and again if the
 // reserve disappears after writing the short fixture.
 for(int fail:{1,2}){
  int calls=0;
  app::ImportControl low;
  low.available_bytes=[&](const std::filesystem::path&){return ++calls>=fail?0ull:1ull<<32;};
  try{app::import_long_wav(project,{},Placement::ExtractLastVideo,&low);return 119;}
  catch(const app::RecordingSpaceError&){}
  if(calls!=fail||entries()!=before_cancel)return 120;
 }
 const auto extracted=app::import_long_wav(project,{},Placement::ExtractLastVideo);
 if(extracted.project.empty()||extracted.start_ms!=2350||extracted.duration_ms!=600)return 84;
 const auto aligned=app::import_long_wav(project,extracted.recording,Placement::AlignLastVideo);
 if(aligned.project.empty()||aligned.start_ms!=2350||aligned.duration_ms!=600)return 85;
 for(const auto* result:{&extracted,&aligned}){
  auto test=std::make_unique<hybrid::HybridEngine>();
  if(!test->load_project_file(result->project))return 86;
  auto& loaded=test->project();
  auto& clock=loaded.media_playback();
  app::TimelineAudio sound(test->audio_mixer());
  if(clock.duration_ms()!=2950||loaded.media_timeline().size()!=4)return 87;
  auto peak=[&](unsigned position){
   if(!clock.seek(position)||!clock.play()||
      !sound.update(loaded.media_timeline(),clock,[](auto,auto&){return false;}))return -1.0f;
   float block[480]{};
   if(!test->mix_audio(block,480,48000,1))return -1.0f;
   float maximum=0;
   for(auto value:block)maximum=(std::max)(maximum,std::fabs(value));
   return maximum;
  };
  const auto before=peak(2450),during=peak(2700),after=peak(2880);
  if(before<0||before>0.02f||during<0.2f||after<0||after>0.02f)return 88;
 }
 {std::ofstream change(copy,std::ios::app|std::ios::binary);change<<"altered";}
 if(engine.load_project_file(project)||engine.project().media_timeline().clips().size()!=3)return 58;
 return 0;
}
int main(){
 using namespace mtb;
 hybrid::HybridEngine host;
 sim_make::ProjectSetup setup;setup.project_name="Asset pipeline test";
 setup.engine=sim_make::EngineId::Fighting;
 if(!host.create_project(setup))return 1;
 auto& project=host.project();
 auto& pipeline=host.asset_imports();
 sim_make::AssetRecord hero{41,sim_make::EngineId::Fighting,sim_make::AssetKind::Character,
  "Hero","Assets/Characters/hero.fbx","",sim_make::AssetState::Pending};
 if(!pipeline.start(project,hero,[]{return hybrid::DecodedAsset<std::vector<std::uint8_t>>{{1,2,3,4},"sha256:hero"};}))return 2;
 if(!pipeline.busy()||project.assets().count(setup.engine)!=1)return 3;
 hybrid::AssetImportCompletion<std::vector<std::uint8_t>> result;
 auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(std::chrono::steady_clock::now()<deadline&&!pipeline.poll(result))
  std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(result.id!=41||result.state!=sim_make::AssetState::Imported||!result.image||
    *result.image!=std::vector<std::uint8_t>({1,2,3,4})||result.content_hash!="sha256:hero"||
    project.assets().find(41)->state!=sim_make::AssetState::Imported)return 5;
 if(pipeline.start(project,{42,sim_make::EngineId::Platformer,sim_make::AssetKind::Character,
    "Wrong engine","Assets/wrong.fbx","",sim_make::AssetState::Pending},[]{return hybrid::DecodedAsset<std::vector<std::uint8_t>>{{0},""};}))return 10;
 if(project.assets().count(sim_make::EngineId::Platformer)!=0)return 11;
 {
  // A result whose project was replaced meanwhile must not land on the new
  // project's asset with the same id (hybrid_asset_import_guard_test covers
  // the other cases without <windows.h>).
  hybrid::HybridEngine replaced_host;
  if(!replaced_host.create_project(setup))return 200;
  auto& replaced=replaced_host.project();
  auto& replaced_imports=replaced_host.asset_imports();
  if(!replaced_imports.start(replaced,{50,setup.engine,sim_make::AssetKind::Background,"Old",
      "Assets/import_50.png","",sim_make::AssetState::Pending},
      []{return hybrid::DecodedAsset<std::vector<std::uint8_t>>{{5},"sha256:old"};}))return 201;
  if(!replaced.create(setup)||!replaced.add_asset({50,setup.engine,sim_make::AssetKind::Character,
      "New","Assets/hero.png","sha256:new",sim_make::AssetState::Imported}))return 202;
  hybrid::AssetImportCompletion<std::vector<std::uint8_t>> stale;
  auto stale_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
  bool committed=false;
  while(std::chrono::steady_clock::now()<stale_deadline&&replaced_imports.busy()){
   if(replaced_imports.poll(stale))committed=true;
   else std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  const auto* kept=replaced.assets().find(50);
  if(committed||replaced_imports.busy()||!kept||kept->content_hash!="sha256:new"||
     kept->kind!=sim_make::AssetKind::Character)return 203;
 }

 sim_make::AssetRecord broken{43,sim_make::EngineId::Fighting,sim_make::AssetKind::Audio,
  "Broken audio","Assets/Audio/broken.wav","",sim_make::AssetState::Pending};
 if(!pipeline.start(project,broken,[]()->hybrid::DecodedAsset<std::vector<std::uint8_t>>{throw std::runtime_error("decode failed");}))return 6;
 deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(std::chrono::steady_clock::now()<deadline&&!pipeline.poll(result))
  std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(result.id!=43||result.state!=sim_make::AssetState::Failed||
    project.assets().find(43)->state!=sim_make::AssetState::Failed)return 7;

 sim_make::AssetRecord duplicate=hero;
 if(pipeline.start(project,duplicate,[]{return hybrid::DecodedAsset<std::vector<std::uint8_t>>{{9},""};}))return 8;
 if(project.assets().count(setup.engine)!=2)return 9;
 std::array<float,8> dialogue{{1,1,.75f,.75f,.5f,.5f,.25f,.25f}};
 if(!project.assets().add({44,setup.engine,sim_make::AssetKind::Audio,"Voice line","Audio/voice.wav","sha256:voice",sim_make::AssetState::Imported}))return 12;
 if(!host.bind_voice_line(44,{dialogue.data(),4,48000,2},.5f))return 13;
 auto voice=host.play_voice_line();
 if(!voice.valid()||host.audio_mixer().active_voices()!=1)return 14;
 std::array<float,8> mixed{};
 if(!host.mix_audio(mixed.data(),4,48000,2)||mixed[0]<.49f||mixed[0]>.51f)return 15;
 if(host.audio_mixer().active_voices()!=0)return 16;
 if(!project.assets().add({45,setup.engine,sim_make::AssetKind::Audio,"Imported dialogue","Assets/voice.wav","",sim_make::AssetState::Imported}))return 17;
 std::vector<std::uint8_t> wav(48,0);
 auto put16=[&](std::size_t p,std::uint16_t v){wav[p]=std::uint8_t(v);wav[p+1]=std::uint8_t(v>>8);};
 auto put32=[&](std::size_t p,std::uint32_t v){for(int i=0;i<4;++i)wav[p+i]=std::uint8_t(v>>(8*i));};
 wav[0]='R';wav[1]='I';wav[2]='F';wav[3]='F';put32(4,40);
 wav[8]='W';wav[9]='A';wav[10]='V';wav[11]='E';
 wav[12]='f';wav[13]='m';wav[14]='t';wav[15]=' ';put32(16,16);
 put16(20,1);put16(22,1);put32(24,48000);put32(28,96000);put16(32,2);put16(34,16);
 wav[36]='d';wav[37]='a';wav[38]='t';wav[39]='a';put32(40,4);put16(44,16384);put16(46,8192);
 if(!host.load_voice_line_asset(45,wav)||host.play_voice_line().valid()==false)return 18;
 std::array<float,4> dialogue_mix{};
 if(!host.mix_audio(dialogue_mix.data(),4,48000,1)||dialogue_mix[0]<.49f)return 19;
 std::stringstream saved;
 if(!host.save_project(saved))return 10;
 hybrid::HybridEngine restored;
 if(!restored.load_project(saved)||!restored.project().open()||
    restored.project().assets().count(setup.engine)!=4||
    restored.project().assets().find(41)->state!=sim_make::AssetState::Imported||
    restored.project().assets().find(43)->state!=sim_make::AssetState::Failed||
    !restored.project().assets().find(44))return 11;
 hybrid::HybridEngine persistence;
 if(!persistence.create_project(setup))return 20;
 const auto base=std::filesystem::temp_directory_path()/"mtbx_asset_persistence_test";
 const auto source_root=base/"source";const auto target_root=base/"target";
 std::error_code fs_error;std::filesystem::remove_all(base,fs_error);fs_error.clear();
 std::filesystem::create_directories(source_root/"Assets",fs_error);if(fs_error)return 21;
 std::filesystem::create_directories(target_root,fs_error);if(fs_error)return 22;
 const std::vector<std::uint8_t> image_bytes{137,80,78,71,13,10,26,10,1,2,3,4};
 {std::ofstream image(source_root/"Assets"/"image.png",std::ios::binary);if(!image)return 23;image.write(reinterpret_cast<const char*>(image_bytes.data()),static_cast<std::streamsize>(image_bytes.size()));if(!image)return 24;}
 std::uint64_t image_hash=14695981039346656037ull;for(auto byte:image_bytes){image_hash^=byte;image_hash*=1099511628211ull;}
 char image_hash_text[32]{};std::snprintf(image_hash_text,sizeof(image_hash_text),"fnv1a64:%016llx",static_cast<unsigned long long>(image_hash));
 if(!persistence.project().assets().add({1,setup.engine,sim_make::AssetKind::Background,"Test image","Assets/image.png",image_hash_text,sim_make::AssetState::Imported}))return 25;
 persistence.set_project_asset_root(source_root);
 std::uint64_t duplicate_id=0;
 if(!persistence.duplicate_project_asset(1,"Test image Copy",duplicate_id)||duplicate_id==1||
    !persistence.project().assets().find(duplicate_id)||
    persistence.project().assets().find(duplicate_id)->relative_source=="Assets/image.png"||
    !std::filesystem::exists(source_root/"Assets"/("duplicate_"+std::to_string(duplicate_id)+".png")))return 29;
 // Stage state must follow the project through Save As and asset recovery.
 stage::StageConfig editor,portable;
 editor.camera_x=24.5;editor.zoom=1.25;
 editor.layers[3]={(source_root/"Assets"/"image.png").wstring(),0.5,12,-8,false};
 auto& staged=persistence.project();
 auto& objects=staged.stage_objects();
 auto& points=staged.stage_checkpoints();
 using stage::ObjectKind;
 namespace edit=app::stage_edit;
 if(!stage::make_project_relative(editor,source_root,portable)||!staged.update_stage_config(portable)||
    !edit::add_object(objects,1,ObjectKind::Static,{0,60,500,40},0)||
    !edit::add_object(objects,5,ObjectKind::Pickup,{5,10,12,12},0)||
    !edit::add_object(objects,70,ObjectKind::Door,{0,0,10,10},0)||
    !edit::replace_object(objects,70,ObjectKind::Door,{10,20,30,40},5)||
    !edit::add_object(objects,71,ObjectKind::Hazard,{120,20,30,40},17)||
    !edit::add_object(objects,72,ObjectKind::Destructible,{220,20,30,40},65)||
    !edit::add_checkpoint(points,80,100,100)||!edit::add_checkpoint(points,81,300,-40)||
    !edit::remove_checkpoint(points,80))return 44;
 const auto stage_matches=[&](const sim_make::HybridProjectSession& session){
  stage::StageConfig resolved;
  stage::CheckpointState cp;
  const auto& saved=session.stage_objects();
  if(!edit::check_stage(saved,session.stage_checkpoints()).playable())return false;
  const auto* door=saved.find(70);
  const auto* hazard=saved.find(71);
  const auto* wall=saved.find(72);
  if(!saved.find(5)||saved.find(5)->kind!=ObjectKind::Pickup||
     !hazard||hazard->kind!=ObjectKind::Hazard||hazard->damage_per_second!=17||
     !wall||wall->kind!=ObjectKind::Destructible||wall->health!=65||
     session.stage_checkpoints().size()!=1)return false;
  if(!stage::resolve_project_paths(session.stage_config(),target_root,resolved))return false;
  const auto& layer=resolved.layers[3];
  return resolved.camera_x==24.5&&resolved.zoom==1.25&&!layer.visible&&layer.x==12&&layer.y==-8&&
         std::filesystem::path(layer.path)==target_root/"Assets"/"image.png"&&
         door&&door->kind==ObjectKind::Door&&door->visual.bounds.x==10&&door->locked&&door->required_key==5&&session.stage_checkpoints().active(cp)&&
         cp.id==81&&cp.y==-40;
 };
 const auto saved_path=target_root/"project.mtbx";
 if(!persistence.save_project_file(saved_path,0)||!std::filesystem::exists(target_root/"Assets"/"image.png"))return 26;
 hybrid::HybridEngine reopened;
 if(!reopened.load_project_file(saved_path)||!reopened.project().assets().find(1)||!reopened.project().assets().find(duplicate_id))return 27;
 if(!stage_matches(reopened.project()))return 45;
 const auto autosave=app::autosave_path(saved_path);
 if(!reopened.save_project_file(autosave,2)||!reopened.save_project_file(autosave,2))return 46;
 {std::ofstream damaged(autosave,std::ios::trunc);damaged<<"incomplete";}
 auto expected_backup=autosave;expected_backup+=".bak1";
 if(app::recover_autosave(saved_path,[&](const auto& candidate){return reopened.load_project_file(candidate);})!=expected_backup||
    !stage_matches(reopened.project()))return 47;
 std::ifstream restored_image(target_root/"Assets"/"image.png",std::ios::binary);
 std::vector<std::uint8_t> restored_bytes((std::istreambuf_iterator<char>(restored_image)),std::istreambuf_iterator<char>());
 restored_image.close();
 if(restored_bytes!=image_bytes)return 28;

 // Integrity validation, transactional load failure preservation, and missing asset recovery.
 hybrid::ProjectIntegrityReport report;
 if(!reopened.validate_project_integrity(report)||!report.ok()||report.valid_assets!=2)return 30;
 // Also test Save As with different casing on Windows / equivalent paths doesn't fail self-copy.
 if(!reopened.save_project_file(saved_path,1))return 31;

 // Remove asset 1 from target_root and corrupt duplicate asset, keeping a backup copy in recovery_dir (and a bad decoy in decoy_dir).
 const auto decoy_dir=base/"decoy";
 const auto recovery_dir=base/"recovery";
 std::filesystem::create_directories(decoy_dir/"Assets",fs_error);if(fs_error)return 32;
 std::filesystem::create_directories(recovery_dir/"Assets",fs_error);if(fs_error)return 33;
 {std::ofstream wrong(decoy_dir/"Assets"/"image.png",std::ios::binary);wrong<<"wrong bytes";}
 {std::ofstream good(recovery_dir/"Assets"/"image.png",std::ios::binary);good.write(reinterpret_cast<const char*>(image_bytes.data()),static_cast<std::streamsize>(image_bytes.size()));}
 std::filesystem::remove(target_root/"Assets"/"image.png",fs_error);if(fs_error)return 34;

 // Transactional load_project_file failure must preserve an already-open project on HybridEngine.
 hybrid::HybridEngine active_engine;
 sim_make::ProjectSetup active_setup;active_setup.project_name="Stay Intact";active_setup.engine=sim_make::EngineId::Platformer;
 if(!active_engine.create_project(active_setup))return 35;
 if(active_engine.load_project_file(saved_path)||!active_engine.project().open()||
    active_engine.project().setup().project_name!="Stay Intact")return 36;

 // Inspect integrity of saved_path without opening it on active_engine.
 hybrid::ProjectIntegrityReport broken_report;
 if(active_engine.inspect_project_file_integrity(saved_path,broken_report)||
    broken_report.ok()||broken_report.issues.size()!=1||
    broken_report.issues[0].asset_id!=1||
    broken_report.issues[0].status!=hybrid::AssetIntegrityStatus::MissingFile)return 37;

 // Corrupt duplicate asset and add an unrecoverable audio asset to a separate project for recovery testing.
 std::filesystem::remove(target_root/"Assets"/("duplicate_"+std::to_string(duplicate_id)+".png"),fs_error);
 const auto dup_name="duplicate_"+std::to_string(duplicate_id)+".png";
 {std::ofstream flat_good(recovery_dir/dup_name,std::ios::binary);flat_good.write(reinterpret_cast<const char*>(image_bytes.data()),static_cast<std::streamsize>(image_bytes.size()));}
 // Load via raw project file so we can run missing asset recovery on reopened.
 sim_make::HybridProjectSession raw_session;
 if(!sim_make::load_project_file(saved_path,raw_session))return 38;
 hybrid::HybridEngine recovery_host;
 std::stringstream raw_stream;
 if(!sim_make::save_project(raw_stream,raw_session)||!recovery_host.load_project(raw_stream))return 39;
 recovery_host.set_project_asset_root(target_root);
 // Add an unrecoverable non-dependent asset to verify unresolved reporting and mark_unrecovered_failed.
 if(!recovery_host.project().assets().add({99,setup.engine,sim_make::AssetKind::Effect,"Missing FX","Assets/missing.fx","fnv1a64:deadbeefdeadbeef",sim_make::AssetState::Imported}))return 40;
 hybrid::MissingAssetRecoveryReport recovery_report;
 if(recovery_host.recover_missing_assets({decoy_dir,recovery_dir},recovery_report,true)||
    recovery_report.complete()||recovery_report.recovered_asset_ids.size()!=2||
    recovery_report.unresolved_asset_ids.size()!=1||recovery_report.unresolved_asset_ids[0]!=99||
    recovery_host.project().assets().find(99)->state!=sim_make::AssetState::Failed)return 41;
 // Verify recovered bytes match original and project now passes integrity validation.
 hybrid::ProjectIntegrityReport post_recovery;
 if(!recovery_host.validate_project_integrity(post_recovery)||!post_recovery.ok()||
    !recovery_host.save_project_file(saved_path,0))return 42;
 hybrid::HybridEngine clean_reopen;
 if(!clean_reopen.load_project_file(saved_path))return 43;
 if(!stage_matches(clean_reopen.project()))return 48;

 if(const int failure=check_wav_recovery(base))return failure;
 const auto music_folder=base/L"Mix \u2013 \u00e9tude \u97f3\u697d";
 std::filesystem::create_directories(music_folder);
 if(const int failure=check_wav_stream(music_folder))return failure;
 if(const int failure=check_video_import(base))return failure;
 std::filesystem::remove_all(base,fs_error);
 return 0;
}
