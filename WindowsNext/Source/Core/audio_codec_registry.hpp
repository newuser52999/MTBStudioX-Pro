#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

namespace mtb::audio {
enum class AudioCodec { Unknown, WavPcm, WavFloat32, Flac, OggVorbis, Mp3, Aac };
enum class CodecAvailability { Unsupported, Available };
struct AudioCodecDescriptor {
 AudioCodec codec=AudioCodec::Unknown;
 std::string_view name;
 std::string_view extensions;
 CodecAvailability availability=CodecAvailability::Unsupported;
};
// Central capability table. A codec is advertised as available only when its
// decoder is actually compiled and registered by the application build.
class AudioCodecRegistry {
 static constexpr std::array<AudioCodecDescriptor,7> codecs_{{
  {AudioCodec::Unknown,"Unknown","",CodecAvailability::Unsupported},
  {AudioCodec::WavPcm,"WAV PCM","wav",CodecAvailability::Available},
  {AudioCodec::WavFloat32,"WAV Float32","wav",CodecAvailability::Available},
  {AudioCodec::Flac,"FLAC","flac",CodecAvailability::Unsupported},
  {AudioCodec::OggVorbis,"Ogg Vorbis","ogg;oga",CodecAvailability::Unsupported},
  {AudioCodec::Mp3,"MP3","mp3",CodecAvailability::Unsupported},
  {AudioCodec::Aac,"AAC","aac;m4a;mp4",CodecAvailability::Unsupported}
 }};
 static bool extension_matches(std::string_view list,std::string_view ext){
  std::size_t start=0;
  while(start<list.size()){
   const auto end=list.find(';',start);
   const auto token=list.substr(start,end==std::string_view::npos?list.size()-start:end-start);
   if(token==ext)return true;
   if(end==std::string_view::npos)break;
   start=end+1;
  }
  return false;
 }
 static std::string normalize_extension(std::string_view input){
  std::string ext(input);
  if(!ext.empty()&&ext.front()=='.')ext.erase(ext.begin());
  std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
  return ext;
 }
public:
 static constexpr std::size_t size(){return codecs_.size();}
 static const AudioCodecDescriptor& descriptor(std::size_t index){return codecs_[index<codecs_.size()?index:0];}
 static const AudioCodecDescriptor& find(AudioCodec codec){
  for(const auto& item:codecs_)if(item.codec==codec)return item;
  return codecs_[0];
 }
 static const AudioCodecDescriptor& detect_extension(std::string_view extension){
  const auto ext=normalize_extension(extension);
  for(const auto& item:codecs_)if(extension_matches(item.extensions,ext))return item;
  return codecs_[0];
 }
 static bool supported(AudioCodec codec){return find(codec).availability==CodecAvailability::Available;}
 static bool supported_extension(std::string_view extension){return detect_extension(extension).availability==CodecAvailability::Available;}
};
} // namespace mtb::audio
