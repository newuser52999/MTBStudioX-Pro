#include "../Source/Core/audio_asset_importer.hpp"
#include <cstdint>
#include <vector>
using namespace mtb::audio;
static void tag(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(s[i]));}
static void u16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(v&255);b.push_back((v>>8)&255);}
static void u32(std::vector<std::uint8_t>& b,unsigned v){for(int i=0;i<4;++i)b.push_back((v>>(8*i))&255);}
static std::vector<std::uint8_t> wav(){
 std::vector<std::uint8_t>b;tag(b,"RIFF");u32(b,52);tag(b,"WAVE");tag(b,"fmt ");u32(b,16);
 u16(b,1);u16(b,2);u32(b,48000);u32(b,192000);u16(b,4);u16(b,16);
 tag(b,"data");u32(b,16);
 for(int i=0;i<4;++i){u16(b,static_cast<unsigned>(static_cast<std::int16_t>((i+1)*8192)));u16(b,static_cast<unsigned>(static_cast<std::int16_t>(-(i+1)*8192)));}
 return b;
}
int main(){
 const auto bytes=wav();
 auto imported=AudioAssetImporter::import_bytes("audio/theme.WAV",bytes);
 if(!imported||imported.status!=AudioImportStatus::Imported)return 1;
 const auto& m=imported.asset.metadata;
 if(m.codec!=AudioCodec::WavPcm||m.sample_rate!=48000||m.channels!=2||m.frame_count!=4)return 2;
 if(m.duration_seconds<0.0000832||m.duration_seconds>0.0000834)return 3;
 if(!m.content_hash||m.source_name!="audio/theme.WAV")return 4;
 auto repeat=AudioAssetImporter::import_bytes("audio/theme.WAV",bytes);
 if(!repeat||repeat.asset.metadata.content_hash!=m.content_hash)return 5;
 auto unsupported=AudioAssetImporter::import_bytes("theme.flac",bytes);
 if(unsupported.status!=AudioImportStatus::InvalidData)return 6;
 if(AudioAssetImporter::import_bytes("theme.ogg",bytes).status!=AudioImportStatus::InvalidData)return 11;
 if(AudioAssetImporter::import_bytes("theme.mp3",bytes).status!=AudioImportStatus::UnsupportedFormat)return 12;
 auto bad=bytes;bad[0]='X';
 if(AudioAssetImporter::import_bytes("bad.wav",bad).status!=AudioImportStatus::InvalidData)return 7;
 if(AudioAssetImporter::import_bytes("",bytes).status!=AudioImportStatus::InvalidData)return 8;
 if(AudioAssetImporter::import_bytes("no-extension",bytes).status!=AudioImportStatus::UnsupportedFormat)return 9;
 if(AudioAssetImporter::import_bytes("oversized.wav",std::vector<std::uint8_t>(1100000,0),1).status!=AudioImportStatus::TooLarge)return 10;
 return 0;
}
