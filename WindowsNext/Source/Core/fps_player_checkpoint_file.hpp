#pragma once
#include "fps_player_checkpoint_codec.hpp"
#include "fps_campaign_checkpoint_file.hpp"

namespace mtb::fps {
// Same trusted-path and replacement contract as the campaign checkpoint
// file helper. This is a single-player record, not a whole-session bundle.
template<class Replace>
[[nodiscard]] bool save_player_checkpoint_file(
    const std::filesystem::path& path,const PlayerCheckpoint& state,Replace replace) {
    try{
        if(!checkpoint_file_detail::usable_target(path,false))return false;
        EncodedPlayerCheckpoint data{};
        if(!encode_player_checkpoint(state,data))return false;
        const auto writer=[&](const std::filesystem::path& temporary){
            std::ofstream stream(temporary,std::ios::binary|std::ios::trunc);
            if(!stream)return false;
            stream.write(reinterpret_cast<const char*>(data.bytes.data()),
                         static_cast<std::streamsize>(data.bytes.size()));
            stream.flush();
            if(!stream)return false;
            stream.close();
            return static_cast<bool>(stream);
        };
        return mtb::app::save_atomically(path,writer,replace);
    }catch(...){return false;}
}

// Decode into a record only; the host must still validate and restore it
// under the exact configured game rules and mission checkpoint.
[[nodiscard]] inline bool load_player_checkpoint_file(
    const std::filesystem::path& path,PlayerCheckpoint& state) {
    try{
        if(!checkpoint_file_detail::usable_target(path,true))return false;
        std::ifstream stream(path,std::ios::binary);
        if(!stream)return false;
        EncodedPlayerCheckpoint data{};
        stream.read(reinterpret_cast<char*>(data.bytes.data()),
                    static_cast<std::streamsize>(data.bytes.size()));
        if(stream.gcount()!=static_cast<std::streamsize>(data.bytes.size())||stream.bad())
            return false;
        if(stream.get()!=std::char_traits<char>::eof()||!stream.eof()||stream.bad())return false;
        return decode_player_checkpoint(data,data.bytes.size(),state);
    }catch(...){return false;}
}
} // namespace mtb::fps
