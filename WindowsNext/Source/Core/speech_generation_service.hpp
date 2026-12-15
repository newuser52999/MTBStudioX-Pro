#pragma once
#include "audio_asset_importer.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::audio {
enum class SpeechProviderKind : std::uint8_t { Local, Online };
enum class SpeechRoutingMode : std::uint8_t { LocalOnly, LocalFirst, OnlineApproved };
struct SpeechRequest {
 std::string text;
 std::string locale="en";
 std::string voice_id;
 std::string output_name="speech.wav";
};
struct SpeechSynthesisResult {
 AudioImportResult audio;
 SpeechProviderKind provider=SpeechProviderKind::Local;
 bool used_online=false;
 explicit operator bool()const{return static_cast<bool>(audio);}
};
class SpeechProvider {
public:
 virtual ~SpeechProvider()=default;
 virtual SpeechProviderKind kind()const=0;
 virtual bool available()const=0;
 virtual bool synthesize(const SpeechRequest& request,std::vector<std::uint8_t>& encoded_audio)=0;
};
// Provider adapter boundary: this layer does not bundle a cloud service or
// pretend to synthesize speech. Concrete local/online providers implement it.
class SpeechGenerationService {
 SpeechProvider* local_=nullptr;
 SpeechProvider* online_=nullptr;
 SpeechRoutingMode mode_=SpeechRoutingMode::LocalOnly;
 bool online_approved_=false;
 static bool valid_request(const SpeechRequest& r){
  return !r.text.empty()&&r.text.size()<=16384&&!r.locale.empty()&&r.locale.size()<=32&&
         !r.voice_id.empty()&&r.voice_id.size()<=128&&
         (r.output_name.size()>=5&&r.output_name.substr(r.output_name.size()-4)==".wav");
 }
 SpeechSynthesisResult run(SpeechProvider& provider,const SpeechRequest& request)const{
  SpeechSynthesisResult result;result.provider=provider.kind();result.used_online=provider.kind()==SpeechProviderKind::Online;
  std::vector<std::uint8_t> bytes;
  if(!provider.synthesize(request,bytes))return result;
  result.audio=AudioAssetImporter::import_bytes(request.output_name,bytes);
  return result;
 }
public:
 void set_local_provider(SpeechProvider* provider){local_=provider;}
 void set_online_provider(SpeechProvider* provider){online_=provider;}
 void set_routing_mode(SpeechRoutingMode mode){mode_=mode;}
 SpeechRoutingMode routing_mode()const{return mode_;}
 void approve_online(bool approved){online_approved_=approved;}
 bool online_approved()const{return online_approved_;}
 SpeechSynthesisResult generate(const SpeechRequest& request)const{
  if(!valid_request(request)||
     (mode_!=SpeechRoutingMode::LocalOnly&&mode_!=SpeechRoutingMode::LocalFirst&&
      mode_!=SpeechRoutingMode::OnlineApproved))return {};
  if(mode_==SpeechRoutingMode::LocalOnly){
   if(!local_||!local_->available()||local_->kind()!=SpeechProviderKind::Local)return {};
   return run(*local_,request);
  }
  if(mode_==SpeechRoutingMode::LocalFirst&&local_&&local_->available()&&local_->kind()==SpeechProviderKind::Local){
   auto local_result=run(*local_,request);
   if(local_result)return local_result;
  }
  // Online generation always requires explicit approval, including fallback.
  if(!online_approved_||!online_||!online_->available()||online_->kind()!=SpeechProviderKind::Online)return {};
  return run(*online_,request);
 }
};
} // namespace mtb::audio
