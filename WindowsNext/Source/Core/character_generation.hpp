#pragma once
#include "character_model.hpp"
#include "character_priors.hpp"
#include <algorithm>
#include <cstdint>
#include <utility>

namespace mtb::character {
struct GenerationRequest {
 std::wstring name=L"Generated character";
 BodyType type=BodyType::Athletic;
 std::uint64_t seed=1;
 double variation=0.15;
};

namespace priors {
// Random access SplitMix64. Changing the face basis does not advance the
// body stream. Use a separate counter range for each group of controls.
constexpr std::uint64_t counter(std::uint64_t seed,std::uint32_t stream){
 auto z=seed+std::uint64_t(stream)*0x9E3779B97F4A7C15ULL;
 z=(z^(z>>30))*0xBF58476D1CE4E5B9ULL;
 z=(z^(z>>27))*0x94D049BB133111EBULL;
 return z^(z>>31);
}

constexpr int gaussian(std::uint64_t seed,std::uint32_t stream){
 const auto bits=std::uint32_t(counter(seed,stream)>>40);
 const int i=(bits>>16)&127;
 const int f=bits&65535;
 const int value=normal[i]+((normal[i+1]-normal[i])*f+32768)/65536;
 return bits&0x800000?-value:value;
}

template<std::size_t K,std::size_t N>
constexpr auto deviations(const int (&basis)[K][N],std::uint64_t seed,std::uint32_t first){
 std::array<std::int64_t,N> result{};
 for(unsigned k=0;k<K;++k){
  const auto z=gaussian(seed,first+k);
  for(unsigned i=0;i<N;++i)result[i]+=std::int64_t(z)*basis[k][i];
 }
 return result;
}
}

// Only generated shapes are projected onto the design priors. Manual
// sculpting, saved measurements and expressions are never resampled.
inline bool generate_character(const GenerationRequest& request, CharacterModel& output){
 if(!std::isfinite(request.variation)||request.variation<0||request.variation>1)return false;
 CharacterModel next;
 if(!next.set_name(request.name)||!next.apply_body_type(request.type))return false;
 const auto body=priors::deviations(priors::body,request.seed,1);
 const auto face=priors::deviations(priors::face,request.seed,257);
 static_assert(body.size()==body_count&&face.size()==face_count);
 const double scale=request.variation/1.e9;
 for(unsigned i=0;i<body_count;++i){
  const auto field=Body(i);
  const auto range=body_range(field);
  const double value=next.body(field)+body[i]*scale*(range.high-range.low);
  if(!next.set_body(field,std::clamp(value,range.low,range.high)))return false;
 }
 for(unsigned i=0;i<face_count;++i){
  const auto field=Face(i);
  if(!next.set_face(field,std::clamp(next.face(field)+face[i]*scale,0.,1.)))return false;
 }
 // Limit extreme combinations while retaining independent manual controls.
 const auto constrain=[&](Body field,Body anchor,double limit){
  const auto center=next.body(anchor);
  next.set_body(field,std::clamp(next.body(field),center-limit,center+limit));
 };
 constrain(Body::Calves,Body::Thighs,.32);
 constrain(Body::Arms,Body::Shoulders,.36);
 const double cheek=next.face(Face::Cheekbones);
 next.set_face(Face::Jawline,std::clamp(next.face(Face::Jawline),cheek-.42,cheek+.38));
 output=std::move(next);return true;
}
}
