// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <span>
#include <vector>
namespace mtb::fighting::advanced {
constexpr std::size_t MaxFighters=64,MaxMoves=32,MaxEvents=16384,MaxHistory=128;
using Frame=std::uint64_t;
struct Id {std::uint32_t slot=UINT32_MAX,generation=0;friend bool operator==(Id,Id)=default;};
enum class Result:std::uint8_t {Ok,Invalid,Capacity,Overflow,Rejected,Corrupt};
enum class State:std::uint8_t {Idle,Walking,Running,Sprinting,Crouching,Jumping,Falling,Landing,Light,Heavy,Special,Ultimate,StandingBlock,CrouchingBlock,AirBlock,Parry,Dodge,Dash,Backdash,Grab,Throw,Grappled,Counter,HitStun,BlockStun,GuardBreak,Knockback,Knockdown,WallBounce,GroundBounce,Recovery,Knockout,Victory,Defeat};
enum class Mode:std::uint8_t {TwoD,TwoPointFiveD,ThreeD};
enum class Level:std::uint8_t {High,Mid,Low,Grab};
enum class EventType:std::uint8_t {Hit,Blocked,Parried,GuardBroken,Knockout,AttackStarted,AttackEnded,HitboxOn,HitboxOff,Animation,Audio,Projectile,WallBounce,GrappleStarted,GrappleTeched,GrappleReleased,GrappleInterrupted};
struct Vec3 {std::int32_t x=0,y=0,z=0;friend bool operator==(Vec3,Vec3)=default;};
struct Box {Vec3 centre{},half{500,1000,500};};
struct Input {std::int8_t x=0,z=0;std::uint16_t buttons=0;};
constexpr std::uint16_t BtnLight=1,BtnHeavy=2,BtnSpecial=4,BtnUltimate=8,BtnBlock=16,BtnParry=32,BtnDodge=64,BtnJump=128,BtnDash=256,BtnTech=512;
inline constexpr std::uint32_t SimulationHz=120;
struct InputSample {Frame tick=0;Input value{};};
struct InputBuffer {std::array<InputSample,MaxHistory>ring{};std::uint32_t count=0,head=0;Result push(Frame,Input)noexcept;InputSample recent(std::size_t)const noexcept;bool sequence(std::span<const std::int8_t>,Frame,std::uint32_t)const noexcept;};
struct Move {std::uint16_t button=0;Level level=Level::Mid;std::uint16_t startup=0,active=0,recovery=0,hitStun=0,blockStun=0,hitStop=0,cancelFrom=0,cancelTo=0;std::int32_t damage=0,staminaCost=0,meterCost=0;std::uint8_t priority=0,maxHits=1;std::uint16_t hitInterval=1;std::int32_t range=1200;bool launcher=false,projectile=false;};
// Value-copy inspection, never an internal pointer. Mutations only through World.
struct Fighter {Id id{};bool alive=false;std::uint8_t team=0;State state=State::Idle;Mode mode=Mode::TwoD;Vec3 position{},velocity{};std::int8_t facing=1;std::int32_t health=10000,maxHealth=10000,stamina=1000,maxStamina=1000,meter=0,guard=1000,maxGuard=1000,attack=100,defence=100,armour=0;std::uint16_t stateTimer=0,invuln=0,hitstop=0,combo=0,juggle=0;std::uint32_t activeMove=UINT32_MAX,moveFrame=0,comboDamage=0;bool grounded=true;};
struct Event {Frame tick=0;EventType type=EventType::Hit;Id source{},target{};std::int32_t value=0;};
// All lengths use World position units; velocity is position units per 120-Hz tick.
// Host authors the descriptor and calls begin_grapple after confirmed contact.
struct GrappleDesc {
 Vec3 local_offset{500,0,0},release_velocity{100,180,0};
 std::int32_t capture_range=1200,correction_per_substep=150,damage=100;
 std::uint16_t startup_ticks=4,controlled_ticks=8,tech_ticks=6,recovery_ticks=20;
};
struct GrappleState {
 Id attacker{},defender{};
 GrappleDesc desc{};
 std::uint16_t elapsed=0;
 std::int8_t facing=1;
 bool active=false;
};
struct Config {bool friendlyFire=false,chip=true;std::int32_t damagePercent=100,guardDamagePercent=50;std::uint16_t maxCombo=32,maxJuggle=5;std::int32_t stageX=30000,stageZ=15000;};
struct Stats {std::uint64_t ticks=0,hits=0,blocks=0,knockouts=0;};
struct CollisionProvider {void* context=nullptr;bool(*resolve)(void*,Id,Vec3,Vec3*) noexcept=nullptr;};
class World {
 public:
 explicit World(Config={}) noexcept;
 Result create(std::uint8_t,Mode,Id&)noexcept;
 Result remove(Id)noexcept;
 bool get(Id,Fighter&)const noexcept;
 Result define_move(Id,Move)noexcept;
 Result transition(Id,State,std::uint16_t=0)noexcept;
 Result submit(Id,Frame,Input)noexcept;
 Result set_position(Id,Vec3)noexcept;
 Result set_health(Id,std::int32_t)noexcept;
 // Legacy convenience path uses a large stack-local World.
 Result tick()noexcept;
 // Integration path: caller owns a distinct, reusable heap-resident World.
 // Scratch is unspecified after use; never share it across simultaneous ticks.
 Result tick_with_workspace(World& scratch)noexcept;
 Result damage(Id,Id,std::int32_t,Level=Level::Mid)noexcept;
 // A fighter can belong to only one pair. Tech is sampled from BtnTech at
 // authoritative ticks, not rendering callbacks. No physical button map implied.
 Result begin_grapple(Id attacker,Id defender,const GrappleDesc&)noexcept;
 bool grapple(Id participant,GrappleState&)const noexcept;
 std::span<const Event>events()const noexcept{return {events_.data(),eventCount_};}
 void clear_events()noexcept{eventCount_=0;}
 void set_collision_provider(CollisionProvider p)noexcept{physics_=p;}
 Stats stats()const noexcept{return stats_;}Frame frame()const noexcept{return frame_;}
 Result save(std::vector<std::uint8_t>&)const;
 Result load(std::span<const std::uint8_t>)noexcept;
 std::uint64_t checksum()const;
 static bool overlap(Box,Box)noexcept;
 static bool swept(Box,Vec3,Box)noexcept;
 private:
 struct Slot {Fighter f{};std::array<Move,MaxMoves>moves{};std::uint32_t moveCount=0;InputBuffer inputs{};std::array<Frame,MaxFighters>lastHit{};std::array<std::uint8_t,MaxFighters>hitCount{};};
 struct Strike {std::uint8_t attacker=0,target=0;std::uint32_t moveIndex=0;std::int32_t damage=0;};
 Slot* slot(Id)noexcept;const Slot*slot(Id)const noexcept;
 Result emit(EventType,Id,Id,std::int32_t)noexcept;
 Result interrupt_attack(Fighter&)noexcept;
 Result apply_hit(Slot&,Slot&,const Move&,std::int32_t)noexcept;
 GrappleState* pair(Id)noexcept;
 const GrappleState* pair(Id)const noexcept;
 Result end_grapple(GrappleState&,EventType)noexcept;
 Result step_grapples(std::array<bool,MaxFighters>&)noexcept;
 bool validate_grapples()const noexcept;
 Config cfg_{};Stats stats_{};Frame frame_=0;CollisionProvider physics_{};
 std::array<Slot,MaxFighters>slots_{};
 std::array<GrappleState,MaxFighters>grapples_{};
 std::array<Event,MaxEvents>events_{};std::size_t eventCount_=0;
};
Result convert60(Move&)noexcept;
}
