#pragma once
#include "fps_campaign_progress.hpp"

namespace mtb::fps {

// Explicit little-endian format, independent of native struct layout.
// Magic/version + four 64-bit IDs/counters + ordered/count bytes +
// 17 bytes per objective + 64-bit corruption checksum.
inline constexpr std::size_t campaign_checkpoint_header_bytes=42U;
inline constexpr std::size_t campaign_checkpoint_objective_bytes=17U;
inline constexpr std::size_t campaign_checkpoint_checksum_bytes=8U;
inline constexpr std::size_t maximum_campaign_checkpoint_bytes=
    campaign_checkpoint_header_bytes+
    maximum_mission_objectives*campaign_checkpoint_objective_bytes+
    campaign_checkpoint_checksum_bytes;

struct EncodedCampaignCheckpoint {
    std::array<std::uint8_t,maximum_campaign_checkpoint_bytes> bytes{};
    std::size_t size=0;
};

namespace campaign_codec_detail {
inline constexpr std::array<std::uint8_t,8> magic{
    'M','T','B','F','P','S','C',1};
inline void write(EncodedCampaignCheckpoint& out,std::uint64_t value,
                  unsigned count) noexcept {
    for(unsigned i=0;i<count;++i){
        out.bytes[out.size++]=static_cast<std::uint8_t>(value&0xffU);
        value>>=8U;
    }
}
[[nodiscard]] inline std::uint64_t read(const EncodedCampaignCheckpoint& in,
                                       std::size_t& pos,unsigned count) noexcept {
    std::uint64_t value=0;
    for(unsigned i=0;i<count;++i)
        value|=static_cast<std::uint64_t>(in.bytes[pos++])<<(i*8U);
    return value;
}
// FNV-1a detects accidental corruption, not malicious alterations. A trusted
// host/storage layer must separately authenticate data where necessary.
[[nodiscard]] inline std::uint64_t checksum(const EncodedCampaignCheckpoint& in,
                                             std::size_t count) noexcept {
    std::uint64_t hash=14695981039346656037ULL;
    for(std::size_t i=0;i<count;++i){
        hash^=in.bytes[i];hash*=1099511628211ULL;
    }
    return hash;
}
} // namespace campaign_codec_detail

[[nodiscard]] inline bool encode_campaign_checkpoint(
    const CampaignProgress& campaign,std::uint64_t checkpoint_id,
    EncodedCampaignCheckpoint& out) noexcept {
    const auto snapshot=campaign.checkpoint(checkpoint_id);
    if(!snapshot||snapshot->objective_count==0||
       snapshot->objective_count>maximum_mission_objectives)return false;
    EncodedCampaignCheckpoint next{};
    using namespace campaign_codec_detail;
    for(auto byte:magic)write(next,byte,1);
    write(next,snapshot->checkpoint_id,8);
    write(next,snapshot->mission_id,8);
    write(next,snapshot->mission_revision,8);
    write(next,snapshot->last_event_sequence,8);
    write(next,snapshot->ordered_required?1U:0U,1);
    write(next,snapshot->objective_count,1);
    for(std::size_t i=0;i<snapshot->objective_count;++i){
        const auto& objective=snapshot->objectives[i];
        write(next,objective.spec.objective_id,8);
        write(next,objective.spec.target_count,4);
        write(next,objective.completed_count,4);
        write(next,objective.spec.required?1U:0U,1);
    }
    write(next,checksum(next,next.size),8);
    out=next;
    return true;
}

// Restores only a trusted checkpoint to a configured mission. Rejects
// truncated, oversized, incompatible, corrupt and structurally invalid data
// without modifying campaign state. No file IO, authentication or network IO.
[[nodiscard]] inline bool restore_campaign_checkpoint(
    const EncodedCampaignCheckpoint& in,CampaignProgress& campaign) noexcept {
    using namespace campaign_codec_detail;
    if(in.size<campaign_checkpoint_header_bytes+campaign_checkpoint_objective_bytes+
               campaign_checkpoint_checksum_bytes||in.size>in.bytes.size())return false;
    std::size_t pos=0;
    for(auto expected:magic)if(read(in,pos,1)!=expected)return false;
    MissionCheckpoint snapshot{};
    snapshot.checkpoint_id=read(in,pos,8);
    snapshot.mission_id=read(in,pos,8);
    snapshot.mission_revision=read(in,pos,8);
    snapshot.last_event_sequence=read(in,pos,8);
    const auto ordered=read(in,pos,1);
    const auto count=read(in,pos,1);
    if(ordered>1U||count==0U||count>maximum_mission_objectives)return false;
    snapshot.ordered_required=ordered==1U;
    snapshot.objective_count=static_cast<std::size_t>(count);
    const auto expected_size=campaign_checkpoint_header_bytes+
        snapshot.objective_count*campaign_checkpoint_objective_bytes+
        campaign_checkpoint_checksum_bytes;
    if(in.size!=expected_size)return false;
    std::size_t checksum_pos=in.size-campaign_checkpoint_checksum_bytes;
    const auto expected_checksum=checksum(in,checksum_pos);
    if(read(in,checksum_pos,8)!=expected_checksum)return false;
    for(std::size_t i=0;i<snapshot.objective_count;++i){
        auto& objective=snapshot.objectives[i];
        objective.spec.objective_id=read(in,pos,8);
        objective.spec.target_count=static_cast<std::uint32_t>(read(in,pos,4));
        objective.completed_count=static_cast<std::uint32_t>(read(in,pos,4));
        const auto required=read(in,pos,1);
        if(required>1U)return false;
        objective.spec.required=required==1U;
    }
    return campaign.restore(snapshot);
}

} // namespace mtb::fps
