#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <limits>

namespace mtb::fps {

inline constexpr std::size_t maximum_local_players=4U;
inline constexpr std::size_t maximum_session_players=16U;

struct SessionRules {
    std::uint64_t local_device_id=0;
    std::size_t local_limit=1;
    std::size_t session_limit=1;
    bool remote_enabled=false;
    [[nodiscard]] bool valid() const noexcept {
        return local_device_id!=0 && local_limit>0 && local_limit<=maximum_local_players &&
               session_limit>=local_limit && session_limit<=maximum_session_players;
    }
};
struct Participant {
    std::uint64_t player_id=0;
    std::uint64_t device_id=0;
    std::size_t device_seat=0;
    bool connected=false;
};
enum class TwoPlayerLayout : std::uint8_t { SideBySide, Stacked };
struct ViewportRect {
    std::uint64_t player_id=0;
    std::uint32_t x=0,y=0,width=0,height=0;
};
struct LocalViewportLayout {
    std::size_t count=0;
    std::array<ViewportRect,maximum_local_players> viewports{};
};

// One roster per local view of a host-authorized session. Authentication,
// transport, device input mapping and game-world state are external.
class SplitScreenRoster final {
    SessionRules rules_{};
    std::uint64_t local_revision_=0;
    [[nodiscard]] bool local_revision_available() const noexcept {
        return local_revision_!=(std::numeric_limits<std::uint64_t>::max)();
    }
    std::array<std::optional<Participant>,maximum_session_players> players_{};

    [[nodiscard]] std::optional<std::size_t> find(std::uint64_t id) const noexcept {
        if (id==0) return std::nullopt;
        for(std::size_t i=0;i<players_.size();++i)
            if(players_[i]&&players_[i]->player_id==id)return i;
        return std::nullopt;
    }
public:
    // Explicit new-session operation; rejects invalid rules without mutation.
    [[nodiscard]] bool configure(const SessionRules& rules) noexcept {
        if(!rules.valid()||!local_revision_available())return false;
        rules_=rules;players_={};++local_revision_;return true;
    }
    [[nodiscard]] std::uint64_t local_revision() const noexcept {return local_revision_;}
    [[nodiscard]] std::size_t reserved_count() const noexcept {
        std::size_t count=0;
        for(const auto& p:players_)if(p)++count;
        return count;
    }
    [[nodiscard]] std::size_t local_reserved_count() const noexcept {
        std::size_t count=0;
        for(const auto& p:players_)if(p&&p->device_id==rules_.local_device_id)++count;
        return count;
    }
    [[nodiscard]] std::optional<Participant> player(std::uint64_t id) const noexcept {
        const auto index=find(id);
        return index?players_[*index]:std::nullopt;
    }
    // Connected local identity by seat; remote and reserved disconnected
    // participants never receive local device input.
    [[nodiscard]] std::optional<Participant> connected_local_at(
        std::size_t seat) const noexcept {
        if(!rules_.valid()||seat>=maximum_local_players)return std::nullopt;
        for(const auto& p:players_)
            if(p&&p->connected&&p->device_id==rules_.local_device_id&&
               p->device_seat==seat)return p;
        return std::nullopt;
    }
    [[nodiscard]] bool join(
        std::uint64_t id,std::uint64_t device,std::size_t seat) noexcept {
        if(!rules_.valid()||id==0||device==0||seat>=maximum_local_players||
           find(id)||reserved_count()>=rules_.session_limit)return false;
        const bool local=device==rules_.local_device_id;
        if((local&&(!local_revision_available()||local_reserved_count()>=rules_.local_limit))||
           (!local&&!rules_.remote_enabled))return false;
        for(const auto& p:players_)
            if(p&&p->device_id==device&&p->device_seat==seat)return false;
        for(auto& p:players_)if(!p){
            p=Participant{id,device,seat,true};
            if(local)++local_revision_;
            return true;
        }
        return false;
    }
    // Disconnect reserves identity/seat until explicit leave. Reconnect must
    // be authorized by the host; matching IDs alone are not authentication.
    [[nodiscard]] bool disconnect(std::uint64_t player_id) noexcept {
        const auto index=find(player_id);
        if(!index||!players_[*index]->connected)return false;
        auto& p=*players_[*index];
        const bool local=p.device_id==rules_.local_device_id;
        if(local&&!local_revision_available())return false;
        p.connected=false;
        if(local)++local_revision_;
        return true;
    }
    [[nodiscard]] bool reconnect(
        std::uint64_t player_id,std::uint64_t device,std::size_t seat) noexcept {
        const auto index=find(player_id);
        if(!index)return false;
        auto& p=*players_[*index];
        if(p.connected||p.device_id!=device||p.device_seat!=seat)return false;
        const bool local=p.device_id==rules_.local_device_id;
        if(local&&!local_revision_available())return false;
        p.connected=true;
        if(local)++local_revision_;
        return true;
    }
    [[nodiscard]] bool leave(std::uint64_t player_id) noexcept {
        const auto index=find(player_id);
        if(!index)return false;
        const bool local=players_[*index]->device_id==rules_.local_device_id;
        if(local&&!local_revision_available())return false;
        players_[*index].reset();
        if(local)++local_revision_;
        return true;
    }

    // Exact integer-pixel tiling, no overlap or unused pixels. Remote and
    // disconnected local players receive no viewport on this device. Stable
    // order is by local device seat regardless of roster insertion order.
    // Three local players use two upper panels and one full-width lower panel.
    [[nodiscard]] bool local_viewports(
        std::uint32_t width,std::uint32_t height,TwoPlayerLayout two_player,
        LocalViewportLayout& out) const noexcept {
        if(!rules_.valid()||width==0||height==0||
           (two_player!=TwoPlayerLayout::SideBySide&&two_player!=TwoPlayerLayout::Stacked))
            return false;
        LocalViewportLayout next{};
        for(std::size_t seat=0;seat<maximum_local_players;++seat)
            for(const auto& p:players_)
                if(p&&p->connected&&p->device_id==rules_.local_device_id&&p->device_seat==seat)
                    next.viewports[next.count++].player_id=p->player_id;
        const auto set=[&](std::size_t i,std::uint32_t x,std::uint32_t y,
                           std::uint32_t w,std::uint32_t h){
            auto& v=next.viewports[i];v.x=x;v.y=y;v.width=w;v.height=h;
        };
        const std::uint32_t left=width/2U,top=height/2U;
        switch(next.count) {
        case 0: break;
        case 1:set(0,0,0,width,height);break;
        case 2:
            if(two_player==TwoPlayerLayout::SideBySide){
                if(left==0)return false;
                set(0,0,0,left,height);set(1,left,0,width-left,height);
            }else{
                if(top==0)return false;
                set(0,0,0,width,top);set(1,0,top,width,height-top);
            }
            break;
        case 3:
        case 4:
            if(left==0||top==0)return false;
            set(0,0,0,left,top);set(1,left,0,width-left,top);
            if(next.count==3)set(2,0,top,width,height-top);
            else{set(2,0,top,left,height-top);set(3,left,top,width-left,height-top);}
            break;
        default:return false;
        }
        out=next;return true;
    }
};

} // namespace mtb::fps
