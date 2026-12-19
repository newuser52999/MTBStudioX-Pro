#pragma once
#include "fps_runtime_session_checkpoint.hpp"
#include <cstring>

namespace mtb::fps {
// Separate runtime envelope; existing core "MTBFPSS" v1 remains unchanged.
// 8 magic/version, 2 core byte length, 1 participant count, core bytes,
// 33 bytes per ordered view (id, rules revision, yaw, pitch, mode), checksum.
inline constexpr std::size_t runtime_checkpoint_view_bytes=33U;
inline constexpr std::size_t maximum_runtime_checkpoint_bytes=
    19U+maximum_session_checkpoint_bytes+
    runtime_checkpoint_view_bytes*maximum_checkpoint_players;
struct EncodedRuntimeCheckpoint {
    std::array<std::uint8_t,maximum_runtime_checkpoint_bytes> bytes{};
    std::size_t size=0;
};
namespace runtime_codec_detail {
inline constexpr std::array<std::uint8_t,8> magic{'M','T','B','F','P','S','R',1};
inline void put(EncodedRuntimeCheckpoint& out,std::uint64_t value,unsigned count) noexcept {
    for(unsigned i=0;i<count;++i){
        out.bytes[out.size++]=static_cast<std::uint8_t>(value&0xffU);value>>=8U;
    }
}
[[nodiscard]] inline std::uint64_t get(const EncodedRuntimeCheckpoint& in,
                                        std::size_t& pos,unsigned count) noexcept {
    std::uint64_t value=0;
    for(unsigned i=0;i<count;++i)value|=static_cast<std::uint64_t>(in.bytes[pos++])<<(8U*i);
    return value;
}
inline void put_double(EncodedRuntimeCheckpoint& out,double value) noexcept {
    std::uint64_t bits=0;
    std::memcpy(&bits,&value,sizeof(bits));put(out,bits,8);
}
[[nodiscard]] inline double get_double(const EncodedRuntimeCheckpoint& in,
                                       std::size_t& pos) noexcept {
    const auto bits=get(in,pos,8);double value=0;
    std::memcpy(&value,&bits,sizeof(value));return value;
}
[[nodiscard]] inline std::uint64_t checksum(const EncodedRuntimeCheckpoint& in,
                                              std::size_t length) noexcept {
    std::uint64_t hash=14695981039346656037ULL;
    for(std::size_t i=0;i<length;++i){hash^=in.bytes[i];hash*=1099511628211ULL;}
    return hash;
}
} // namespace runtime_codec_detail

// Rebuild the core payload from the captured mission against a configured
// mission copy, NOT current objective counters which may have advanced.
// Caller owns snapshot authenticity, synchronization and game rules.
[[nodiscard]] inline bool encode_runtime_checkpoint(
    const RuntimeSessionCheckpoint& saved,const CampaignProgress& configured,
    EncodedRuntimeCheckpoint& out) noexcept {
    using namespace runtime_codec_detail;
    if(!runtime_checkpoint_detail::valid_records(saved))return false;
    auto campaign=configured;
    if(!campaign.restore(saved.core.mission))return false;
    EncodedSessionCheckpoint core{};
    if(!encode_session_checkpoint(campaign,saved.core.mission.checkpoint_id,
         saved.core.players,saved.core.player_count,core))return false;
    EncodedRuntimeCheckpoint next{};
    for(auto b:magic)put(next,b,1);
    put(next,core.size,2);put(next,saved.core.player_count,1);
    for(std::size_t i=0;i<core.size;++i)put(next,core.bytes[i],1);
    for(std::size_t i=0;i<saved.core.player_count;++i){
        const auto& view=saved.views[i];
        put(next,view.identity.player_id,8);
        put(next,view.identity.rules_revision,8);
        put_double(next,view.yaw_degrees);put_double(next,view.pitch_degrees);
        put(next,static_cast<std::uint8_t>(view.view),1);
    }
    put(next,checksum(next,next.size),8);
    out=next;return true;
}

// Old core-only saves must be read using the existing core decoder. This
// decoder rejects them rather than inventing missing orientation.
// No publication until all lengths, checksums, core state and views validate.
[[nodiscard]] inline bool decode_runtime_checkpoint(
    const EncodedRuntimeCheckpoint& in,const CampaignProgress& configured,
    RuntimeSessionCheckpoint& out) noexcept {
    using namespace runtime_codec_detail;
    constexpr auto minimum_core=19U+campaign_checkpoint_header_bytes+
        campaign_checkpoint_objective_bytes+campaign_checkpoint_checksum_bytes+
        player_checkpoint_bytes;
    if(in.size<19U+minimum_core+runtime_checkpoint_view_bytes||in.size>in.bytes.size())return false;
    std::size_t tail=in.size-8U;
    if(get(in,tail,8)!=checksum(in,in.size-8U))return false;
    std::size_t pos=0;
    for(auto b:magic)if(get(in,pos,1)!=b)return false;
    const auto core_length=get(in,pos,2);
    const auto count=get(in,pos,1);
    if(core_length<minimum_core||core_length>maximum_session_checkpoint_bytes||
        count==0||count>maximum_checkpoint_players||
        in.size!=19U+core_length+count*runtime_checkpoint_view_bytes)return false;
    EncodedSessionCheckpoint core{};
    core.size=static_cast<std::size_t>(core_length);
    for(std::size_t i=0;i<core.size;++i)core.bytes[i]=in.bytes[pos++];
    RuntimeSessionCheckpoint next{};
    if(!decode_session_checkpoint(core,configured,next.core)||next.core.player_count!=count)
        return false;
    for(std::size_t i=0;i<next.core.player_count;++i){
        auto& view=next.views[i];
        view.identity.player_id=get(in,pos,8);
        view.identity.rules_revision=get(in,pos,8);
        view.yaw_degrees=get_double(in,pos);
        view.pitch_degrees=get_double(in,pos);
        const auto mode=get(in,pos,1);
        if(mode>1U)return false;
        view.view=static_cast<ViewMode>(mode);
    }
    if(pos!=in.size-8U||!runtime_checkpoint_detail::valid_records(next))return false;
    out=next;return true;
}
} // namespace mtb::fps
