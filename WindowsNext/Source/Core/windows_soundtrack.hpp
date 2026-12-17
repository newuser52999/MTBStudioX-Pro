#pragma once
#ifdef _WIN32
#include "mp4_audio_timing.hpp"
#include "soundtrack_plan.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include "media_foundation_runtime.hpp"
#include <wrl/client.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>

#ifdef _MSC_VER
#pragma comment(lib,"mfplat.lib")
#pragma comment(lib,"mfreadwrite.lib")
#pragma comment(lib,"mfuuid.lib")
#pragma comment(lib,"ole32.lib")
#endif

namespace mtb::media {
// Call on a COM-initialized thread, with a private, unpublished destination.
// Keep timestamps relative to the movie, including delayed starts, discontinuities
// and negative pre-roll. Never collect the entire soundtrack in memory.
inline bool extract_soundtrack(const std::filesystem::path& movie,
                               const std::filesystem::path& staging_wav,
                               std::uint64_t end_ms,
                               const std::function<bool(double)>& progress={},
                               const std::function<void(std::uint64_t)>& check_space={}){
 using Microsoft::WRL::ComPtr;
 if(!end_ms||end_ms>86400000||!movie.is_absolute()||!staging_wav.is_absolute())return false;
 if(!mtb::media::media_foundation_available()||FAILED(MFStartup(MF_VERSION)))return false;
 struct Shutdown {~Shutdown(){MFShutdown();}} shutdown;
 constexpr DWORD track=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
 ComPtr<IMFSourceReader> reader;
 ComPtr<IMFMediaType> request,actual;
 if(FAILED(MFCreateSourceReaderFromURL(movie.c_str(),nullptr,&reader))||
    FAILED(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE))||
    FAILED(reader->SetStreamSelection(track,TRUE))||
    FAILED(MFCreateMediaType(&request))||
    FAILED(request->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio))||
    FAILED(request->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM))||
    FAILED(request->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16))||
    FAILED(reader->SetCurrentMediaType(track,nullptr,request.Get()))||
    FAILED(reader->GetCurrentMediaType(track,&actual)))return false;
 UINT32 rate=0,channels=0,bits=0,align=0;
 GUID subtype{};
 if(FAILED(actual->GetGUID(MF_MT_SUBTYPE,&subtype))||subtype!=MFAudioFormat_PCM||
    FAILED(actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate))||rate<8000||rate>192000||
    FAILED(actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&channels))||channels<1||channels>2||
    FAILED(actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits))||bits!=16||
    FAILED(actual->GetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,&align))||align!=channels*2)return false;
 const auto limit=plan_soundtrack(end_ms,rate,channels,false).frames;
 if(!limit)return false;
 std::uint64_t written=0;
 Mp4AudioTiming timing;
 const auto delay=timing.leading_silence(movie,rate);
 const auto delay_frames=(static_cast<std::uint64_t>(delay)*rate+5000000)/10000000;
 // Keep one packet of zeroes before PCM for decoders that remove AAC
 // priming despite a zero media-in edit. When unused, mark it as RIFF
 // padding instead of moving the entire recording.
 const auto plan=plan_soundtrack(end_ms,rate,channels,
    timing.samples()&&timing.samples()+delay_frames<limit+1024);
 const unsigned reserve=plan.padding;
 if(check_space)check_space(plan.bytes);
 std::ofstream out(staging_wav,std::ios::binary);
 if(!out)return false;
 out.seekp(44+reserve);
 bool eof=false;
 bool first_packet=true;
 LONGLONG adjustment=0;
 unsigned empty=0;
 while(written<limit){
  DWORD flags=0;
  LONGLONG time=0;
  ComPtr<IMFSample> sample;
  if(FAILED(reader->ReadSample(track,0,nullptr,&flags,&time,&sample))||
     (flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)))return false;
  if(sample){
   if(time<-100000000LL||time>864000000000LL)return false;
   if(first_packet){
    // An absolute timestamp already includes the edit. Only correct a
    // decoder that starts this delayed track at zero.
    if(time==0)adjustment=delay;
    first_packet=false;
   }
   time+=adjustment;
   const auto first=(time*rate+(time<0?-5000000LL:5000000LL))/10000000LL;
   if(first>=static_cast<LONGLONG>(limit))break;
   ComPtr<IMFMediaBuffer> buffer;
   BYTE* bytes=nullptr;
   DWORD count=0;
   if(FAILED(sample->ConvertToContiguousBuffer(&buffer))||
      FAILED(buffer->Lock(&bytes,nullptr,&count)))return false;
   struct Unlock {IMFMediaBuffer* b;~Unlock(){b->Unlock();}} unlock{buffer.Get()};
   if(!bytes||count%align)return false;
   const auto skip=static_cast<std::uint64_t>((std::max)(0LL,static_cast<LONGLONG>(written)-first));
   if(skip<count/align){
    const auto start=static_cast<std::uint64_t>((std::max)(first,static_cast<LONGLONG>(written)));
    if(check_space)check_space((limit-written)*align);
    // A seek beyond the previous write creates zero-filled PCM silence.
    if(start> written)out.seekp(static_cast<std::streamoff>(44+reserve+start*align));
    const auto frames=(std::min)(limit-start,count/align-skip);
    out.write(reinterpret_cast<const char*>(bytes+skip*align),static_cast<std::streamsize>(frames*align));
    if(!out)return false;
    written=start+frames;
    empty=0;
   }
  }
  // Report only after releasing the sample buffer. Stop at a packet
  // boundary so cancellation does not have to wait for the full movie.
  if(progress&&!progress(double(written)/double(limit)))return false;
  if(flags&MF_SOURCE_READERF_ENDOFSTREAM){eof=true;break;}
  if(++empty>1024)return false;
 }
 if(!written)return false;
 const bool restore=reserve&&eof&&adjustment&&written+1024==delay_frames+timing.samples();
 const auto padding=restore?0u:reserve;
 const auto frames=(std::min)(limit,written+(restore?1024u:0u));
 const auto size=static_cast<std::uint32_t>(frames*align);
 out.seekp(0);
 auto le=[&](std::uint32_t v,unsigned n=4){for(unsigned i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));};
 out<<"RIFF";le(size+36+padding);out<<"WAVEfmt ";le(16);le(1,2);le(channels,2);
 le(rate);le(rate*align);le(align,2);le(16,2);
 if(padding){out<<"JUNK";le(padding-8);out.seekp(36+padding);}
 out<<"data";le(size);
 out.close();
 if(!out)return false;
 if(restore&&frames<written+1024){
  std::error_code ec;
  std::filesystem::resize_file(staging_wav,44ull+size,ec);
  if(ec)return false;
 }
 return true;
}
}
#endif
