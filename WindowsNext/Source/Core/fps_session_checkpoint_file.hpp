#pragma once
#include "fps_session_checkpoint.hpp"
#include "fps_campaign_checkpoint_file.hpp"

namespace mtb::fps {
// Single file for mission and all participants. The existing trusted-path
// and host replacement contract applies; not a power-loss guarantee.
template<class Replace>
[[nodiscard]] bool save_session_checkpoint_file(
    const std::filesystem::path& path,const CampaignProgress& campaign,
    std::uint64_t id,const std::array<PlayerCheckpoint,maximum_checkpoint_players>& players,
    std::size_t count,Replace replace) {
    try{
        if(!checkpoint_file_detail::usable_target(path,false))return false;
        EncodedSessionCheckpoint data{};
        if(!encode_session_checkpoint(campaign,id,players,count,data))return false;
        return mtb::app::save_atomically(path,[&](const std::filesystem::path& tmp){
            std::ofstream stream(tmp,std::ios::binary|std::ios::trunc);
            if(!stream)return false;
            stream.write(reinterpret_cast<const char*>(data.bytes.data()),
                         static_cast<std::streamsize>(data.size));
            stream.flush();
            if(!stream)return false;
            stream.close();
            return static_cast<bool>(stream);
        },replace);
    }catch(...){return false;}
}
[[nodiscard]] inline bool load_session_checkpoint_file(
    const std::filesystem::path& path,const CampaignProgress& configured,SessionCheckpoint& state) {
    try{
        if(!checkpoint_file_detail::usable_target(path,true))return false;
        std::ifstream stream(path,std::ios::binary);
        if(!stream)return false;
        EncodedSessionCheckpoint data{};
        stream.read(reinterpret_cast<char*>(data.bytes.data()),
                    static_cast<std::streamsize>(data.bytes.size()));
        const auto count=stream.gcount();
        if(stream.bad()||count<0)return false;
        if(count==static_cast<std::streamsize>(data.bytes.size())){
            if(stream.get()!=std::char_traits<char>::eof()||!stream.eof()||stream.bad())return false;
        }else if(!stream.eof())return false;
        data.size=static_cast<std::size_t>(count);
        return decode_session_checkpoint(data,configured,state);
    }catch(...){return false;}
}
} // namespace mtb::fps
