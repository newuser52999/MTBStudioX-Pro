#pragma once
#include "audio_service.hpp"
#ifdef _WIN32
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ksmedia.h>
#include <propsys.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propvarutil.h>
#include <wrl/client.h>
#include <string>
#include <vector>
#include <functional>
#include <cstring>
#include <algorithm>

namespace mtb::audio {
class WindowsWasapiBackend final:public AudioBackend {
 template<class T> using ComPtr=Microsoft::WRL::ComPtr<T>;
 ComPtr<IMMDeviceEnumerator> enumerator_;
 ComPtr<IMMDevice> device_;
 ComPtr<IAudioClient> client_;
 ComPtr<IAudioRenderClient> render_;
 AudioFormat format_{};
 OutputFrameClock output_clock_;
 UINT32 buffer_frames_=0;
 bool started_=false;
 std::uint64_t generation_=0;
 static std::wstring widen(const std::string& value){
  if(value.empty())return {};
  int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),(int)value.size(),nullptr,0);
  if(n<=0)return {};
  std::wstring out((std::size_t)n,L'\0');
  if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),(int)value.size(),out.data(),n)!=n)return {};
  return out;
 }
 static std::string narrow(const wchar_t* value){
  if(!value)return {};
  int n=WideCharToMultiByte(CP_UTF8,0,value,-1,nullptr,0,nullptr,nullptr);
  if(n<=1)return {};
  std::string out((std::size_t)n,'\0');
  if(WideCharToMultiByte(CP_UTF8,0,value,-1,out.data(),n,nullptr,nullptr)!=n)return {};
  out.pop_back();return out;
 }
 static DWORD channel_mask(unsigned channels){
  switch(channels){
   case 1:return SPEAKER_FRONT_CENTER;
   case 2:return SPEAKER_FRONT_LEFT|SPEAKER_FRONT_RIGHT;
   case 4:return SPEAKER_FRONT_LEFT|SPEAKER_FRONT_RIGHT|SPEAKER_BACK_LEFT|SPEAKER_BACK_RIGHT;
   case 6:return KSAUDIO_SPEAKER_5POINT1;
   case 8:return KSAUDIO_SPEAKER_7POINT1;
   default:return 0;
  }
 }
 bool ensure_enumerator(){
  if(enumerator_)return true;
  HRESULT hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,
                              __uuidof(IMMDeviceEnumerator),(void**)enumerator_.ReleaseAndGetAddressOf());
  return SUCCEEDED(hr);
 }
public:
 std::uint64_t stream_generation()const{return generation_;}
 std::function<void(const float*,std::size_t,const AudioFormat&)> on_rendered;
 std::vector<AudioDevice> enumerate_outputs()override{
  std::vector<AudioDevice> result;
  if(!ensure_enumerator())return result;
  ComPtr<IMMDeviceCollection> collection;
  if(FAILED(enumerator_->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,collection.GetAddressOf())))return result;
  ComPtr<IMMDevice> default_device;
  enumerator_->GetDefaultAudioEndpoint(eRender,eConsole,default_device.GetAddressOf());
  LPWSTR default_id=nullptr;
  if(default_device)default_device->GetId(&default_id);
  UINT count=0;collection->GetCount(&count);
  for(UINT i=0;i<count;++i){
   ComPtr<IMMDevice> dev;
   if(FAILED(collection->Item(i,dev.GetAddressOf())))continue;
   LPWSTR id=nullptr;if(FAILED(dev->GetId(&id))||!id)continue;
   AudioDevice item;item.id=narrow(id);CoTaskMemFree(id);
   item.is_default=default_id&&item.id==narrow(default_id);
   ComPtr<IPropertyStore> props;
   if(SUCCEEDED(dev->OpenPropertyStore(STGM_READ,props.GetAddressOf()))){
    PROPVARIANT name;PropVariantInit(&name);
    if(SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName,&name))&&name.vt==VT_LPWSTR)
     item.name=narrow(name.pwszVal);
    PropVariantClear(&name);
   }
   item.is_output=true;item.preferred=AudioFormat{};
   result.push_back(std::move(item));
  }
  if(default_id)CoTaskMemFree(default_id);
  return result;
 }
 bool open(const std::string& id,const AudioFormat& format)override{
  close();if(!ensure_enumerator()||!format.valid())return false;
  const auto wide=widen(id);if(wide.empty())return false;
  if(FAILED(enumerator_->GetDevice(wide.c_str(),device_.GetAddressOf())))return false;
  if(FAILED(device_->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)client_.GetAddressOf())))return false;
  WAVEFORMATEXTENSIBLE wave{};
  wave.Format.wFormatTag=WAVE_FORMAT_EXTENSIBLE;
  wave.Format.nChannels=(WORD)format.channels;
  wave.Format.nSamplesPerSec=format.sample_rate;
  wave.Format.wBitsPerSample=format.sample_format==SampleFormat::Float32?32:16;
  wave.Format.nBlockAlign=(WORD)(wave.Format.nChannels*wave.Format.wBitsPerSample/8);
  wave.Format.nAvgBytesPerSec=wave.Format.nSamplesPerSec*wave.Format.nBlockAlign;
  wave.Format.cbSize=sizeof(WAVEFORMATEXTENSIBLE)-sizeof(WAVEFORMATEX);
  wave.Samples.wValidBitsPerSample=wave.Format.wBitsPerSample;
  wave.dwChannelMask=channel_mask(format.channels);
  wave.SubFormat=format.sample_format==SampleFormat::Float32?KSDATAFORMAT_SUBTYPE_IEEE_FLOAT:KSDATAFORMAT_SUBTYPE_PCM;
  if(!wave.dwChannelMask)return false;
  const REFERENCE_TIME duration=10000000LL*format.frames_per_buffer/format.sample_rate*4;
  if(FAILED(client_->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,duration,0,&wave.Format,nullptr)))return false;
  if(FAILED(client_->GetBufferSize(&buffer_frames_)))return false;
  if(FAILED(client_->GetService(__uuidof(IAudioRenderClient),(void**)render_.GetAddressOf())))return false;
  format_=format;return true;
 }
 bool start()override{
  if(!client_||!render_)return false;
  if(FAILED(client_->Start()))return false;
  ++generation_;started_=true;return true;
 }
 void stop()noexcept override{
  if(client_&&started_)client_->Stop();
  started_=false;
 }
 // Releases every COM object, the device enumerator included, so nothing is
 // left for the destructor to release after COM has been uninitialized (that
 // crashed MTBStudioX Pro on exit). ensure_enumerator() recreates it on demand.
 void close()noexcept override{
  stop();render_.Reset();client_.Reset();device_.Reset();enumerator_.Reset();buffer_frames_=0;output_clock_={};
 }
 // Called on the playback thread, like write(). Shared-mode render padding
 // counts frames in the client format, including when WASAPI resamples it.
 bool playback_ms(std::uint64_t& ms)const{
  UINT32 pending=0;
  return started_&&SUCCEEDED(client_->GetCurrentPadding(&pending))&&
         output_clock_.position_ms(pending,format_.sample_rate,ms);
 }
 bool flush_playback(){
  if(!started_)return false;
  if(!output_clock_.submitted)return true;
  if(FAILED(client_->Stop()))return false;
  started_=false;
  if(FAILED(client_->Reset()))return false;
  output_clock_={};
  return start();
 }
 bool writable_frames(std::size_t& frames)override{
  UINT32 padding=0;
  if(!started_||FAILED(client_->GetCurrentPadding(&padding))||padding>buffer_frames_)return false;
  frames=buffer_frames_-padding;
  return true;
 }
 bool write(const float* samples,std::size_t frames)override{
  std::size_t available=0;
  if(!samples||!frames||!writable_frames(available)||frames>available)return false;
  BYTE* destination=nullptr;
  if(FAILED(render_->GetBuffer((UINT32)frames,&destination)))return false;
  const std::size_t count=frames*format_.channels;
  if(format_.sample_format==SampleFormat::Float32)std::memcpy(destination,samples,count*sizeof(float));
  else{
   auto* out=reinterpret_cast<std::int16_t*>(destination);
   for(std::size_t i=0;i<count;++i){
    const float v=std::max(-1.0f,std::min(1.0f,samples[i]));
    out[i]=(std::int16_t)(v<0?v*32768.0f:v*32767.0f);
   }
  }
  if(FAILED(render_->ReleaseBuffer((UINT32)frames,0)))return false;
  output_clock_.submitted+=frames;
  if(on_rendered)on_rendered(samples,frames,format_);
  return true;
 }
};
} // namespace mtb::audio
#endif
