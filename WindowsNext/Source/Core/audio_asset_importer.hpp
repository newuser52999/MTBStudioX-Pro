#pragma once
#include "audio_codec_registry.hpp"
#include "wav_decoder.hpp"
#include "audio_optional_codec_decoder.hpp"
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace mtb::audio {
struct AudioAssetMetadata {
 std::string source_name;
 AudioCodec codec=AudioCodec::Unknown;
 unsigned sample_rate=0;
 unsigned channels=0;
 std::uint64_t frame_count=0;
 double duration_seconds=0.0;
 std::uint64_t content_hash=0;
};
struct ImportedAudioAsset {
 AudioAssetMetadata metadata;
 DecodedWav decoded;
};
enum class AudioImportStatus { Imported, UnsupportedFormat, InvalidData, TooLarge };
struct AudioImportResult {
 AudioImportStatus status=AudioImportStatus::InvalidData;
 ImportedAudioAsset asset;
 explicit operator bool()const{return status==AudioImportStatus::Imported;}
};
// Deterministic asset import boundary. Decoding is deliberately limited to
// codecs actually provided by the built-in decoder registry.
class AudioAssetImporter {
 static std::string extension_of(const std::string& name){
  const auto slash=name.find_last_of("/\\");
  const auto dot=name.find_last_of('.');
  if(dot==std::string::npos||(slash!=std::string::npos&&dot<slash)||dot+1>=name.size())return {};
  return name.substr(dot+1);
 }
 static std::uint64_t hash_bytes(const std::vector<std::uint8_t>& bytes){
  // FNV-1a 64-bit for stable asset identity; not a security hash.
  std::uint64_t hash=14695981039346656037ull;
  for(const auto byte:bytes){hash^=byte;hash*=1099511628211ull;}
  return hash;
 }
public:
 static AudioImportResult import_bytes(const std::string& source_name,
                                       const std::vector<std::uint8_t>& bytes,
                                       std::size_t max_samples=64u*1024u*1024u){
  AudioImportResult result;
  if(source_name.empty()||bytes.empty()){result.status=AudioImportStatus::InvalidData;return result;}
  const auto& codec=AudioCodecRegistry::detect_extension(extension_of(source_name));
  if(codec.codec==AudioCodec::Unknown||codec.availability!=CodecAvailability::Available){
   result.status=AudioImportStatus::UnsupportedFormat;return result;
  }
  const auto overhead=std::size_t(1024u*1024u);
  const auto max_bytes=max_samples>((std::numeric_limits<std::size_t>::max)()-overhead)/4u
   ?(std::numeric_limits<std::size_t>::max)():max_samples*4u+overhead;
  if(bytes.size()>max_bytes){result.status=AudioImportStatus::TooLarge;return result;}
  bool decoded=false;
  if(codec.codec==AudioCodec::WavPcm||codec.codec==AudioCodec::WavFloat32)
   decoded=decode_wav(bytes,result.asset.decoded,max_samples);
  else if(codec.codec==AudioCodec::Flac)
   decoded=decode_flac(bytes,result.asset.decoded,max_samples);
  else if(codec.codec==AudioCodec::OggVorbis)
   decoded=decode_ogg_vorbis(bytes,result.asset.decoded,max_samples);
  if(!decoded){result.status=AudioImportStatus::InvalidData;return result;}
  auto& meta=result.asset.metadata;
  meta.source_name=source_name;
  meta.codec=(codec.codec==AudioCodec::WavPcm||codec.codec==AudioCodec::WavFloat32)?(result.asset.decoded.encoding==WavSampleEncoding::Float32?AudioCodec::WavFloat32:AudioCodec::WavPcm):codec.codec;
  meta.sample_rate=result.asset.decoded.format.sample_rate;
  meta.channels=result.asset.decoded.format.channels;
  meta.frame_count=result.asset.decoded.samples.size()/meta.channels;
  meta.duration_seconds=static_cast<double>(meta.frame_count)/meta.sample_rate;
  meta.content_hash=hash_bytes(bytes);
  result.status=AudioImportStatus::Imported;
  return result;
 }
};
} // namespace mtb::audio
