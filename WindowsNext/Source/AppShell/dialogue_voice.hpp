#pragma once
// Keeps a spoken dialogue line in the project: the WAV goes to the saved
// project's Assets folder as an audio asset (hashed the way project loading
// checks it), and the line's voice_asset_id points at it. All or nothing: a
// failed step leaves no file, no asset and no link behind. Free of
// <windows.h> so it can be tested anywhere.
#include "../Core/hybrid_project_session.hpp"
#include "../Core/utf8_path.hpp"
#include "../Core/audio_asset_importer.hpp"
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace mtb::app::dialogue_voice {

inline std::string fnv1a64_text(const std::vector<std::uint8_t>& bytes){
 std::uint64_t hash=14695981039346656037ull;
 for(const auto byte:bytes){hash^=byte;hash*=1099511628211ull;}
 char text[32]{};
 std::snprintf(text,sizeof text,"fnv1a64:%016llx",static_cast<unsigned long long>(hash));
 return text;
}

// `project_file` is the saved project (its folder holds Assets/). On success
// `asset_id` is the new audio asset; `why` says what went wrong otherwise.
inline bool keep(sim_make::HybridProjectSession& session,const std::filesystem::path& project_file,
                 std::uint64_t cue_id,const std::vector<std::uint8_t>& wav,std::uint64_t& asset_id,std::wstring& why){
 namespace fs=std::filesystem;
 asset_id=0;
 if(!session.open()){why=L"Open a project first.";return false;}
 if(project_file.empty()||!project_file.is_absolute()){why=L"Save the project first so the voice has a folder to go in.";return false;}
 const auto* cue=session.dialogue().find(cue_id);
 if(!cue){why=L"That dialogue line no longer exists.";return false;}
 const auto checked=audio::AudioAssetImporter::import_bytes("voice.wav",wav);
 if(!checked||checked.asset.metadata.channels>2){why=L"The spoken audio was not a usable WAV.";return false;}
 std::uint64_t id=1;
 while(session.assets().find(id))++id;
 const std::string relative="Assets/voice_line_"+std::to_string(cue_id)+"_"+std::to_string(id)+".wav";
 const fs::path destination=project_file.parent_path()/mtb::utf8_path(relative);
 std::error_code ec;
 if(fs::exists(destination,ec)){why=L"A voice file with that name already exists; nothing was replaced.";return false;}
 fs::create_directories(destination.parent_path(),ec);
 if(ec){why=L"The project's Assets folder could not be created.";return false;}
 struct Rollback{
  const fs::path& file;bool done=false;
  ~Rollback(){if(!done){std::error_code ignored;fs::remove(file,ignored);}}
 } rollback{destination};
 {
  std::ofstream out(destination,std::ios::binary|std::ios::trunc);
  if(!out){why=L"The voice file could not be written.";return false;}
  out.write(reinterpret_cast<const char*>(wav.data()),static_cast<std::streamsize>(wav.size()));
  out.flush();
  if(!out){why=L"The voice file could not be written.";return false;}
 }
 if(fs::file_size(destination,ec)!=wav.size()||ec){why=L"The voice file was not written completely.";return false;}
 const sim_make::AssetRecord record{id,session.setup().engine,sim_make::AssetKind::Audio,
   "Voice line "+std::to_string(cue_id),relative,fnv1a64_text(wav),sim_make::AssetState::Imported};
 if(!session.add_asset(record)){why=L"The voice could not be added to the project's assets.";return false;}
 auto linked=*cue;
 linked.voice_asset_id=id;
 if(!session.dialogue().update(linked)){
  session.assets().remove(id);
  why=L"The line could not be linked to its voice.";return false;
 }
 rollback.done=true;
 asset_id=id;
 return true;
}

} // namespace mtb::app::dialogue_voice
