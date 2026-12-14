#pragma once
#ifdef _WIN32
#include "image_wic.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include "media_foundation_runtime.hpp"
#include <filesystem>
#include <cstdint>
#ifdef _MSC_VER
#pragma comment(lib,"mfplat.lib")
#pragma comment(lib,"mfreadwrite.lib")
#pragma comment(lib,"mfuuid.lib")
#pragma comment(lib,"ole32.lib")
#endif

namespace mtb::media {
struct VideoMetadata {
 unsigned width=0,height=0;
 std::uint64_t duration_ms=0;
};

namespace video_detail {
// RGB32 stride is in bytes. Some converters retain the source's one-byte
// luma stride after conversion. Only accept that case for an exactly packed
// output buffer. The caller still uses the original sign for orientation.
inline std::uint64_t rgb32_pitch(UINT32 width,UINT32 height,LONG stride,DWORD length){
 const auto pitch=static_cast<std::uint64_t>(stride<0?-static_cast<LONGLONG>(stride):stride);
 const auto row=std::uint64_t(width)*4;
 if(!width||!height||row>length)return 0;
 if(pitch==width&&row*height==length)return row;
 if(pitch<row||pitch*(height-1)>length-row)return 0;
 return pitch;
}
}

// Synchronous preview for one local video stream. Use on a COM-initialized
// worker thread. Keep Media Foundation running until all readers are gone.
class WindowsVideoReader {
 template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
 static constexpr DWORD stream=MF_SOURCE_READER_FIRST_VIDEO_STREAM;
 Ptr<IMFSourceReader> reader_;
 Ptr<IMFSample> current_,pending_;
 LONGLONG pending_time_=0,current_time_=0;
 bool ended_=false;
 UINT32 width_=0,height_=0;
 LONG stride_=0;
 std::uint64_t duration_ms_=0;

 bool read_format(){
  Ptr<IMFMediaType> type;
  GUID subtype{};
  if(FAILED(reader_->GetCurrentMediaType(stream,&type))||
     FAILED(type->GetGUID(MF_MT_SUBTYPE,&subtype))||subtype!=MFVideoFormat_RGB32||
     FAILED(MFGetAttributeSize(type.Get(),MF_MT_FRAME_SIZE,&width_,&height_))||
     !width_||!height_||width_>8192||height_>8192||
     std::uint64_t(width_)*height_>16777216)return false;
  UINT32 encoded=0;
  if(SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE,&encoded)))stride_=static_cast<LONG>(encoded);
  else if(FAILED(MFGetStrideForBitmapInfoHeader(subtype.Data1,width_,&stride_)))return false;
  return true;
 }
 bool copy_frame(RgbaImage& out){
  Ptr<IMFMediaBuffer> buffer;
  if(!current_||FAILED(current_->ConvertToContiguousBuffer(&buffer)))return false;
  const std::size_t row=width_*4u;
  RgbaImage frame{width_,height_,{}};
  frame.pixels.resize(row*height_);
  BYTE* data=nullptr;
  DWORD length=0;
  if(FAILED(buffer->Lock(&data,nullptr,&length)))return false;
  const auto pitch=video_detail::rgb32_pitch(width_,height_,stride_,length);
  const bool valid=data&&pitch!=0;
  if(valid){
   for(UINT32 y=0;y<height_;++y){
    auto* src=data+pitch*(stride_<0?height_-1-y:y);
    auto* dst=frame.pixels.data()+row*y;
    for(UINT32 x=0;x<width_;++x,src+=4,dst+=4){
     dst[0]=src[2];dst[1]=src[1];dst[2]=src[0];dst[3]=255;
    }
   }
  }
  buffer->Unlock();
  if(!valid)return false;
  out=std::move(frame);
  return true;
 }
public:
 WindowsVideoReader()=default;
 WindowsVideoReader(const WindowsVideoReader&)=delete;
 WindowsVideoReader& operator=(const WindowsVideoReader&)=delete;
 bool open(const std::filesystem::path& file){
  std::error_code ec;
  if(reader_||!file.is_absolute()||!std::filesystem::is_regular_file(file,ec)||!media_foundation_available())return false;
  Ptr<IMFAttributes> settings;
  Ptr<IMFMediaType> output;
  Ptr<IMFByteStream> bytes;
  if(FAILED(MFCreateAttributes(&settings,1))||
     FAILED(settings->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE))||
     FAILED(MFCreateFile(MF_ACCESSMODE_READ,MF_OPENMODE_FAIL_IF_NOT_EXIST,MF_FILEFLAGS_NONE,file.c_str(),&bytes))||
     FAILED(MFCreateSourceReaderFromByteStream(bytes.Get(),settings.Get(),&reader_))||
     FAILED(reader_->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE))||
     FAILED(reader_->SetStreamSelection(stream,TRUE))||
     FAILED(MFCreateMediaType(&output))||
     FAILED(output->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video))||
     FAILED(output->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32))||
     FAILED(reader_->SetCurrentMediaType(stream,nullptr,output.Get())))return false;
  if(!read_format())return false;
  PROPVARIANT duration{};
  if(SUCCEEDED(reader_->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,MF_PD_DURATION,&duration))
     &&duration.vt==VT_UI8){
   // The source reports 100 ns ticks. Round up to keep a partial final ms.
   const auto ticks=duration.uhVal.QuadPart;
   duration_ms_=ticks/10000+(ticks%10000!=0);
  }
  PropVariantClear(&duration);
  return true;
 }
 VideoMetadata metadata()const noexcept{
  return {width_,height_,duration_ms_};
 }
 // Timestamp of the frame returned by the last successful frame_at call.
 std::uint64_t frame_position_ms()const{
  return current_&&current_time_>0?static_cast<std::uint64_t>(current_time_)/10000:0;
 }
 // First integer millisecond outside the current sample. Use the actual
 // lookahead timestamp so variable frame rates and fractional ms are safe.
 std::uint64_t frame_end_ms()const noexcept{
  if(!current_)return 0;
  if(!pending_)return ended_?duration_ms_:0;
  if(pending_time_<=0)return 0;
  const auto ticks=static_cast<std::uint64_t>(pending_time_);
  const auto end=ticks/10000+(ticks%10000!=0);
  return duration_ms_&&end>duration_ms_?duration_ms_:end;
 }
 bool seek(std::uint64_t ms){
  if(!reader_||ms>86400000||(duration_ms_&&ms>=duration_ms_))return false;
  PROPVARIANT position{};
  position.vt=VT_I8;
  // Some source readers clip the first sample timestamp to the seek
  // position. Decode a short lead-in so frame_at can report the original
  // frame time instead of incorrectly reporting zero presentation drift.
  constexpr std::uint64_t preroll_ms=250;
  const auto start=ms>preroll_ms?ms-preroll_ms:0;
  position.hVal.QuadPart=static_cast<LONGLONG>(start)*10000;
  if(FAILED(reader_->SetCurrentPosition(GUID_NULL,position)))return false;
  current_.Reset();pending_.Reset();ended_=false;
  return true;
 }
 // The playhead advances monotonically between explicit seeks. Keep one
 // sample of lookahead so a future frame is never shown ahead of its time.
 bool frame_at(std::uint64_t ms,RgbaImage& out){
  if(!reader_||ms>86400000||(duration_ms_&&ms>=duration_ms_))return false;
  const auto target=static_cast<LONGLONG>(ms)*10000;
  for(unsigned attempts=0;attempts<512;++attempts){
   if(!pending_&&!ended_){
    DWORD flags=0;
    if(FAILED(reader_->ReadSample(stream,0,nullptr,&flags,&pending_time_,&pending_))||
       (flags&MF_SOURCE_READERF_ERROR))return false;
    if(flags&MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED){
     current_.Reset();
     if(!read_format())return false;
    }
    ended_=(flags&MF_SOURCE_READERF_ENDOFSTREAM)!=0;
    if(!pending_&&!ended_)continue;
   }
   if(!pending_||pending_time_>target)return copy_frame(out);
   current_time_=pending_time_;
   current_.Swap(pending_);pending_.Reset();
  }
  return false;
 }
};

// Called from a COM-initialized thread. Only finite clips that fit the
// timeline can be added. Leave the caller's metadata untouched on failure.
inline bool probe_timeline_video(const std::filesystem::path& file,VideoMetadata& result){
 if(!file.is_absolute()||!media_foundation_available()||FAILED(MFStartup(MF_VERSION)))return false;
 struct Runtime {~Runtime(){MFShutdown();}} runtime;
 WindowsVideoReader reader;
 if(!reader.open(file))return false;
 const auto metadata=reader.metadata();
 if(!metadata.duration_ms||metadata.duration_ms>86400000)return false;
 RgbaImage first;
 if(!reader.frame_at(0,first))return false;
 result=metadata;
 return true;
}
}
#endif
