#include "../Source/Core/character_generation.hpp"
#include <cassert>
#include <limits>
#include <sstream>
int main(){
 using namespace mtb::character;
 GenerationRequest request;request.seed=42;request.type=BodyType::Muscular;
 CharacterModel a,b;
 assert(generate_character(request,a));assert(generate_character(request,b));
 for(unsigned i=0;i<body_count;++i)assert(a.body(static_cast<Body>(i))==b.body(static_cast<Body>(i)));
 for(unsigned i=0;i<face_count;++i)assert(a.face(static_cast<Face>(i))==b.face(static_cast<Face>(i)));
 request.seed=43;assert(generate_character(request,b));assert(a.body(Body::Height)!=b.body(Body::Height));
 request.variation=0;assert(generate_character(request,b));assert(b.body(Body::Height)==1.7);
 std::stringstream stream;assert(b.save(stream));CharacterModel restored;assert(CharacterModel::load(stream,restored));
 assert(restored.body_type()==BodyType::Muscular);
 request.variation=std::numeric_limits<double>::quiet_NaN();assert(!generate_character(request,b));
 assert(b.body(Body::Height)==1.7);
 request.variation=0.2;request.name=L"";assert(!generate_character(request,b));
}
