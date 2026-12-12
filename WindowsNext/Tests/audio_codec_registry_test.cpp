#include "../Source/Core/audio_codec_registry.hpp"
using namespace mtb::audio;
int main(){
 if(AudioCodecRegistry::size()!=7)return 1;
 if(!AudioCodecRegistry::supported(AudioCodec::WavPcm))return 2;
 if(!AudioCodecRegistry::supported(AudioCodec::WavFloat32))return 3;
 if(!AudioCodecRegistry::supported(AudioCodec::Flac))return 4;
 if(!AudioCodecRegistry::supported(AudioCodec::OggVorbis))return 11;
 if(!AudioCodecRegistry::supported_extension("oga"))return 12;
 if(AudioCodecRegistry::supported_extension(".WAV")==false)return 5;
 if(AudioCodecRegistry::supported_extension("wav")==false)return 6;
 if(AudioCodecRegistry::supported_extension("mp3"))return 7;
 if(AudioCodecRegistry::detect_extension("m4a").codec!=AudioCodec::Aac)return 8;
 if(AudioCodecRegistry::detect_extension("unknown").codec!=AudioCodec::Unknown)return 9;
 if(AudioCodecRegistry::descriptor(999).codec!=AudioCodec::Unknown)return 10;
 return 0;
}
