#pragma once
#include "fps_campaign_checkpoint_codec.hpp"
#include "../AppShell/atomic_file.hpp"

#include <filesystem>
#include <fstream>
#include <system_error>

namespace mtb::fps {

// The host chooses a trusted, project-contained save path and serializes
// writers. This helper rejects a nonregular final target and final symlinks;
// it is not a filesystem sandbox or protection against concurrent path races.
namespace checkpoint_file_detail {
[[nodiscard]] inline bool usable_target(const std::filesystem::path& path,
                                        bool must_exist) {
    if(!path.is_absolute()||path.filename().empty()||
       path.filename()=="."||path.filename()=="..")return false;
    std::error_code ec;
    const auto status=std::filesystem::symlink_status(path,ec);
    if(status.type()==std::filesystem::file_type::not_found &&
       (!ec||ec==std::errc::no_such_file_or_directory))return !must_exist;
    return !ec&&status.type()==std::filesystem::file_type::regular;
}
} // namespace checkpoint_file_detail

// Keep the platform-specific replacement policy at the call site (as the
// shared atomic helper requires). Replace must not damage the old target on
// failure, must not throw after replacement, and must replace atomically on a
// supported local filesystem. This is not a power-loss durability guarantee.
template<class Replace>
[[nodiscard]] bool save_campaign_checkpoint_file(
    const std::filesystem::path& path,const CampaignProgress& progress,
    std::uint64_t checkpoint_id,Replace replace) {
    try{
        if(!checkpoint_file_detail::usable_target(path,false))return false;
        EncodedCampaignCheckpoint data{};
        if(!encode_campaign_checkpoint(progress,checkpoint_id,data))return false;
        const auto writer=[&](const std::filesystem::path& temporary){
            std::ofstream stream(temporary,std::ios::binary|std::ios::trunc);
            if(!stream)return false;
            stream.write(reinterpret_cast<const char*>(data.bytes.data()),
                         static_cast<std::streamsize>(data.size));
            stream.flush();
            if(!stream)return false;
            stream.close();
            return static_cast<bool>(stream);
        };
        return mtb::app::save_atomically(path,writer,replace);
    }catch(...){return false;}
}

// Read at most the codec bound plus one EOF probe. Reject trailing data,
// incomplete reads, invalid schema and corruption before changing progress.
// The caller must authenticate imported/network-provided data separately.
[[nodiscard]] inline bool load_campaign_checkpoint_file(
    const std::filesystem::path& path,CampaignProgress& progress) {
    try{
        if(!checkpoint_file_detail::usable_target(path,true))return false;
        std::ifstream stream(path,std::ios::binary);
        if(!stream)return false;
        EncodedCampaignCheckpoint data{};
        stream.read(reinterpret_cast<char*>(data.bytes.data()),
                    static_cast<std::streamsize>(data.bytes.size()));
        const auto count=stream.gcount();
        if(stream.bad()||count<0)return false;
        if(count==static_cast<std::streamsize>(data.bytes.size())){
            if(stream.get()!=std::char_traits<char>::eof()||!stream.eof()||stream.bad())
                return false;
        }else if(!stream.eof())return false;
        data.size=static_cast<std::size_t>(count);
        return restore_campaign_checkpoint(data,progress);
    }catch(...){return false;}
}

} // namespace mtb::fps
