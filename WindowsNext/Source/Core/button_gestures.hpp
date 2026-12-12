#pragma once
// Original MTBStudioX Pro in-application button gesture detection.
// Reference: Adam777Z/xbox-controller-button-remapper (MIT-0); no source copied.
#include <array>
#include <cstdint>
namespace mtb::input {
enum class ButtonGesture : unsigned { Pressed, Released, LongHold };
struct ButtonEvent {
 unsigned player=0;
 std::uint32_t button=0;
 ButtonGesture gesture=ButtonGesture::Pressed;
};
class ButtonGestures {
 struct ButtonState {
  std::uint32_t previous=0;
  std::array<std::uint64_t,32> since{};
  std::array<bool,32> long_sent{};
 };
 std::array<ButtonState,4> players_{};
 std::uint64_t threshold_ms_=500;
public:
 bool set_hold_threshold(std::uint64_t value) {
  if(value==0||value>60000)return false;
  threshold_ms_=value;return true;
 }
 std::uint64_t hold_threshold()const{return threshold_ms_;}
 void reset(unsigned player) {if(player<4)players_[player]=ButtonState{};}
 template<class Emit>
 bool update(unsigned player,std::uint32_t buttons,std::uint64_t now_ms,Emit emit) {
  if(player>=4)return false;
  auto& state=players_[player];
  for(unsigned index=0;index<32;++index) {
   const auto mask=std::uint32_t{1}<<index;
   const bool held=(buttons&mask)!=0,was=(state.previous&mask)!=0;
   if(held&&!was) {
    state.since[index]=now_ms;
    state.long_sent[index]=false;
    emit(ButtonEvent{player,mask,ButtonGesture::Pressed});
   } else if(!held&&was) {
    emit(ButtonEvent{player,mask,ButtonGesture::Released});
    state.long_sent[index]=false;
   } else if(held&&was&&!state.long_sent[index]&&now_ms>=state.since[index]&&now_ms-state.since[index]>=threshold_ms_) {
    state.long_sent[index]=true;
    emit(ButtonEvent{player,mask,ButtonGesture::LongHold});
   }
  }
  state.previous=buttons;
  return true;
 }
};
}
