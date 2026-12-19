#pragma once
#include "fps_campaign_checkpoint_codec.hpp"
#include "fps_player_checkpoint_codec.hpp"

namespace mtb::fps {
inline constexpr std::size_t maximum_checkpoint_players=16U;
// Versioned session envelope: 8 magic, 2 mission payload size, 1 count,
// variable mission payload and fixed-size player records, 8 checksum.
inline constexpr std::size_t maximum_session_checkpoint_bytes=
    19U+maximum_campaign_checkpoint_bytes+maximum_checkpoint_players*player_checkpoint_bytes;
struct EncodedSessionCheckpoint {
    std::array<std::uint8_t,maximum_session_checkpoint_bytes> bytes{};
    std::size_t size=0;
};
struct SessionCheckpoint {
    MissionCheckpoint mission{};
    std::size_t player_count=0;
    std::array<PlayerCheckpoint,maximum_checkpoint_players> players{};
};
struct SessionPlayerState {
    PlayerCheckpointIdentity identity{};
    PlayerVitals vitals{};
    EquipmentInventory inventory{};
    PlayerCheckpointPosition position{};
};
namespace session_codec_detail {
inline constexpr std::array<std::uint8_t,8> magic{'M','T','B','F','P','S','S',1};
inline void put(EncodedSessionCheckpoint& data,std::uint64_t value,unsigned count) noexcept {
    for(unsigned i=0;i<count;++i){
        data.bytes[data.size++]=static_cast<std::uint8_t>(value&0xffU);value>>=8U;
    }
}
[[nodiscard]] inline std::uint64_t get(const EncodedSessionCheckpoint& data,
                                       std::size_t& pos,unsigned count) noexcept {
    std::uint64_t value=0;
    for(unsigned i=0;i<count;++i)value|=static_cast<std::uint64_t>(data.bytes[pos++])<<(i*8U);
    return value;
}
[[nodiscard]] inline std::uint64_t checksum(const EncodedSessionCheckpoint& data,
                                             std::size_t length) noexcept {
    std::uint64_t hash=14695981039346656037ULL;
    for(std::size_t i=0;i<length;++i){hash^=data.bytes[i];hash*=1099511628211ULL;}
    return hash;
}
[[nodiscard]] inline bool matches(const PlayerCheckpoint& p,const MissionCheckpoint& mission) noexcept {
    return p.identity.valid()&&p.mission_id==mission.mission_id&&
        p.mission_revision==mission.mission_revision&&p.checkpoint_id==mission.checkpoint_id;
}
[[nodiscard]] inline bool valid_roster(const SessionCheckpoint& state) noexcept {
    if(state.player_count==0||state.player_count>state.players.size())return false;
    for(std::size_t i=0;i<state.player_count;++i){
        if(!matches(state.players[i],state.mission))return false;
        for(std::size_t j=0;j<i;++j)
            if(state.players[i].identity.player_id==state.players[j].identity.player_id)return false;
    }
    return true;
}
} // namespace session_codec_detail

// Caller captures every player and the authoritative mission at one host
// simulation boundary. Order is preserved, but identity rather than array
// index is used when restoring. Output is unchanged on validation failure.
[[nodiscard]] inline bool encode_session_checkpoint(
    const CampaignProgress& campaign,std::uint64_t checkpoint_id,
    const std::array<PlayerCheckpoint,maximum_checkpoint_players>& players,
    std::size_t count,EncodedSessionCheckpoint& out) noexcept {
    using namespace session_codec_detail;
    const auto mission=campaign.checkpoint(checkpoint_id);
    if(!mission)return false;
    const SessionCheckpoint state{*mission,count,players};
    if(!valid_roster(state))return false;
    EncodedCampaignCheckpoint encoded_mission{};
    if(!encode_campaign_checkpoint(campaign,checkpoint_id,encoded_mission))return false;
    EncodedSessionCheckpoint next{};
    for(auto b:magic)put(next,b,1);
    put(next,encoded_mission.size,2);
    put(next,count,1);
    for(std::size_t i=0;i<encoded_mission.size;++i)put(next,encoded_mission.bytes[i],1);
    for(std::size_t i=0;i<count;++i){
        EncodedPlayerCheckpoint player{};
        if(!encode_player_checkpoint(players[i],player))return false;
        for(auto b:player.bytes)put(next,b,1);
    }
    put(next,checksum(next,next.size),8);
    out=next;
    return true;
}

// Configured mission is consulted but not modified. Inner codecs are checked
// independently and the outer checksum covers the exact session envelope.
[[nodiscard]] inline bool decode_session_checkpoint(
    const EncodedSessionCheckpoint& in,const CampaignProgress& configured,
    SessionCheckpoint& out) noexcept {
    using namespace session_codec_detail;
    constexpr auto minimum_mission=campaign_checkpoint_header_bytes+
        campaign_checkpoint_objective_bytes+campaign_checkpoint_checksum_bytes;
    if(in.size<19U+minimum_mission+player_checkpoint_bytes||in.size>in.bytes.size())return false;
    std::size_t tail=in.size-8U;
    if(get(in,tail,8)!=checksum(in,in.size-8U))return false;
    std::size_t pos=0;
    for(auto b:magic)if(get(in,pos,1)!=b)return false;
    const auto mission_length=get(in,pos,2);
    const auto count=get(in,pos,1);
    if(mission_length<minimum_mission||mission_length>maximum_campaign_checkpoint_bytes||
        count==0||count>maximum_checkpoint_players||
        in.size!=19U+mission_length+count*player_checkpoint_bytes)return false;
    EncodedCampaignCheckpoint mission{};
    mission.size=static_cast<std::size_t>(mission_length);
    for(std::size_t i=0;i<mission.size;++i)mission.bytes[i]=in.bytes[pos++];
    auto candidate=configured;
    if(!restore_campaign_checkpoint(mission,candidate))return false;
    std::size_t mission_pos=8;
    const auto id=campaign_codec_detail::read(mission,mission_pos,8);
    const auto snapshot=candidate.checkpoint(id);
    if(!snapshot)return false;
    SessionCheckpoint next{};
    next.mission=*snapshot;
    next.player_count=static_cast<std::size_t>(count);
    for(std::size_t i=0;i<next.player_count;++i){
        EncodedPlayerCheckpoint player{};
        for(auto& b:player.bytes)b=in.bytes[pos++];
        if(!decode_player_checkpoint(player,player.bytes.size(),next.players[i]))return false;
    }
    if(pos!=in.size-8U||!valid_roster(next))return false;
    out=next;
    return true;
}

// Exact roster match, including per-player rules revision. Stage all changes
// and make them visible only after every player and mission passes validation.
// Host callbacks must be side-effect free. Host owns synchronization and
// must change transport epoch on rollback; no networking/authentication here.
template<class PositionAllowed,class ItemAllowed>
[[nodiscard]] bool restore_session_checkpoint(
    const SessionCheckpoint& saved,CampaignProgress& campaign,
    std::array<SessionPlayerState,maximum_checkpoint_players>& live,std::size_t count,
    PositionAllowed position_allowed,ItemAllowed item_allowed) {
    using namespace session_codec_detail;
    if(!valid_roster(saved)||saved.player_count!=count)return false;
    auto next_campaign=campaign;
    if(!next_campaign.restore(saved.mission))return false;
    auto next=live;
    for(std::size_t i=0;i<count;++i){
        auto& player=next[i];
        if(!player.identity.valid())return false;
        for(std::size_t j=0;j<i;++j)
            if(next[j].identity.player_id==player.identity.player_id)return false;
        const PlayerCheckpoint* record=nullptr;
        for(std::size_t j=0;j<count;++j)
            if(saved.players[j].identity.player_id==player.identity.player_id)
                record=&saved.players[j];
        if(!record)return false;
        const auto id=player.identity.player_id;
        if(!restore_player_checkpoint(*record,player.identity,saved.mission,
            player.vitals,player.inventory,player.position,
            [&](const auto& p){return position_allowed(id,p);},
            [&](const auto& item){return item_allowed(id,item);}))return false;
    }
    campaign=next_campaign;live=next;return true;
}
} // namespace mtb::fps
