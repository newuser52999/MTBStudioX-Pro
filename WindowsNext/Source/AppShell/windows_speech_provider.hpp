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
#include <filesystem>
#include <fstream>
#include <iterator>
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
  wchar_t folder[MAX_PATH+1]{};
  if(!GetTempPathW(MAX_PATH+1,folder))return false;
  wchar_t file[MAX_PATH+1]{};
  if(!GetTempFileNameW(folder,L"mtv",0,file))return false;   // creates a unique empty file
  struct Remove{const wchar_t* path;~Remove(){DeleteFileW(path);}} remove{file};
  WAVEFORMATEX format{};
  format.wFormatTag=WAVE_FORMAT_PCM;format.nChannels=1;format.nSamplesPerSec=22050;format.wBitsPerSample=16;
  format.nBlockAlign=static_cast<WORD>(format.nChannels*format.wBitsPerSample/8);
  format.nAvgBytesPerSec=format.nSamplesPerSec*format.nBlockAlign;
  Ptr<ISpStream> stream;
  if(FAILED(CoCreateInstance(CLSID_SpStream,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&stream)))||
     FAILED(stream->BindToFile(file,SPFM_CREATE_ALWAYS,&SPDFID_WaveFormatEx,&format,0))||
     FAILED(voice->SetOutput(stream.Get(),TRUE)))return false;
  // SPF_IS_NOT_XML: the line is spoken as written, never parsed as markup.
  const HRESULT spoken=voice->Speak(text.c_str(),SPF_IS_NOT_XML|SPF_PURGEBEFORESPEAK,nullptr);
  voice->SetOutput(nullptr,FALSE);
  const HRESULT closed=stream->Close();
  stream.Reset();voice.Reset();
  if(FAILED(spoken)||FAILED(closed))return false;
  std::ifstream in(std::filesystem::path(file),std::ios::binary);
  if(!in)return false;
  encoded_audio.assign(std::istreambuf_iterator<char>(in),{});
  if(encoded_audio.size()<=44||encoded_audio[0]!='R'||encoded_audio[1]!='I'||encoded_audio[2]!='F'||encoded_audio[3]!='F'){
   encoded_audio.clear();return false;
  }
  return true;
 }
};

} // namespace mtb::audio
#endif
