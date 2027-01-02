#pragma once
#include "fighting_roster_health.hpp"
#include "audio_gameplay_events.hpp"
namespace mtb::fighting {
// What one team's attack did on its latest tick. The window used to guess a
// hit from the opponent's health going down, which missed every finishing
// blow in a team match: the next fighter comes in at full health, so the
// knocked-out fighter never slid away.
struct HitReport {bool landed=false;bool knocked_out=false;unsigned damage=0;};
class MatchRuntime {
 RosterHealth roster_;
 GamepadDispatch dispatch_;
 std::array<MoveExecution,2> moves_;
 std::array<AttackDamage,2> damage_;
 std::array<mtb::sprites::AnimationController,2> animations_;
 mtb::audio::GameplayAudioEvents* audio_events_=nullptr;
 std::array<HitReport,2> last_{};
public:
 void set_audio_events(mtb::audio::GameplayAudioEvents* events){audio_events_=events;}
 bool reset(TeamSize size,unsigned hp=1000,bool automatic=true){
 if(!roster_.reset(size,hp,automatic))return false;
 dispatch_.reset();for(unsigned i=0;i<2;++i){moves_[i].cancel(animations_[i]);damage_[i].begin_move();damage_[i].reset_combo();}last_={};return true;
 }
 // Cleared at the start of each tick of `team`, so it never reports an old hit.
 HitReport last_hit(unsigned team)const{return team>=1&&team<=2?last_[team-1]:HitReport{};}
 bool add_move(unsigned team,Move move){return team>=1&&team<=2&&moves_[team-1].add(move);}
 bool add_command(unsigned team,CommandAction action){return team>=1&&team<=2&&dispatch_.add(team-1,std::move(action));}
 bool select_next(unsigned team,unsigned slot){return roster_.select_next(team,slot);}
 bool attacking(unsigned team)const{return team>=1&&team<=2&&moves_[team-1].active_move()!=0;}
 const RosterHealth& roster()const{return roster_;}
 // Hit reaction: stops the team's current move (no further hits from it) and
 // clears buffered commands, as on a knock-out.
 bool interrupt(unsigned team){
  if(team<1||team>2)return false;
  const auto i=team-1;dispatch_.reset_player(i);moves_[i].cancel(animations_[i]);damage_[i].begin_move();return true;
 }
 // Guard for the active fighter of a team (Health::blocking quarters damage).
 bool set_blocking(unsigned team,bool on){
  const auto* h=roster_.active_health(team);if(!h)return false;
  if(h->blocking==on)return true;
  Health v=*h;v.blocking=on;return roster_.commit_health(team,roster_.round().active(team),v);
 }
 bool tick(unsigned team,std::uint64_t frame,const mtb::input::GamepadState& input,const HitboxWorld& world,std::uint64_t attackbox,std::uint64_t opponent_hurtbox,unsigned amount){
 if(team>=1&&team<=2)last_[team-1]={};
 if(team<1||team>2||roster_.round().state()!=RoundState::Fighting||!roster_.active_health(team))return false;
 auto i=team-1;auto opponent=3-team;auto slot=roster_.round().active(opponent);
 std::uint64_t action=0;if(!dispatch_.tick(i,frame,input,action))return false;
 if(action&&moves_[i].start(action,animations_[i])){damage_[i].begin_move();if(audio_events_)audio_events_->fighting_strike();}
 if(auto h=roster_.active_health(opponent)){
 std::vector<DamageTarget> targets{{opponent_hurtbox,*h}};
 if(damage_[i].resolve(moves_[i],world,attackbox,moves_[i].damage_or(amount),targets)){
 if(audio_events_)audio_events_->fighting_damage();
 const unsigned before=h->hp;
 if(!roster_.commit_health(opponent,slot,targets[0].health))return false;
 last_[i]={true,targets[0].health.hp==0,before-targets[0].health.hp};
 if(!targets[0].health.hp){auto j=opponent-1;dispatch_.reset_player(j);moves_[j].cancel(animations_[j]);damage_[j].begin_move();damage_[j].reset_combo();}
 }
 }
 moves_[i].tick(animations_[i]);return true;
 }
};
}
