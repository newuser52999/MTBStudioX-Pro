// Free, offline Windows voices through the Voice Generator service
// (Source/AppShell/windows_speech_provider.hpp). Windows only. If the machine
// has no SAPI voices the test says so and checks only that nothing is faked.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../Source/AppShell/windows_speech_provider.hpp"
#include "../Source/AppShell/dialogue_voice.hpp"
#include "../Source/AppShell/timeline_audio.hpp"
#include "../Source/Core/hybrid_project_persistence.hpp"
#include <algorithm>
#include <sstream>
#include <cassert>
#include <cstdio>
// Exercise the same saved asset and voice bus as the window, even on
// Windows runners without speakers. A valid handle alone could be silent.
static void check_kept_speech(const std::vector<std::uint8_t>& wav){
 using namespace mtb;
 namespace fs=std::filesystem;
 const auto folder=fs::temp_directory_path()/
  (L"MTB speech "+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
 assert(fs::create_directory(folder));
 sim_make::HybridProjectSession session;
 sim_make::ProjectSetup setup;setup.project_name="Speech";
 audio::DialogueCue cue;cue.id=1;cue.text="Check the saved voice.";cue.locale="en";cue.end_ms=3000;
 assert(session.create(setup)&&session.dialogue().add(cue));
 std::wstring error;
 std::uint64_t id=0;
 assert(app::dialogue_voice::keep(session,folder/"voice.mtbx",cue.id,wav,id,error)&&id);
 std::stringstream project;
 sim_make::HybridProjectSession reopened;
 assert(sim_make::save_project(project,session)&&sim_make::load_project(project,reopened));
 const auto* saved=reopened.dialogue().find(cue.id);
 assert(saved&&saved->voice_asset_id==id);
 app::KeptDialogueVoices voices(folder,reopened.assets(),reopened.setup().engine);
 auto audio=voices.load_voice(id);
 assert(audio&&audio->valid()&&audio->sample_rate==22050&&audio->channels==1);
 mtb::audio::AudioMixer mixer;
 assert(mtb::audio::preview_dialogue_cue(reopened.dialogue(),cue.id,reopened.assets(),
   reopened.setup().engine,audio,mixer).valid());
 std::vector<float> output(audio->samples.size());
 assert(mixer.mix(output.data(),output.size(),audio->sample_rate,1));
 assert(std::any_of(output.begin(),output.end(),[](float sample){return std::abs(sample)>0.001f;}));
 std::printf("Kept speech reopened and mixed: %zu frames\n",output.size());
 fs::remove_all(folder);
}

int main(){
 const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 assert(SUCCEEDED(com));
 {
  using namespace mtb::audio;
  WindowsSpeechProvider windows;
  SpeechGenerationService service;
  service.set_local_provider(&windows);
  assert(service.routing_mode()==SpeechRoutingMode::LocalOnly);   // free, offline, no online slot used
  const auto voices=WindowsSpeechProvider::voices();
  std::printf("Windows voices installed: %zu\n",voices.size());
  for(const auto& v:voices)std::printf("  %ls [%ls]\n",v.name.c_str(),v.language.c_str());
  std::vector<std::uint8_t> bytes;
  // An unknown voice is refused, never replaced by another.
  assert(!windows.synthesize({"Hello","en","No such voice","x.wav"},bytes)&&bytes.empty());
  if(voices.empty()){
   assert(!windows.available());
   assert(!service.generate({"Hello","en","default","line.wav"}));
   std::printf("No SAPI voices here: nothing to speak with, and nothing faked.\n");
  }else{
   assert(windows.available());
   // The default voice and a named one both speak; the result imports as a WAV.
   const auto spoken=service.generate({"Hello from MTBStudioX Pro.","en","default","line.wav"});
   assert(spoken&&!spoken.used_online);
   const auto& meta=spoken.audio.asset.metadata;
   std::printf("default voice: %u Hz, %.2f s\n",meta.sample_rate,meta.duration_seconds);
   assert(meta.sample_rate==22050&&meta.duration_seconds>0.3&&meta.duration_seconds<10);
   const auto named=service.generate({"Second line.","en",mtb::text::wide_to_utf8(voices.front().id),"line2.wav"});
   assert(named&&named.audio.asset.metadata.duration_seconds>0.2);
   assert(windows.synthesize({"Check the saved voice.","en","default","line.wav"},bytes));
   check_kept_speech(bytes);
   // Markup in a line is read as text, not obeyed (no SSML injection).
   assert(windows.synthesize({"<silence msec=\"60000\"/> short","en","default","x.wav"},bytes));
   assert(bytes.size()<22050*2*20);                                // far less than a minute of audio
   // Non-English text survives the UTF-8 to Windows conversion.
   assert(windows.synthesize({"Caf\xC3\xA9 d\xC3\xA9j\xC3\xA0 vu","fr","default","x.wav"},bytes)&&bytes.size()>44);
  }
  // The service still refuses invalid requests before any provider runs.
  assert(!service.generate({"","en","default","line.wav"}));
  assert(!service.generate({"Hi","en","default","line.mp3"}));
 }
 CoUninitialize();
 return 0;
}
#else
int main(){return 0;}
#endif
