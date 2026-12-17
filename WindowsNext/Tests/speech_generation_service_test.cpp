#include "../Source/Core/speech_generation_service.hpp"
#include "../Source/Core/voice_generation_workflow.hpp"
#include <stdexcept>
#include <chrono>
using namespace mtb::audio;
static void tag(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(s[i]));}
static void u16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(v&255);b.push_back((v>>8)&255);}
static void u32(std::vector<std::uint8_t>& b,unsigned v){for(int i=0;i<4;++i)b.push_back((v>>(8*i))&255);}
static std::vector<std::uint8_t> wav(){
 std::vector<std::uint8_t>b;tag(b,"RIFF");u32(b,44);tag(b,"WAVE");tag(b,"fmt ");u32(b,16);
 u16(b,1);u16(b,1);u32(b,48000);u32(b,96000);u16(b,2);u16(b,16);
 tag(b,"data");u32(b,8);for(int i=0;i<4;++i)u16(b,static_cast<unsigned>(static_cast<std::int16_t>(i*4096)));
 return b;
}
class FakeSpeech final:public SpeechProvider{
 SpeechProviderKind kind_;bool available_;public:unsigned calls=0;
 FakeSpeech(SpeechProviderKind kind,bool available=true):kind_(kind),available_(available){}
 SpeechProviderKind kind()const override{return kind_;}
 bool available()const override{return available_;}
 bool synthesize(const SpeechRequest&,std::vector<std::uint8_t>& output)override{++calls;output=wav();return true;}
};
int main(){
 SpeechRequest request;request.text="Welcome to the stage.";request.locale="en-AU";request.voice_id="narrator";
 FakeSpeech local(SpeechProviderKind::Local),online(SpeechProviderKind::Online);
 SpeechGenerationService service;service.set_local_provider(&local);service.set_online_provider(&online);
 auto local_result=service.generate(request);
 if(!local_result||local_result.used_online||local.calls!=1||online.calls!=0)return 1;
 service.set_routing_mode(SpeechRoutingMode::LocalFirst);
 auto preferred=service.generate(request);
 if(!preferred||preferred.used_online||local.calls!=2||online.calls!=0)return 2;
 service.set_local_provider(nullptr);
 auto blocked_fallback=service.generate(request);
 if(blocked_fallback||online.calls!=0)return 3;
 service.approve_online(true);
 // Invalid enum values must fail closed, even with online approval.
 service.set_routing_mode(static_cast<SpeechRoutingMode>(255));
 if(service.generate(request)||local.calls!=2||online.calls!=0)return 13;
 service.set_routing_mode(SpeechRoutingMode::LocalFirst);
 auto approved=service.generate(request);
 if(!approved||!approved.used_online||online.calls!=1)return 4;
 service.set_routing_mode(SpeechRoutingMode::LocalOnly);
 auto local_only=service.generate(request);
 if(local_only||online.calls!=1)return 5;
 service.set_routing_mode(SpeechRoutingMode::OnlineApproved);
 service.approve_online(false);
 if(service.generate(request)||online.calls!=1)return 6;
 service.approve_online(true);
 auto invalid=request;invalid.text.clear();if(service.generate(invalid)||online.calls!=1)return 7;
 invalid=request;invalid.voice_id.clear();if(service.generate(invalid)||online.calls!=1)return 8;
 invalid=request;invalid.output_name="speech.mp3";if(service.generate(invalid)||online.calls!=1)return 9;
 invalid=request;invalid.output_name="../escape.wav";if(service.generate(invalid)||online.calls!=1)return 13;
 invalid=request;invalid.output_name="folder\\\\speech.wav";if(service.generate(invalid)||online.calls!=1)return 14;
 invalid=request;invalid.output_name="C:escape.wav";if(service.generate(invalid)||online.calls!=1)return 15;
 service.set_routing_mode(static_cast<SpeechRoutingMode>(255));
 if(service.generate(request)||online.calls!=1)return 16;
 service.set_routing_mode(SpeechRoutingMode::OnlineApproved);
 FakeSpeech unavailable(SpeechProviderKind::Online,false);service.set_online_provider(&unavailable);
 if(service.generate(request)||unavailable.calls!=0)return 10;
 class FailingLocal final:public SpeechProvider{
 public:unsigned calls=0;
 SpeechProviderKind kind()const override{return SpeechProviderKind::Local;}
 bool available()const override{return true;}
 bool synthesize(const SpeechRequest&,std::vector<std::uint8_t>&)override{++calls;return false;}
 } failing_local;
 FakeSpeech fallback_online(SpeechProviderKind::Online);
 SpeechGenerationService fallback;fallback.set_local_provider(&failing_local);fallback.set_online_provider(&fallback_online);
 fallback.set_routing_mode(SpeechRoutingMode::LocalFirst);
 if(fallback.generate(request)||failing_local.calls!=1||fallback_online.calls!=0)return 11;
 fallback.approve_online(true);
 auto fallback_result=fallback.generate(request);
 if(!fallback_result||!fallback_result.used_online||failing_local.calls!=2||fallback_online.calls!=1)return 12;
 class ThrowingLocal final:public SpeechProvider{
 public:
 SpeechProviderKind kind()const override{return SpeechProviderKind::Local;}
 bool available()const override{return true;}
 bool synthesize(const SpeechRequest&,std::vector<std::uint8_t>&)override{throw std::runtime_error("provider failure");}
 } throwing_local;
 FakeSpeech never_online(SpeechProviderKind::Online);
 SpeechGenerationService exception_safe;
 exception_safe.set_local_provider(&throwing_local);
 exception_safe.set_online_provider(&never_online);
 exception_safe.set_routing_mode(SpeechRoutingMode::LocalFirst);
 if(exception_safe.generate(request)||never_online.calls!=0)return 17;
 exception_safe.approve_online(true);
 FakeSpeech approved_after_throw(SpeechProviderKind::Online);
 exception_safe.set_online_provider(&approved_after_throw);
 auto after_throw=exception_safe.generate(request);
 if(!after_throw||!after_throw.used_online||approved_after_throw.calls!=1)return 18;
 // Provider discovery failures must not bypass a policy-authorized fallback.
 class ThrowingProbe final:public SpeechProvider {
  bool throw_kind_;
 public:
  unsigned calls=0;
  explicit ThrowingProbe(bool throw_kind):throw_kind_(throw_kind){}
  SpeechProviderKind kind()const override{
   if(throw_kind_)throw std::runtime_error("kind probe failure");
   return SpeechProviderKind::Local;
  }
  bool available()const override{
   if(!throw_kind_)throw std::runtime_error("availability probe failure");
   return true;
  }
  bool synthesize(const SpeechRequest&,std::vector<std::uint8_t>&)override{++calls;return false;}
 };
 for(bool throw_kind:{false,true}){
  ThrowingProbe probe(throw_kind);
  FakeSpeech recovery_online(SpeechProviderKind::Online);
  SpeechGenerationService recovery;
  recovery.set_local_provider(&probe);
  recovery.set_online_provider(&recovery_online);
  recovery.set_routing_mode(SpeechRoutingMode::LocalFirst);
  if(recovery.generate(request)||probe.calls!=0||recovery_online.calls!=0)return 22;
  recovery.approve_online(true);
  const auto result=recovery.generate(request);
  if(!result||!result.used_online||probe.calls!=0||recovery_online.calls!=1)return 23;
  recovery.set_routing_mode(SpeechRoutingMode::LocalOnly);
  if(recovery.generate(request)||recovery_online.calls!=1)return 24;
  recovery.set_routing_mode(SpeechRoutingMode::OnlineApproved);
  recovery.set_online_provider(&probe);
  if(recovery.generate(request)||probe.calls!=0)return 25;
 }
 namespace fs = std::filesystem;
 const auto root=fs::temp_directory_path()/("mtb_voice_workflow_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(root))return 19;
 struct Cleanup { fs::path p; ~Cleanup(){std::error_code ec;fs::remove_all(p,ec);} } cleanup{root};
 mtb::sim_make::AssetCatalog catalog;
 service.set_local_provider(&local);
 service.set_routing_mode(SpeechRoutingMode::LocalOnly);
 auto saved=generate_voice_asset(service,request,root,501,"Narrator",mtb::sim_make::EngineId::Fighting,catalog);
 if(!saved.saved||saved.asset_id!=501||saved.used_online||!catalog.find(501))return 20;
 auto calls=local.calls;
 if(generate_voice_asset(service,request,root,501,"Duplicate",mtb::sim_make::EngineId::Fighting,catalog).saved||local.calls!=calls)return 21;
 return 0;
}
