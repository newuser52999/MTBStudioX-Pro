#include "../Source/Core/character_generation.hpp"
#include <cassert>
#include <limits>
#include <sstream>
int main(){
 using namespace mtb::character;
 static_assert(priors::counter(0,1)==0xe220a8397b1dcdafULL);
 static_assert(priors::counter(0,2)==0x6e789e6aa1b965f4ULL);
 GenerationRequest request;request.seed=42;request.type=BodyType::Muscular;
 CharacterModel a,b;
 assert(generate_character(request,a));assert(generate_character(request,b));
 for(unsigned i=0;i<body_count;++i)assert(a.body(static_cast<Body>(i))==b.body(static_cast<Body>(i)));
 for(unsigned i=0;i<face_count;++i)assert(a.face(static_cast<Face>(i))==b.face(static_cast<Face>(i)));
 request.seed=43;assert(generate_character(request,b));assert(a.body(Body::Height)!=b.body(Body::Height));
 request.seed=42+(1ULL<<48);
 assert(generate_character(request,b));
 assert(a.body(Body::Height)!=b.body(Body::Height));
 assert(a.face(Face::Chin)!=b.face(Face::Chin));
 request.variation=1;
 double together=0;
 for(unsigned seed=0;seed<2048;++seed){
  request.seed=seed;
  assert(generate_character(request,b));
  for(unsigned k=0;k<body_count;++k){
   const auto range=body_range(Body(k));
   assert(b.body(Body(k))>=range.low&&b.body(Body(k))<=range.high);
  }
  assert(std::abs(b.body(Body::Thighs)-b.body(Body::Calves))<=.320001);
  assert(std::abs(b.face(Face::Jawline)-b.face(Face::Cheekbones))<=.420001);
  together+=(b.face(Face::Width)-.5)*(b.face(Face::Cheekbones)-.5);
 }
 assert(together>0);
 request.variation=0;assert(generate_character(request,b));assert(b.body(Body::Height)==1.7);
 std::stringstream stream;assert(b.save(stream));CharacterModel restored;assert(CharacterModel::load(stream,restored));
 assert(restored.body_type()==BodyType::Muscular);
 request.variation=std::numeric_limits<double>::quiet_NaN();assert(!generate_character(request,b));
 assert(b.body(Body::Height)==1.7);
 request.variation=0.2;request.name=L"";assert(!generate_character(request,b));
}
