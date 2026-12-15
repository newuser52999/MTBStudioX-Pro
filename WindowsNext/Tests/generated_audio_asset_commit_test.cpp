#include "../Source/Core/generated_audio_asset_commit.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
using namespace mtb;
static void tag(std::vector<std::uint8_t>& b,const char* s){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(s[i]));}
static void u16(std::vector<std::uint8_t>& b,unsigned v){b.push_back(static_cast<std::uint8_t>(v&255));b.push_back(static_cast<std::uint8_t>((v>>8)&255));}
static void u32(std::vector<std::uint8_t>& b,unsigned v){for(int i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>((v>>(8*i))&255));}
static std::vector<std::uint8_t> wav(){
 std::vector<std::uint8_t>b;tag(b,"RIFF");u32(b,40);tag(b,"WAVE");tag(b,"fmt ");u32(b,16);
 u16(b,1);u16(b,1);u32(b,24000);u32(b,48000);u16(b,2);u16(b,16);
 tag(b,"data");u32(b,4);u16(b,8192);u16(b,static_cast<unsigned>(static_cast<std::int16_t>(-8192)));return b;
}
int main(){
 const auto id=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
 const auto root=std::filesystem::temp_directory_path()/("mtb_audio_asset_"+id);
 std::error_code ec;if(!std::filesystem::create_directory(root,ec)||ec)return 1;
 sim_make::HybridProjectSession project;
 sim_make::ProjectSetup setup;setup.project_name="Voice test";setup.engine=sim_make::EngineId::Fighting;
 if(!project.create(setup))return 2;
 const auto bytes=wav();
 const auto first=audio::GeneratedAudioAssetCommit::commit(project,root,"Dialogue hello",bytes);
 if(!first||first.reused_existing||!project.assets().find(first.asset_id))return 3;
 const auto* record=project.assets().find(first.asset_id);
 if(!record||record->kind!=sim_make::AssetKind::Audio||record->state!=sim_make::AssetState::Imported||
    record->content_hash.empty()||!std::filesystem::is_regular_file(root/record->relative_source))return 4;
 const auto duplicate=audio::GeneratedAudioAssetCommit::commit(project,root,"Duplicate hello",bytes);
 if(!duplicate||!duplicate.reused_existing||duplicate.asset_id!=first.asset_id||
    project.assets().records().size()!=1U)return 5;
 const auto invalid=audio::GeneratedAudioAssetCommit::commit(project,root,"bad",std::vector<std::uint8_t>{1,2,3});
 if(invalid.error!=audio::AudioAssetCommitError::InvalidAudio)return 6;
 std::filesystem::remove_all(root,ec);return ec?7:0;
}