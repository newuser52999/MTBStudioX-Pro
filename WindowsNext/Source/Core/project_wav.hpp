#pragma once
#include "sim_make_asset_catalog.hpp"
#include "wav_stream_decoder.hpp"
#include <charconv>

namespace mtb::audio {
inline bool project_wav(const sim_make::AssetRecord& record){
 const auto& name=record.relative_source;
 if(record.kind!=sim_make::AssetKind::Audio||name.size()<4)return false;
 const auto* ext=name.data()+name.size()-4;
 return ext[0]=='.'&&(ext[1]=='w'||ext[1]=='W')&&(ext[2]=='a'||ext[2]=='A')&&(ext[3]=='v'||ext[3]=='V');
}

// Only a file the bounded decoder can actually play is eligible for the
// larger RIFF limit. Event banks retain their existing in-memory size cap.
inline bool project_size_ok(const sim_make::AssetRecord& record,
                            const std::filesystem::path& path,std::uintmax_t size){
 if(size<=128ull*1024*1024)return true;
 if(!project_wav(record)||size>0xffffffffull+8)return false;
 WavStreamDecoder decoder;
 return decoder.open(path)&&decoder.duration_ms()<=86400000;
}

inline bool matches_project_hash(const sim_make::AssetRecord& record,const std::string& actual){
 if(record.content_hash==actual)return true;
 // The asset browser stored FNV in decimal, the sound-event importer in hex.
 // Accept either exact spelling for WAV files, never skip byte validation.
 if(!project_wav(record)||actual.size()!=24||actual.compare(0,8,"fnv1a64:")!=0)return false;
 std::uint64_t hash=0;
 const auto parsed=std::from_chars(actual.data()+8,actual.data()+actual.size(),hash,16);
 return parsed.ec==std::errc{}&&parsed.ptr==actual.data()+actual.size()&&
        record.content_hash=="fnv1a64:"+std::to_string(hash);
}
}
