#pragma once
#include "survival_controls.hpp"
#include <array>
#include <cstdint>
namespace mtb::input {
enum class Action:unsigned { Left,Right,Forward,Back,LookLeft,LookRight,LookUp,LookDown,Walk,Aim,Fire,Attack,Count };
class Mapping {
 std::array<unsigned,static_cast<unsigned>(Action::Count)> keys_{65,68,87,83,37,39,38,40,16,2,1,32};
public:
 bool bind(Action action,unsigned key){auto i=static_cast<unsigned>(action);if(i>=keys_.size()||key>=256)return false;keys_[i]=key;return true;}
 bool down(Action action,const std::array<bool,256>& state)const{auto i=static_cast<unsigned>(action);return i<keys_.size()&&state[keys_[i]];}
 mtb::survival::ControlInput survival(const std::array<bool,256>& state)const{
 auto d=[&](Action a){return down(a,state);};
 return {double(d(Action::Right))-double(d(Action::Left)),double(d(Action::Forward))-double(d(Action::Back)),double(d(Action::LookRight))-double(d(Action::LookLeft)),double(d(Action::LookUp))-double(d(Action::LookDown)),d(Action::Walk),d(Action::Aim),d(Action::Fire),d(Action::Attack)};
 }
};
}
