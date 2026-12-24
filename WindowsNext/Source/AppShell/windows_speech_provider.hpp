#pragma once
// Free, offline speech from the voices built into Windows (SAPI 5): the first
// Voice Generator provider (owner's rule: free providers only, see
// docs/VOICE_PROVIDERS.md). It plugs into SpeechGenerationService as the
// local provider and returns a 16-bit mono WAV. Call from a COM-initialized
// thread. The user's text is never read as SSML/XML markup.
#ifdef _WIN32
#include "../Core/speech_generation_service.hpp"
#include "../Core/utf8_text_file.hpp"
#include <windows.h>
#include <sapi.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>
#include <ole2.h>
#include <string>
#include <vector>
#ifdef _MSC_VER
#pragma comment(lib,"sapi.lib")
#pragma comment(lib,"ole32.lib")
#endif

namespace mtb::audio {

struct WindowsVoice {
 std::wstring id;        // SAPI token id, stable across runs on one PC
 std::wstring name;      // e.g. "Microsoft Zira Desktop - English (United States)"
 std::wstring language;  // hex LCID list from the token, e.g. "409"
};

class WindowsSpeechProvider final:public SpeechProvider {
 template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
 static std::wstring take(wchar_t* text){std::wstring out=text?text:L"";if(text)CoTaskMemFree(text);return out;}

 static bool find_token(const std::wstring& wanted,Ptr<ISpObjectToken>& found){
  Ptr<ISpObjectTokenCategory> category;
  Ptr<IEnumSpObjectTokens> tokens;
  if(FAILED(CoCreateInstance(CLSID_SpObjectTokenCategory,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&category)))||
     FAILED(category->SetId(SPCAT_VOICES,FALSE))||FAILED(category->EnumTokens(nullptr,nullptr,&tokens)))return false;
  Ptr<ISpObjectToken> token;
  while(tokens->Next(1,token.ReleaseAndGetAddressOf(),nullptr)==S_OK){
   wchar_t* id=nullptr;wchar_t* name=nullptr;
   const std::wstring token_id=SUCCEEDED(token->GetId(&id))?take(id):L"";
   const std::wstring token_name=SUCCEEDED(token->GetStringValue(nullptr,&name))?take(name):L"";
   if(wanted==token_id||wanted==token_name){found=token;return true;}
  }
  return false;
 }
public:
 // Voices installed on this PC, in Windows' order. Empty when SAPI or its
 // voices are missing (some server or N installations).
 static std::vector<WindowsVoice> voices(){
  std::vector<WindowsVoice> out;
  Ptr<ISpObjectTokenCategory> category;
  Ptr<IEnumSpObjectTokens> tokens;
  if(FAILED(CoCreateInstance(CLSID_SpObjectTokenCategory,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&category)))||
     FAILED(category->SetId(SPCAT_VOICES,FALSE))||FAILED(category->EnumTokens(nullptr,nullptr,&tokens)))return out;
  Ptr<ISpObjectToken> token;
  while(tokens->Next(1,token.ReleaseAndGetAddressOf(),nullptr)==S_OK){
   WindowsVoice voice;
   wchar_t* text=nullptr;
   if(SUCCEEDED(token->GetId(&text)))voice.id=take(text);
   text=nullptr;if(SUCCEEDED(token->GetStringValue(nullptr,&text)))voice.name=take(text);
   Ptr<ISpDataKey> attributes;
   if(SUCCEEDED(token->OpenKey(L"Attributes",&attributes))){
    text=nullptr;if(SUCCEEDED(attributes->GetStringValue(L"Language",&text)))voice.language=take(text);
   }
   if(!voice.id.empty())out.push_back(std::move(voice));
  }
  return out;
 }

 SpeechProviderKind kind()const override{return SpeechProviderKind::Local;}
 bool available()const override{return !voices().empty();}

 // request.voice_id: a token id or display name from voices(), or "default"
 // for Windows' default voice. Writes a 22.05 kHz 16-bit mono WAV.
 bool synthesize(const SpeechRequest& request,std::vector<std::uint8_t>& encoded_audio)override{
  encoded_audio.clear();
  const std::wstring text=mtb::text::utf8_to_wide(request.text);
  if(text.empty()||text.size()>16384)return false;
  Ptr<ISpVoice> voice;
  if(FAILED(CoCreateInstance(CLSID_SpVoice,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&voice))))return false;
  if(request.voice_id!="default"){
   Ptr<ISpObjectToken> token;
   if(!find_token(mtb::text::utf8_to_wide(request.voice_id),token)||FAILED(voice->SetVoice(token.Get())))return false;
  }
  // Route SAPI directly to PCM in memory. Neither Preview nor Keep needs
  // a writable TEMP folder, a file-backed SAPI stream or an output device.
  Ptr<IStream> pcm;
  if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,pcm.GetAddressOf())))return false;
  WAVEFORMATEX format{};
  format.wFormatTag=WAVE_FORMAT_PCM;format.nChannels=1;format.nSamplesPerSec=22050;format.wBitsPerSample=16;
  format.nBlockAlign=static_cast<WORD>(format.nChannels*format.wBitsPerSample/8);
  format.nAvgBytesPerSec=format.nSamplesPerSec*format.nBlockAlign;
  Ptr<ISpStream> stream;
  if(FAILED(CoCreateInstance(CLSID_SpStream,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&stream)))||
     FAILED(stream->SetBaseStream(pcm.Get(),SPDFID_WaveFormatEx,&format))||
     FAILED(voice->SetOutput(stream.Get(),FALSE)))return false;
  // SPF_IS_NOT_XML: the line is spoken as written, never parsed as markup.
  const HRESULT spoken=voice->Speak(text.c_str(),SPF_IS_NOT_XML|SPF_PURGEBEFORESPEAK,nullptr);
  voice.Reset();
  if(FAILED(spoken)||FAILED(stream->Close()))return false;
  stream.Reset();

  // SetBaseStream writes raw samples, unlike BindToFile. Wrap exactly the
  // reported byte count (HGLOBAL capacity can exceed the stream length).
  STATSTG stat{};
  constexpr ULONG max_bytes=2U*64U*1024U*1024U; // decoder limit for mono PCM16
  if(FAILED(pcm->Stat(&stat,STATFLAG_NONAME))||!stat.cbSize.QuadPart||
     stat.cbSize.QuadPart>max_bytes||stat.cbSize.QuadPart%format.nBlockAlign||
     FAILED(pcm->Seek({},STREAM_SEEK_SET,nullptr)))return false;
  const auto size=static_cast<ULONG>(stat.cbSize.QuadPart);
  std::vector<std::uint8_t> wav(44U+size);
  ULONG read=0;
  if(FAILED(pcm->Read(wav.data()+44,size,&read))||read!=size)return false;
  // Windows is little endian. PCM fmt stores the first 16 bytes of WAVEFORMATEX.
  const DWORD riff_size=36U+size,fmt_size=16U;
  std::memcpy(wav.data(),"RIFF",4);
  std::memcpy(wav.data()+4,&riff_size,4);
  std::memcpy(wav.data()+8,"WAVEfmt ",8);
  std::memcpy(wav.data()+16,&fmt_size,4);
  std::memcpy(wav.data()+20,&format,fmt_size);
  std::memcpy(wav.data()+36,"data",4);
  std::memcpy(wav.data()+40,&size,4);
  encoded_audio.swap(wav);
  return true;
 }
};

} // namespace mtb::audio
#endif
