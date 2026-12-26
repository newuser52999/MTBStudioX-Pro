// Edge cases for opening a saved character: values come back exactly, and a
// file that breaks the builder's own rules (two outfits in one place, a piece
// name on several lines, rig steps without a rig, cloth physics without its
// rig step) is refused instead of loading a character the builder could never
// have made.
#include "../Source/Core/character_model.hpp"
#include <cassert>
#include <sstream>
#include <string>
#include <vector>

using namespace mtb::character;

namespace {
std::vector<std::string> lines_of(const CharacterModel& model){
 std::ostringstream out;
 assert(model.save(out));
 std::vector<std::string> lines;
 std::istringstream in(out.str());
 for(std::string line;std::getline(in,line);)lines.push_back(line);
 // header, name and tags, measures, flags, hair colour, one line per slot
 assert(lines.size()==5+slot_count);
 return lines;
}
std::string join(const std::vector<std::string>& lines){
 std::string text;
 for(const auto& line:lines)text+=line+'\n';
 return text;
}
bool loads(const std::string& text,CharacterModel& result){
 std::istringstream in(text);
 return CharacterModel::load(in,result);
}
bool refused(const std::string& text){
 CharacterModel kept;
 assert(kept.set_name(L"Kept"));
 const bool ok=loads(text,kept);
 return !ok&&kept.name()==L"Kept";
}
std::string flags_line(const std::vector<int>& parts,const std::vector<int>& rig,
                       const std::vector<int>& options,const std::vector<int>& lods){
 std::string line;
 for(const auto* group:{&parts,&rig,&options,&lods})
  for(int value:*group)line+=std::to_string(value)+' ';
 return line;
}
std::string slot_line(unsigned material,const std::wstring& piece){
 std::string line=std::to_string(material)+' '+std::to_string(piece.size());
 for(auto c:piece)line+=' '+std::to_string(static_cast<std::uint32_t>(c));
 return line;
}
const std::vector<int> all_parts(part_count,1),all_lods(lod_count,1);
} // namespace

int main(){
 // Measures come back exactly, not rounded to six digits.
 {
  CharacterModel model;
  assert(model.set_body(Body::Height,1.7234567891234));
  assert(model.set_body(Body::Muscle,0.1+0.2));
  assert(model.set_face(Face::Jawline,0.123456789012345));
  assert(model.set_morph(Morph::Smile,1.0/3.0));
  std::ostringstream out;
  out.precision(3);
  assert(model.save(out));
  assert(out.precision()==3); // the caller's stream is left as it was
  CharacterModel back;
  assert(loads(out.str(),back));
  assert(back.body(Body::Height)==model.body(Body::Height));
  assert(back.body(Body::Muscle)==model.body(Body::Muscle));
  assert(back.face(Face::Jawline)==model.face(Face::Jawline));
  assert(back.morph(Morph::Smile)==model.morph(Morph::Smile));
  // Saving again gives the same bytes, so reopening and saving changes nothing.
  std::ostringstream again;
  assert(back.save(again));
  assert(again.str()==out.str());
 }

 // A fully dressed character the builder made still opens.
 CharacterModel dressed;
 assert(dressed.wear(Slot::Hair,L"Long braid",Material::Hair));
 assert(dressed.wear(Slot::FullBody,L"Plate armour",Material::Armour));
 assert(dressed.wear(Slot::Shoes,L"Boots",Material::Leather));
 assert(dressed.wear(Slot::Accessories,L"Café badge",Material::Metal));
 {
  CharacterModel back;
  assert(loads(join(lines_of(dressed)),back));
  assert(back.worn(Slot::FullBody).piece==L"Plate armour"&&back.worn(Slot::Upper).piece.empty());
  assert(back.worn(Slot::Accessories).piece==L"Café badge");
 }

 const unsigned first_slot=5;
 const auto upper=first_slot+static_cast<unsigned>(Slot::Upper);
 const auto lower=first_slot+static_cast<unsigned>(Slot::Lower);
 const auto cape=first_slot+static_cast<unsigned>(Slot::Cape);

 // A full-body outfit and an upper or lower piece in the same file.
 {
  auto lines=lines_of(dressed);
  lines[upper]=slot_line(static_cast<unsigned>(Material::Cloth),L"Shirt");
  assert(refused(join(lines)));
  lines=lines_of(dressed);
  lines[lower]=slot_line(static_cast<unsigned>(Material::Cloth),L"Trousers");
  assert(refused(join(lines)));
  // An empty upper slot next to the outfit is fine.
  lines=lines_of(dressed);
  lines[upper]=slot_line(static_cast<unsigned>(Material::Leather),L"");
  CharacterModel back;
  assert(loads(join(lines),back));
  assert(back.worn(Slot::Upper).material==Material::Leather);
 }

 // Piece names the builder refuses: control characters, or over 120 characters.
 {
  auto lines=lines_of(dressed);
  lines[cape]=slot_line(static_cast<unsigned>(Material::Fabric),L"Red\tcape");
  assert(refused(join(lines)));
  lines[cape]=slot_line(static_cast<unsigned>(Material::Fabric),L"two\nlines");
  assert(refused(join(lines)));
  lines[cape]=slot_line(static_cast<unsigned>(Material::Fabric),std::wstring(121,L'x'));
  assert(refused(join(lines)));
  lines[cape]=slot_line(static_cast<unsigned>(Material::Fabric),std::wstring(120,L'x'));
  CharacterModel back;
  assert(loads(join(lines),back)&&back.worn(Slot::Cape).piece.size()==120);
 }

 // Rig steps that need a rig, with no rig.
 {
  CharacterModel plain;
  auto lines=lines_of(plain);
  const std::vector<int> options{0,0,1,0,0};
  lines[3]=flags_line(all_parts,{0,1,0,0,0,0,0},options,all_lods);
  assert(refused(join(lines)));
  lines[3]=flags_line(all_parts,{0,0,0,0,0,0,1},options,all_lods);
  assert(refused(join(lines)));
  // No rig at all is a character the builder can make.
  lines[3]=flags_line(all_parts,{0,0,0,0,0,0,0},options,all_lods);
  CharacterModel back;
  assert(loads(join(lines),back)&&!back.rig_step(RigStep::CreateRig));
 }

 // Cloth or hair physics switched on without the cloth and hair rig step.
 {
  CharacterModel plain;
  auto lines=lines_of(plain);
  lines[3]=flags_line(all_parts,{1,1,0,1,0,0,0},{1,0,0,0,0},all_lods);
  assert(refused(join(lines)));
  lines[3]=flags_line(all_parts,{1,1,0,1,0,0,0},{0,1,0,0,0},all_lods);
  assert(refused(join(lines)));
  lines[3]=flags_line(all_parts,{1,1,0,1,1,0,0},{1,1,0,0,0},all_lods);
  CharacterModel back;
  assert(loads(join(lines),back)&&back.option(Option::HairPhysics));
 }

 // A character code that is not a valid code point.
 {
  auto lines=lines_of(dressed);
  lines[cape]="2 1 1114112";
  assert(refused(join(lines)));
  lines[cape]="2 1 55296"; // a lone surrogate is never a character on its own
  assert(refused(join(lines)));
  lines[cape]="2 1 56832";
  assert(refused(join(lines)));
  lines[cape]="2 2 56832 55357"; // pair in the wrong order
  assert(refused(join(lines)));
  // A UTF-16 pair, as a Windows build saves a character outside the BMP.
  lines[cape]="2 2 55357 56832";
  CharacterModel back;
  assert(loads(join(lines),back)&&back.worn(Slot::Cape).piece.size()==2);
 }
 return 0;
}
