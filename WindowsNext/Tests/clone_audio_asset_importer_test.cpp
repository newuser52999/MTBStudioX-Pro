#include "../Source/Core/clone_audio_asset_importer.hpp"
#include <filesystem>
#include <fstream>
using namespace mtb::clone;
static void u16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(static_cast<std::uint8_t>(v));b.push_back(static_cast<std::uint8_t>(v>>8));}
static void u32(std::vector<std::uint8_t>& b,unsigned v){for(unsigned i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(v>>(8*i)));}
static std::vector<std::uint8_t> wav(){
 std::vector<std::uint8_t>b;for(char c:std::string("RIFF"))b.push_back(static_cast<std::uint8_t>(c));u32(b,52);
 for(char c:std::string("WAVEfmt "))b.push_back(static_cast<std::uint8_t>(c));u32(b,16);
 u16(b,1);u16(b,2);u32(b,48000);u32(b,192000);u16(b,4);u16(b,16);
 for(char c:std::string("data"))b.push_back(static_cast<std::uint8_t>(c));u32(b,16);
 for(int i=0;i<4;++i){u16(b,static_cast<unsigned>(static_cast<std::int16_t>((i+1)*8192)));u16(b,static_cast<unsigned>(static_cast<std::int16_t>(-(i+1)*8192)));}
 return b;
}
int main(){
 const auto root=std::filesystem::temp_directory_path()/"mtb_clone_audio_import_test";std::error_code ec;std::filesystem::remove_all(root,ec);
 CloneFolderLayout layout(root);std::filesystem::create_directories(layout.source_data(),ec);if(ec)return 1;
 const auto bytes=wav();{std::ofstream f(layout.source_data()/"voice.wav",std::ios::binary);f.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));if(!f)return 2;}
 {std::ofstream f(layout.source_data()/"bad.mp3",std::ios::binary);f<<"not audio";}
 mtb::sim_make::HybridProjectSession session;mtb::sim_make::ProjectSetup setup;setup.project_name="Clone audio";if(!session.create(setup))return 3;
 std::uint64_t id=0;std::vector<mtb::audio::WaveformPeak> waveform;if(!CloneAudioAssetImporter::register_audio(session,layout,"Voice","voice.wav",1024,id,&waveform,4U)||id!=1)return 4;
 if(waveform.size()!=4U||waveform[0].maximum<=0.0f||waveform[0].minimum>=0.0f||waveform[0].rms<=0.0f)return 12;
 const auto* asset=session.assets().find(id);if(!asset||asset->kind!=mtb::sim_make::AssetKind::Audio||asset->state!=mtb::sim_make::AssetState::Imported||asset->content_hash.empty())return 5;
 std::uint64_t rejected=99;if(CloneAudioAssetImporter::register_audio(session,layout,"Duplicate","voice.wav",1024,rejected)||rejected!=0)return 6;
 if(CloneAudioAssetImporter::register_audio(session,layout,"Bad","bad.mp3",1024,rejected))return 7;
 std::vector<mtb::audio::WaveformPeak> invalid_waveform(1U);if(CloneAudioAssetImporter::register_audio(session,layout,"No waveform","voice.wav",1024,rejected,&invalid_waveform,0U)||!invalid_waveform.empty())return 13;
 if(CloneAudioAssetImporter::register_audio(session,layout,"Escape","../voice.wav",1024,rejected))return 8;
 if(CloneAudioAssetImporter::register_audio(session,layout,"Too large","voice.wav",1,rejected))return 9;
 if(session.assets().records().size()!=1U)return 10;
 std::filesystem::remove_all(root,ec);return ec?11:0;
}