#pragma once
#ifdef _WIN32
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>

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
                               std::uint64_t end_ms){
 using Microsoft::WRL::ComPtr;
 if(!end_ms||end_ms>86400000||!movie.is_absolute()||!staging_wav.is_absolute())return false;
 if(FAILED(MFStartup(MF_VERSION)))return false;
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
 const auto limit=(end_ms*rate+999)/1000;
 if(limit>(0xffffffffull-36)/align)return false;
 std::ofstream out(staging_wav,std::ios::binary);
 if(!out)return false;
 out.seekp(44);
 std::uint64_t written=0;
 unsigned empty=0;
 while(written<limit){
  DWORD flags=0;
  LONGLONG time=0;
  ComPtr<IMFSample> sample;
  if(FAILED(reader->ReadSample(track,0,nullptr,&flags,&time,&sample))||
     (flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)))return false;
  if(sample){
   if(time<-100000000LL||time>864000000000LL)return false;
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
    // A seek beyond the previous write creates zero-filled PCM silence.
    if(start> written)out.seekp(static_cast<std::streamoff>(44+start*align));
    const auto frames=(std::min)(limit-start,count/align-skip);
    out.write(reinterpret_cast<const char*>(bytes+skip*align),static_cast<std::streamsize>(frames*align));
    if(!out)return false;
    written=start+frames;
    empty=0;
   }
  }
  if(flags&MF_SOURCE_READERF_ENDOFSTREAM)break;
  if(++empty>1024)return false;
 }
 if(!written)return false;
 const auto size=static_cast<std::uint32_t>(written*align);
 out.seekp(0);
 auto le=[&](std::uint32_t v,unsigned n=4){for(unsigned i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));};
 out<<"RIFF";le(size+36);out<<"WAVEfmt ";le(16);le(1,2);le(channels,2);
 le(rate);le(rate*align);le(align,2);le(16,2);out<<"data";le(size);
 out.close();
 return out.good();
}
}
#endif
