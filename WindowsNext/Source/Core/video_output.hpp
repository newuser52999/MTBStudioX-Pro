#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <stdexcept>
#include <algorithm>

namespace mtb::video {
using Args=std::vector<std::wstring>;
enum class Source { Preview, Movie, Sequence };
enum class Codec { H264, HEVC, AV1 };
enum class Encoder { CPU, AMD, Nvidia, Intel };
struct Settings {
 Source source=Source::Movie;
 Codec codec=Codec::H264;
 Encoder encoder=Encoder::CPU;
 unsigned fps=60,width=0,height=0,first=0,slow=1;
 bool youtube=false,hdr=false;
 std::wstring input,audio;
};
inline bool valid_rate(unsigned fps){return fps==60||fps==120||fps==240;}
inline std::uint64_t frame_ns(std::uint64_t index,unsigned fps){
 return index/fps*1000000000ull+(index%fps)*1000000000ull/fps;
}
// Assign a captured image to the closest presentation slot. Absolute
// deadlines avoid accumulating integer rounding over long recordings.
inline std::uint64_t nearest_frame(std::uint64_t ns,unsigned fps){
 return ns/1000000000ull*fps+(ns%1000000000ull*fps+500000000ull)/1000000000ull;
}
inline std::wstring encoder_name(Codec codec,Encoder encoder){
 const wchar_t* software[]={L"libx264",L"libx265",L"libaom-av1"};
 const wchar_t* prefix[]={L"h264",L"hevc",L"av1"};
 const wchar_t* suffix[]={L"",L"_amf",L"_nvenc",L"_qsv"};
 auto i=static_cast<unsigned>(codec),j=static_cast<unsigned>(encoder);
 if(i>2||j>3)throw std::invalid_argument("encoder");
 return j?std::wstring(prefix[i])+suffix[j]:std::wstring(software[i]);
}
// Convert the selected first image into an image2 pattern. Escape literal percent signs.
inline bool sequence(Settings& s,const std::wstring& file){
 auto end=file.find_last_of(L'.');
 if(end==std::wstring::npos)return false;
 auto start=end;
 while(start&&file[start-1]>=L'0'&&file[start-1]<=L'9')--start;
 if(start==end||end-start>9)return false;
 std::wstring prefix;
 for(auto c:file.substr(0,start)){prefix+=c;if(c==L'%')prefix+=c;}
 s.first=std::stoul(file.substr(start,end-start));
 s.input=prefix+L"%0"+std::to_wstring(end-start)+L"d"+file.substr(end);
 s.source=Source::Sequence;
 return true;
}
inline Args encode(Settings s,const std::wstring& out){
 if(s.youtube){s.fps=60;s.codec=Codec::H264;s.hdr=false;}
 const bool live=s.source==Source::Preview;
 if(!valid_rate(s.fps)||out.empty()||(!live&&s.input.empty())||
    (live&&(!s.width||!s.height||s.hdr))||(s.hdr&&s.codec==Codec::H264)||
    (s.slow!=1&&s.slow!=2&&s.slow!=4)||(s.slow!=1&&s.source!=Source::Movie))
  throw std::invalid_argument("video profile");
 const auto fps=std::to_wstring(s.fps);
 Args a={L"-hide_banner",L"-loglevel",L"error",L"-nostdin",L"-n"};
 if(live)a.insert(a.end(),{L"-f",L"rawvideo",L"-pixel_format",L"rgba",L"-video_size",
  std::to_wstring(s.width)+L"x"+std::to_wstring(s.height),L"-framerate",fps,L"-i",L"pipe:0"});
 else if(s.source==Source::Sequence)
  a.insert(a.end(),{L"-framerate",fps,L"-start_number",std::to_wstring(s.first),L"-i",s.input});
 else a.insert(a.end(),{L"-i",s.input});
 if(!s.audio.empty())a.insert(a.end(),{L"-i",s.audio});
 a.insert(a.end(),{L"-map",L"0:v:0"});
 // Limit how much silence FFmpeg can queue before -shortest sees video EOF.
 // Its default 4096-sample padding blocks can leave a long AAC tail.
 const std::wstring padding=L"apad=packet_size=128";
 if(!s.audio.empty())a.insert(a.end(),{L"-map",L"1:a:0",L"-af",padding,L"-shortest"});
 else if(s.source==Source::Movie){
  a.insert(a.end(),{L"-map",L"0:a:0?"});
  if(s.slow!=1){
   const auto tempo=s.slow==2?L"atempo=0.5,":L"atempo=0.5,atempo=0.5,";
   a.insert(a.end(),{L"-af",tempo+padding,L"-shortest"});
  }
 }
 std::wstring filter=s.slow==1?L"":L"setpts="+std::to_wstring(s.slow)+L"*(PTS-STARTPTS),";
 filter+=L"fps="+fps+L",pad=ceil(iw/2)*2:ceil(ih/2)*2";
 if(s.hdr)filter+=L",setparams=color_primaries=bt2020:color_trc=smpte2084:colorspace=bt2020nc";
 a.insert(a.end(),{L"-vf",filter,L"-c:v",encoder_name(s.codec,s.encoder),
  L"-pix_fmt",s.hdr?(s.encoder==Encoder::CPU?L"yuv420p10le":L"p010le"):L"yuv420p"});
 if(s.encoder==Encoder::CPU){
  if(s.codec==Codec::AV1)
   a.insert(a.end(),{L"-cpu-used",L"8",L"-row-mt",L"1",L"-b:v",L"0",L"-crf",L"26"});
  else a.insert(a.end(),{L"-preset",live?L"ultrafast":L"fast",L"-crf",L"18"});
 }else a.insert(a.end(),{L"-b:v",s.fps==60?L"20M":s.fps==120?L"40M":L"80M"});
 if(s.hdr&&s.encoder==Encoder::CPU&&s.codec==Codec::HEVC)a.insert(a.end(),{L"-x265-params",L"colorprim=9:transfer=16:colormatrix=9"});
 if(s.hdr)a.insert(a.end(),{L"-color_primaries",L"bt2020",L"-color_trc",L"smpte2084",L"-colorspace",L"bt2020nc"});
 if(s.codec==Codec::HEVC)a.insert(a.end(),{L"-tag:v",L"hvc1"});
 a.insert(a.end(),{L"-c:a",L"aac",L"-ar",L"48000",L"-b:a",L"192k",L"-movflags",L"+faststart",L"-f",L"mp4",out});
 return a;
}
inline Args mux(const std::wstring& movie,const std::wstring& pcm,const std::wstring& out,
                std::uint64_t frames,unsigned fps){
 // With stream-copied video, -shortest can discard the final AAC packet.
 // Every supported rate divides 48 kHz exactly. Include repeated frames
 // and use the same clock for MP4 edits, even for fractional seconds.
 if(!valid_rate(fps)||!frames||frames>INT64_MAX/(48000u/fps))
  throw std::invalid_argument("recording duration");
 const auto samples=std::to_wstring(frames*(48000u/fps));
 return {L"-nostdin",L"-loglevel",L"error",L"-n",L"-i",movie,L"-f",L"f32le",L"-ar",L"48000",L"-ac",L"2",L"-i",pcm,
 L"-map",L"0:v",L"-map",L"1:a",L"-c:v",L"copy",L"-c:a",L"aac",L"-b:a",L"192k",
 L"-af",L"apad=whole_len="+samples+L",atrim=end_sample="+samples,
 L"-movie_timescale",L"48000",L"-movflags",L"+faststart",out};
}
}
