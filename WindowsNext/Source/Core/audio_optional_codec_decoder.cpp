#include "audio_optional_codec_decoder.hpp"
#define DR_FLAC_IMPLEMENTATION
#include "../ThirdParty/dr_flac.h"
#include "../ThirdParty/stb_vorbis.c"
#include <algorithm>
#include <limits>

namespace mtb::audio {
namespace {
bool valid_layout(unsigned channels,unsigned rate){
 return (channels==1||channels==2||channels==4||channels==6||channels==8)&&rate>=8000&&rate<=192000;
}
}
bool decode_flac(const std::vector<std::uint8_t>& bytes,DecodedWav& destination,std::size_t max_samples){
 if(bytes.empty())return false;
 unsigned channels=0,rate=0;drflac_uint64 frames=0;
 float* pcm=drflac_open_memory_and_read_pcm_frames_f32(bytes.data(),bytes.size(),&channels,&rate,&frames,nullptr);
 if(!pcm)return false;
 const bool dimensions=valid_layout(channels,rate)&&frames<=std::numeric_limits<std::size_t>::max()/channels;
 const std::size_t count=dimensions?static_cast<std::size_t>(frames)*channels:0;
 if(!dimensions||count>max_samples){drflac_free(pcm,nullptr);return false;}
 DecodedWav decoded;decoded.format.sample_rate=rate;decoded.format.channels=channels;
 decoded.format.frames_per_buffer=512;decoded.format.sample_format=SampleFormat::Float32;
 decoded.samples.assign(pcm,pcm+count);
 drflac_free(pcm,nullptr);
 for(float& sample:decoded.samples){if(!std::isfinite(sample))return false;sample=std::max(-1.0f,std::min(1.0f,sample));}
 destination=std::move(decoded);return true;
}
bool decode_ogg_vorbis(const std::vector<std::uint8_t>& bytes,DecodedWav& destination,std::size_t max_samples){
 if(bytes.empty()||bytes.size()>static_cast<std::size_t>(std::numeric_limits<int>::max()))return false;
 int error=0;
 stb_vorbis* decoder=stb_vorbis_open_memory(bytes.data(),static_cast<int>(bytes.size()),&error,nullptr);
 if(!decoder)return false;
 const auto info=stb_vorbis_get_info(decoder);
 if(!valid_layout(static_cast<unsigned>(info.channels),static_cast<unsigned>(info.sample_rate))){stb_vorbis_close(decoder);return false;}
 DecodedWav decoded;decoded.format.sample_rate=static_cast<unsigned>(info.sample_rate);
 decoded.format.channels=static_cast<unsigned>(info.channels);decoded.format.frames_per_buffer=512;
 decoded.format.sample_format=SampleFormat::Float32;
 const std::size_t chunk_frames=4096;
 std::vector<float> chunk(chunk_frames*decoded.format.channels);
 bool ok=true;
 for(;;){
  const int frames=stb_vorbis_get_samples_float_interleaved(decoder,info.channels,chunk.data(),static_cast<int>(chunk.size()));
  if(frames<0){ok=false;break;}
  if(frames==0)break;
  const auto count=static_cast<std::size_t>(frames)*decoded.format.channels;
  if(count>max_samples-decoded.samples.size()){ok=false;break;}
  decoded.samples.insert(decoded.samples.end(),chunk.begin(),chunk.begin()+count);
 }
 const int final_error=stb_vorbis_get_error(decoder);
 stb_vorbis_close(decoder);
 if(!ok||final_error!=VORBIS__no_error||decoded.samples.empty())return false;
 for(float& sample:decoded.samples){if(!std::isfinite(sample))return false;sample=std::max(-1.0f,std::min(1.0f,sample));}
 destination=std::move(decoded);return true;
}
} // namespace mtb::audio
