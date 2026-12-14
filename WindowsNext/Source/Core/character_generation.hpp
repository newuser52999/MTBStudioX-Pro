#pragma once
#include "character_model.hpp"
#include <cstdint>
#include <utility>

namespace mtb::character {
struct GenerationRequest {
 std::wstring name=L"Generated character";
 BodyType type=BodyType::Athletic;
 std::uint32_t seed=1;
 double variation=0.15;
};
// Deterministic offline parameter generation. No mesh or external AI dependency.
// Publish only after all inputs and generated parameters have been validated.
inline bool generate_character(const GenerationRequest& request, CharacterModel& output){
 if(!std::isfinite(request.variation)||request.variation<0||request.variation>1)return false;
 CharacterModel next;
 if(!next.set_name(request.name)||!next.apply_body_type(request.type))return false;
 std::uint32_t state=request.seed;
 auto sample=[&](){state=state*1664525u+1013904223u;return double(state>>8)/16777215.0*2.0-1.0;};
 auto vary=[&](double base,double low,double high){
  const double value=base+sample()*request.variation*(high-low);
  return value<low?low:(value>high?high:value);
 };
 for(unsigned i=0;i<body_count;++i){
  const auto field=static_cast<Body>(i);const auto range=body_range(field);
  if(!next.set_body(field,vary(next.body(field),range.low,range.high)))return false;
 }
 for(unsigned i=0;i<face_count;++i){
  const auto field=static_cast<Face>(i);
  if(!next.set_face(field,vary(next.face(field),0,1)))return false;
 }
 output=std::move(next);return true;
}
}
