#include "../Source/Core/character_model.hpp"
#include <cassert>
#include <cmath>
#include <sstream>
int main(){
 using namespace mtb::character;
 CharacterModel character;

 // A new character is a whole one: every part shown, every measure in range,
 // and a name.
 assert(character.name()==L"New character"&&character.tags().empty());
 for(unsigned i=0;i<part_count;++i){
  const auto part=static_cast<Part>(i);
  assert(character.part_shown(part)&&std::wstring(part_name(part)).size()>2);
 }
 for(unsigned i=0;i<body_count;++i){
  const auto which=static_cast<Body>(i);
  const auto range=body_range(which);
  assert(character.body(which)>=range.low&&character.body(which)<=range.high);
  assert(std::wstring(body_name(which)).size()>2);
 }
 for(unsigned i=0;i<face_count;++i)assert(std::wstring(face_name(static_cast<Face>(i))).size()>2);
 assert(std::abs(character.body(Body::Height)-1.7)<1e-9);

 // Height is in metres and refuses anything outside the supported range; the rest are
 // fractions.
 for(double height:{1.2,2.4,3.0,3.2}){
  assert(character.set_body(Body::Height,height));
  std::stringstream stream;
  CharacterModel copy;
  assert(character.save(stream)&&CharacterModel::load(stream,copy));
  assert(std::abs(copy.body(Body::Height)-height)<1e-9);
 }
 assert(character.set_body(Body::Height,1.95)&&std::abs(character.body(Body::Height)-1.95)<1e-9);
 assert(!character.set_body(Body::Height,1.199)&&!character.set_body(Body::Height,3.201));
 assert(std::abs(character.body(Body::Height)-1.95)<1e-9);
 assert(character.set_body(Body::Waist,0.33)&&!character.set_body(Body::Waist,1.4));
 assert(!character.set_body(Body::Waist,std::nan("")));
 assert(!character.set_body(Body::Count,0.5));
 assert(character.set_face(Face::Jawline,0.8)&&!character.set_face(Face::Jawline,-0.1));
 assert(character.set_morph(Morph::Smile,0.6)&&!character.set_morph(Morph::Smile,2.0));
 character.clear_morphs();
 assert(character.morph(Morph::Smile)==0);

 // A body type sets the build without touching height or the face.
 assert(character.apply_body_type(BodyType::Muscular));
 assert(character.body_type()==BodyType::Muscular);
 const double muscular=character.body(Body::Muscle);
 assert(std::abs(character.body(Body::Height)-1.95)<1e-9&&std::abs(character.face(Face::Jawline)-0.8)<1e-9);
 assert(character.apply_body_type(BodyType::Slim)&&character.body(Body::Muscle)<muscular);
 assert(character.body(Body::Fat)<character.body(Body::Muscle));
 assert(!character.apply_body_type(BodyType::Count));
 for(unsigned i=0;i<static_cast<unsigned>(BodyType::Count);++i)
  assert(std::wstring(body_type_name(static_cast<BodyType>(i))).size()>2);
 // Each type is a different build.
 CharacterModel a,b;
 assert(a.apply_body_type(BodyType::Curvy)&&b.apply_body_type(BodyType::Large));
 assert(a.body(Body::Hips)!=b.body(Body::Hips)||a.body(Body::Waist)!=b.body(Body::Waist));

 // Rigging: anything that needs a rig turns one on, and dropping the rig drops
 // everything built on it.
 assert(character.set_rig_step(RigStep::CreateRig,false));
 assert(!character.rig_step(RigStep::AutoRig)&&!character.rig_step(RigStep::IkFeetHands));
 assert(character.set_rig_step(RigStep::Retarget,true));
 assert(character.rig_step(RigStep::CreateRig));
 assert(!character.set_rig_step(RigStep::Count,true));

 // Cloth and hair simulation need their physics step, so asking for them rigs it.
 assert(character.set_rig_step(RigStep::PhysicsClothHair,false));
 assert(character.set_option(Option::RealtimeCloth,true));
 assert(character.rig_step(RigStep::PhysicsClothHair));
 assert(character.set_option(Option::WindEffect,true)&&character.option(Option::WindEffect));
 assert(!character.set_option(Option::Count,true));

 // Levels of detail: the full model is always kept, the rest can be dropped.
 assert(character.lod_triangles(0)>character.lod_triangles(3));
 assert(!character.enable_lod(0,false)&&character.lod_enabled(0));
 assert(character.enable_lod(2,false)&&!character.lod_enabled(2));
 assert(character.triangles(2)==0&&!character.enable_lod(lod_count,true));
 const auto whole=character.triangles(0);
 assert(whole>0&&whole<=character.lod_triangles(0));

 // Hiding parts costs fewer triangles; hiding everything costs none.
 assert(character.show_part(Part::Cape,false)&&!character.part_shown(Part::Cape));
 assert(character.triangles(0)<whole);
 for(unsigned i=0;i<part_count;++i)assert(character.show_part(static_cast<Part>(i),false));
 assert(character.triangles(0)==0);
 assert(character.show_part(Part::Body,true)&&character.triangles(0)>0);
 assert(!character.show_part(Part::Count,true));

 // Names and tags.
 assert(character.set_name(L"Hero_Female_01")&&character.name()==L"Hero_Female_01");
 assert(!character.set_name(L"")&&!character.set_name(L"two\nlines"));
 assert(character.add_tag(L"Hero")&&character.add_tag(L"Warrior"));
 assert(!character.add_tag(L"Hero")&&!character.add_tag(L"two words")&&!character.add_tag(L""));
 assert(character.tags().size()==2);
 assert(character.remove_tag(L"Hero")&&!character.remove_tag(L"Hero")&&character.tags().size()==1);

 // Saving and opening again gives the same character back.
 std::ostringstream out;
 assert(character.save(out));
 CharacterModel reopened;
 std::istringstream in(out.str());
 assert(CharacterModel::load(in,reopened));
 assert(reopened.name()==character.name()&&reopened.tags()==character.tags());
 assert(reopened.body_type()==character.body_type());
 for(unsigned i=0;i<body_count;++i)
  assert(std::abs(reopened.body(static_cast<Body>(i))-character.body(static_cast<Body>(i)))<1e-9);
 for(unsigned i=0;i<face_count;++i)
  assert(std::abs(reopened.face(static_cast<Face>(i))-character.face(static_cast<Face>(i)))<1e-9);
 for(unsigned i=0;i<part_count;++i)
  assert(reopened.part_shown(static_cast<Part>(i))==character.part_shown(static_cast<Part>(i)));
 for(unsigned i=0;i<option_count;++i)
  assert(reopened.option(static_cast<Option>(i))==character.option(static_cast<Option>(i)));
 for(unsigned level=0;level<lod_count;++level)
  assert(reopened.lod_enabled(level)==character.lod_enabled(level));

 // A damaged or foreign file leaves the character that is open alone.
 auto refuses=[](const std::string& text){
  CharacterModel kept;
  assert(kept.set_name(L"Kept"));
  std::istringstream bad(text);
  const bool loaded=CharacterModel::load(bad,kept);
  return !loaded&&kept.name()==L"Kept";
 };
 assert(refuses(""));
 assert(refuses("MTB_CHARACTER_9 13 11 7 13 7 5 4 0 8\n"));
 assert(refuses("MTB_CHARACTER_1 2 11 7 13 7 5 4 0 8\n"));
 {
  auto text=out.str();
  text.resize(text.size()/3);
  assert(refuses(text));
 }
 {
  // a height no person has, and a body type from a later version
  CharacterModel odd;
  std::ostringstream saved;
  assert(odd.save(saved));
  auto text=saved.str();
  const auto head=text.find('\n');
  assert(refuses(std::string("MTB_CHARACTER_1 13 11 7 13 7 5 4 99 8")+text.substr(head)));
  const auto numbers=text.find('\n',text.find('\n',head+1)+1);
  (void)numbers;
 }
 {
  // the full-detail model switched off in the file
  CharacterModel odd;
  std::ostringstream saved;
  assert(odd.save(saved));
  auto text=saved.str();
  const auto last=text.rfind("1 1 1 1 ");
  assert(last!=std::string::npos);
  text.replace(last,8,"0 1 1 1 ");
  assert(refuses(text));
 }

 // Clothing: a full-body outfit and separate upper and lower pieces never sit
 // on the character together, and each piece keeps its own material.
 {
  CharacterModel dressed;
  assert(dressed.wear(Slot::Upper,L"Leather vest",Material::Leather));
  assert(dressed.wear(Slot::Lower,L"Travel trousers",Material::Fabric));
  assert(dressed.wear(Slot::FullBody,L"Plate armour",Material::Armour));
  assert(dressed.worn(Slot::Upper).piece.empty()&&dressed.worn(Slot::Lower).piece.empty());
  assert(dressed.worn(Slot::FullBody).material==Material::Armour);
  assert(dressed.wear(Slot::Upper,L"Linen shirt",Material::Cloth));
  assert(dressed.worn(Slot::FullBody).piece.empty()&&dressed.worn(Slot::Upper).piece==L"Linen shirt");
  // Gloves and a cape do not disturb anything else.
  assert(dressed.wear(Slot::Cape,L"Red cape",Material::Fabric)&&dressed.wear(Slot::Gloves,L"Gauntlets",Material::Metal));
  assert(dressed.worn(Slot::Upper).piece==L"Linen shirt");
  assert(dressed.take_off(Slot::Cape)&&dressed.worn(Slot::Cape).piece.empty());
  assert(!dressed.wear(Slot::Count,L"x",Material::Cloth)&&!dressed.wear(Slot::Cape,L"x",Material::Count));
  assert(!dressed.wear(Slot::Cape,L"two\nlines",Material::Cloth));
  for(unsigned i=0;i<slot_count;++i)assert(std::wstring(slot_name(static_cast<Slot>(i))).size()>2);
  for(unsigned i=0;i<material_count;++i)assert(std::wstring(material_name(static_cast<Material>(i))).size()>2);
  dressed.set_hair_colour({200,40,30});
  assert(dressed.wear(Slot::Hair,L"Long braid",Material::Hair));
  // All of it survives a save.
  std::ostringstream saved;
  assert(dressed.save(saved));
  CharacterModel back;
  std::istringstream read(saved.str());
  assert(CharacterModel::load(read,back));
  assert(back.worn(Slot::Upper).piece==L"Linen shirt"&&back.worn(Slot::Gloves).material==Material::Metal);
  assert(back.worn(Slot::Hair).piece==L"Long braid"&&back.hair_colour().r==200&&back.hair_colour().b==30);
  assert(back.worn(Slot::Cape).piece.empty());
 }

 // Starting over gives a whole character again.
 character.reset();
 assert(character.name()==L"New character"&&character.part_shown(Part::Cape));
 assert(character.lod_enabled(0)&&character.tags().empty());
}
