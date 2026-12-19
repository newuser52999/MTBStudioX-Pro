#pragma once
#include "fps_runtime_checkpoint_codec.hpp"
#include "fps_campaign_checkpoint_file.hpp"

namespace mtb::fps {
// Trusted project path, serialized writers, atomic compliant host replace.
// No filesystem sandbox, authentication or power-loss guarantee.
template<class Replace>
[[nodiscard]] bool save_runtime_checkpoint_file(
    const std::filesystem::path& path,const RuntimeSessionCheckpoint& saved,
    const CampaignProgress& configured,Replace replace) {
    try{
        if(!checkpoint_file_detail::usable_target(path,false))return false;
        EncodedRuntimeCheckpoint data{};
        if(!encode_runtime_checkpoint(saved,configured,data))return false;
        return mtb::app::save_atomically(path,[&](const std::filesystem::path& tmp){
            std::ofstream stream(tmp,std::ios::binary|std::ios::trunc);
            if(!stream)return false;
            stream.write(reinterpret_cast<const char*>(data.bytes.data()),
                         static_cast<std::streamsize>(data.size));
            stream.flush();
            if(!stream)return false;
            stream.close();return static_cast<bool>(stream);
        },replace);
    }catch(...){return false;}
}
// Decodes records only; runtime restore must still perform host spawn,
// catalog and camera validation against the prepared checkpoint world.
[[nodiscard]] inline bool load_runtime_checkpoint_file(
    const std::filesystem::path& path,const CampaignProgress& configured,
    RuntimeSessionCheckpoint& out) {
    try{
        if(!checkpoint_file_detail::usable_target(path,true))return false;
        std::ifstream stream(path,std::ios::binary);
        if(!stream)return false;
        EncodedRuntimeCheckpoint data{};
        stream.read(reinterpret_cast<char*>(data.bytes.data()),
                    static_cast<std::streamsize>(data.bytes.size()));
        const auto count=stream.gcount();
        if(stream.bad()||count<0)return false;
        if(count==static_cast<std::streamsize>(data.bytes.size())){
            if(stream.get()!=std::char_traits<char>::eof()||!stream.eof()||stream.bad())return false;
        }else if(!stream.eof())return false;
        data.size=static_cast<std::size_t>(count);
        return decode_runtime_checkpoint(data,configured,out);
    }catch(...){return false;}
}
} // namespace mtb::fps
