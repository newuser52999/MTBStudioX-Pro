#pragma once
#include "fps_player_checkpoint.hpp"
#include <cstring>
#include <limits>

namespace mtb::fps {

// Version 1: fixed length; 8 magic, five u64 IDs, five binary64 values,
// three u32 timers, eliminated/selection bytes, eight 26-byte slots,
// and an 8-byte FNV-1a accidental corruption checksum.
inline constexpr std::size_t player_checkpoint_bytes=318U;
struct EncodedPlayerCheckpoint {
    std::array<std::uint8_t,player_checkpoint_bytes> bytes{};
};
namespace player_codec_detail {
inline constexpr std::array<std::uint8_t,8> magic{'M','T','B','F','P','S','P',1};
static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559,
              "Player checkpoint v1 requires IEEE 754 binary64");
inline void put(EncodedPlayerCheckpoint& data,std::size_t& pos,
                std::uint64_t value,unsigned count) noexcept {
    for(unsigned i=0;i<count;++i){
        data.bytes[pos++]=static_cast<std::uint8_t>(value&0xffU);
        value>>=8U;
    }
}
[[nodiscard]] inline std::uint64_t get(const EncodedPlayerCheckpoint& data,
                                       std::size_t& pos,unsigned count) noexcept {
    std::uint64_t value=0;
    for(unsigned i=0;i<count;++i)
        value|=static_cast<std::uint64_t>(data.bytes[pos++])<<(8U*i);
    return value;
}
inline void put_double(EncodedPlayerCheckpoint& data,std::size_t& pos,double x) noexcept {
    std::uint64_t bits=0;
    std::memcpy(&bits,&x,sizeof(bits));
    put(data,pos,bits,8);
}
[[nodiscard]] inline double get_double(const EncodedPlayerCheckpoint& data,
                                       std::size_t& pos) noexcept {
    const auto bits=get(data,pos,8);
    double value=0;
    std::memcpy(&value,&bits,sizeof(value));
    return value;
}
[[nodiscard]] inline std::uint64_t checksum(const EncodedPlayerCheckpoint& data) noexcept {
    std::uint64_t hash=14695981039346656037ULL;
    for(std::size_t i=0;i<data.bytes.size()-8U;++i){
        hash^=data.bytes[i];hash*=1099511628211ULL;
    }
    return hash;
}
// Structural checks use the broadest supported rule limits. The configured
// host rules, world bounds, identity and catalog must still be checked by
// restore_player_checkpoint before applying this decoded record.
[[nodiscard]] inline bool valid(const PlayerCheckpoint& s) noexcept {
    if(!s.identity.valid()||s.mission_id==0||s.mission_revision==0||
        s.checkpoint_id==0||!s.position.valid())return false;
    VitalsRules limits{};
    limits.maximum_health=1000000.0;
    limits.maximum_shield=1000000.0;
    limits.shield_recharge_delay_ms=600000U;
    limits.respawn_delay_ms=600000U;
    limits.spawn_protection_ms=600000U;
    PlayerVitals vitals{};
    if(!vitals.configure_new_match(limits)||!vitals.restore_snapshot(s.vitals))return false;
    EquipmentInventory inventory{};
    for(std::size_t i=0;i<s.items.size();++i)
        if(s.items[i]&&!inventory.equip(i,*s.items[i]))return false;
    return s.selected?inventory.select(*s.selected):inventory.count()==0U;
}
} // namespace player_codec_detail

[[nodiscard]] inline bool encode_player_checkpoint(
    const PlayerCheckpoint& s,EncodedPlayerCheckpoint& out) noexcept {
    using namespace player_codec_detail;
    if(!valid(s))return false;
    EncodedPlayerCheckpoint next{};
    std::size_t pos=0;
    for(auto b:magic)put(next,pos,b,1);
    for(auto id:{s.identity.player_id,s.identity.rules_revision,
                 s.mission_id,s.mission_revision,s.checkpoint_id})put(next,pos,id,8);
    for(double value:{s.vitals.health,s.vitals.shield,s.position.x,s.position.y,s.position.z})
        put_double(next,pos,value);
    for(auto timer:{s.vitals.recharge_wait_ms,s.vitals.respawn_wait_ms,s.vitals.protection_ms})
        put(next,pos,timer,4);
    put(next,pos,s.vitals.eliminated?1U:0U,1);
    put(next,pos,s.selected?*s.selected:255U,1);
    for(const auto& slot:s.items){
        put(next,pos,slot?1U:0U,1);
        const auto item=slot.value_or(EquipmentItem{});
        put(next,pos,item.item_id,8);
        put(next,pos,static_cast<std::uint8_t>(item.resource),1);
        for(auto amount:{item.loaded_capacity,item.reserve_capacity,item.loaded,item.reserve})
            put(next,pos,amount,4);
    }
    put(next,pos,checksum(next),8);
    if(pos!=next.bytes.size())return false;
    out=next;
    return true;
}

// Fixed-size input with explicit length; reject malformed records before
// replacing output. This checksum does not authenticate untrusted inputs.
[[nodiscard]] inline bool decode_player_checkpoint(
    const EncodedPlayerCheckpoint& in,std::size_t length,PlayerCheckpoint& out) noexcept {
    using namespace player_codec_detail;
    if(length!=in.bytes.size())return false;
    std::size_t tail=in.bytes.size()-8U;
    if(get(in,tail,8)!=checksum(in))return false;
    std::size_t pos=0;
    for(auto b:magic)if(get(in,pos,1)!=b)return false;
    PlayerCheckpoint next{};
    next.identity.player_id=get(in,pos,8);
    next.identity.rules_revision=get(in,pos,8);
    next.mission_id=get(in,pos,8);
    next.mission_revision=get(in,pos,8);
    next.checkpoint_id=get(in,pos,8);
    next.vitals.health=get_double(in,pos);
    next.vitals.shield=get_double(in,pos);
    next.position.x=get_double(in,pos);
    next.position.y=get_double(in,pos);
    next.position.z=get_double(in,pos);
    next.vitals.recharge_wait_ms=static_cast<std::uint32_t>(get(in,pos,4));
    next.vitals.respawn_wait_ms=static_cast<std::uint32_t>(get(in,pos,4));
    next.vitals.protection_ms=static_cast<std::uint32_t>(get(in,pos,4));
    const auto eliminated=get(in,pos,1);
    const auto selected=get(in,pos,1);
    if(eliminated>1U||(selected!=255U&&selected>=next.items.size()))return false;
    next.vitals.eliminated=eliminated==1U;
    if(selected!=255U)next.selected=static_cast<std::size_t>(selected);
    for(auto& slot:next.items){
        const auto present=get(in,pos,1);
        EquipmentItem item{};
        item.item_id=get(in,pos,8);
        const auto resource=get(in,pos,1);
        item.loaded_capacity=static_cast<std::uint32_t>(get(in,pos,4));
        item.reserve_capacity=static_cast<std::uint32_t>(get(in,pos,4));
        item.loaded=static_cast<std::uint32_t>(get(in,pos,4));
        item.reserve=static_cast<std::uint32_t>(get(in,pos,4));
        if(present>1U||resource>1U)return false;
        if(present==0U){
            if(item.item_id||resource||item.loaded_capacity||item.reserve_capacity||
                item.loaded||item.reserve)return false;
        }else{
            item.resource=static_cast<ItemResource>(resource);
            slot=item;
        }
    }
    if(pos!=in.bytes.size()-8U||!valid(next))return false;
    out=next;
    return true;
}
} // namespace mtb::fps
