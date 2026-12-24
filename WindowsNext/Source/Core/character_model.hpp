#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <limits>
#include <ostream>
#include <string>
#include <vector>
// What a character is made of: its build, its face, the shapes that move, the
// parts that are shown, how it is rigged, its levels of detail and what the
// simulation does with it. The editor and the renderer both read this; nothing
// here draws anything.
namespace mtb::character {
enum class Body : unsigned {
 Height,OverallSize,Mass,Muscle,Fat,Chest,Waist,Hips,Shoulders,Arms,Legs,Thighs,Calves,Count
};
enum class Face : unsigned {
 Width,Height,Jawline,Chin,Cheekbones,EyeSize,EyeSpacing,NoseSize,NoseLength,MouthSize,LipThickness,Count
};
enum class Morph : unsigned { Smile,Frown,BlinkLeft,BlinkRight,BrowUp,BrowDown,MouthOpen,Count };
enum class Part : unsigned {
 Body,Head,Hair,Eyebrows,Eyes,Eyelashes,MouthTeeth,Beard,ArmourChest,ArmourArms,ArmourLegs,Cape,Accessories,Count
};
enum class RigStep : unsigned { CreateRig,AutoRig,Retarget,IkFeetHands,PhysicsClothHair,Colliders,WeightPaint,Count };
enum class Option : unsigned { RealtimeCloth,HairPhysics,BodyCollision,SelfCollision,WindEffect,Count };
enum class BodyType : unsigned { Slim,Athletic,Curvy,Muscular,Large,Count };
// What the character wears, and what each piece is made of.
enum class Slot : unsigned { Hair,Upper,Lower,FullBody,Shoes,Gloves,Cape,Accessories,Count };
enum class Material : unsigned { Skin,Hair,Cloth,Fabric,Leather,Metal,Armour,Custom,Count };
inline constexpr unsigned body_count=static_cast<unsigned>(Body::Count);
inline constexpr unsigned face_count=static_cast<unsigned>(Face::Count);
inline constexpr unsigned morph_count=static_cast<unsigned>(Morph::Count);
inline constexpr unsigned part_count=static_cast<unsigned>(Part::Count);
inline constexpr unsigned rig_count=static_cast<unsigned>(RigStep::Count);
inline constexpr unsigned option_count=static_cast<unsigned>(Option::Count);
inline constexpr unsigned slot_count=static_cast<unsigned>(Slot::Count);
inline constexpr unsigned material_count=static_cast<unsigned>(Material::Count);
inline constexpr unsigned lod_count=4;

struct Range { double low=0,high=1,standard=0.5; };
// Height is in metres; every other measure is a fraction of its own range.
inline Range body_range(Body which){
 return which==Body::Height?Range{1.2,2.4,1.7}:Range{0,1,0.5};
}
inline const wchar_t* body_name(Body which){
 switch(which){
  case Body::Height:return L"Height";case Body::OverallSize:return L"Overall size";
  case Body::Mass:return L"Body mass";case Body::Muscle:return L"Muscle";
  case Body::Fat:return L"Body fat";case Body::Chest:return L"Chest";
  case Body::Waist:return L"Waist";case Body::Hips:return L"Hips";
  case Body::Shoulders:return L"Shoulder width";case Body::Arms:return L"Arm size";
  case Body::Legs:return L"Leg size";case Body::Thighs:return L"Thigh size";
  case Body::Calves:return L"Calf size";case Body::Count:break;
 }
 return L"";
}
inline const wchar_t* face_name(Face which){
 switch(which){
  case Face::Width:return L"Face width";case Face::Height:return L"Face height";
  case Face::Jawline:return L"Jawline";case Face::Chin:return L"Chin size";
  case Face::Cheekbones:return L"Cheekbones";case Face::EyeSize:return L"Eye size";
  case Face::EyeSpacing:return L"Eye spacing";case Face::NoseSize:return L"Nose size";
  case Face::NoseLength:return L"Nose length";case Face::MouthSize:return L"Mouth size";
  case Face::LipThickness:return L"Lip thickness";case Face::Count:break;
 }
 return L"";
}
inline const wchar_t* part_name(Part which){
 switch(which){
  case Part::Body:return L"Body";case Part::Head:return L"Head";case Part::Hair:return L"Hair";
  case Part::Eyebrows:return L"Eyebrows";case Part::Eyes:return L"Eyes";case Part::Eyelashes:return L"Eyelashes";
  case Part::MouthTeeth:return L"Mouth and teeth";case Part::Beard:return L"Beard";
  case Part::ArmourChest:return L"Armour (chest)";case Part::ArmourArms:return L"Armour (arms)";
  case Part::ArmourLegs:return L"Armour (legs)";case Part::Cape:return L"Cape";
  case Part::Accessories:return L"Accessories";case Part::Count:break;
 }
 return L"";
}
inline const wchar_t* slot_name(Slot slot){
 switch(slot){
  case Slot::Hair:return L"Hair";case Slot::Upper:return L"Upper body";
  case Slot::Lower:return L"Lower body";case Slot::FullBody:return L"Full body";
  case Slot::Shoes:return L"Shoes";case Slot::Gloves:return L"Gloves";
  case Slot::Cape:return L"Cape";case Slot::Accessories:return L"Accessories";
  case Slot::Count:break;
 }
 return L"";
}
inline const wchar_t* material_name(Material material){
 switch(material){
  case Material::Skin:return L"Skin";case Material::Hair:return L"Hair";
  case Material::Cloth:return L"Cloth";case Material::Fabric:return L"Fabric";
  case Material::Leather:return L"Leather";case Material::Metal:return L"Metal";
  case Material::Armour:return L"Armour";case Material::Custom:return L"Custom";
  case Material::Count:break;
 }
 return L"";
}
// What a slot is wearing: nothing, or a named piece with a material.
struct Worn { std::wstring piece; Material material=Material::Cloth; };
struct Colour { std::uint8_t r=120,g=80,b=50; };
inline const wchar_t* body_type_name(BodyType type){
 switch(type){
  case BodyType::Slim:return L"Slim";case BodyType::Athletic:return L"Athletic";
  case BodyType::Curvy:return L"Curvy";case BodyType::Muscular:return L"Muscular";
  case BodyType::Large:return L"Large";case BodyType::Count:break;
 }
 return L"";
}
// Triangles each level of detail is allowed, highest first.
inline constexpr std::array<unsigned,lod_count> lod_budget{198000,98000,48000,12000};

class CharacterModel {
 std::wstring name_=L"New character";
 std::vector<std::wstring> tags_;
 std::array<double,body_count> body_{};
 std::array<double,face_count> face_{};
 std::array<double,morph_count> morph_{};
 std::array<bool,part_count> parts_{};
 std::array<bool,rig_count> rig_{};
 std::array<bool,option_count> options_{};
 std::array<bool,lod_count> lods_{};
 std::array<Worn,slot_count> worn_{};
 Colour hair_colour_{};
 BodyType type_=BodyType::Athletic;
 static double clamp(double value,const Range& range){
  if(!std::isfinite(value))return range.standard;
  return value<range.low?range.low:(value>range.high?range.high:value);
 }
public:
 CharacterModel(){reset();}
 void reset(){
  name_=L"New character";tags_.clear();
  for(unsigned i=0;i<body_count;++i)body_[i]=body_range(static_cast<Body>(i)).standard;
  face_.fill(0.5);morph_.fill(0);parts_.fill(true);
  rig_={true,true,false,true,true,false,false};
  options_={true,true,true,false,false};
  lods_.fill(true);
  for(auto& slot:worn_)slot=Worn{};
  worn_[static_cast<unsigned>(Slot::Hair)].material=Material::Hair;
  hair_colour_=Colour{};
  type_=BodyType::Athletic;
  apply_body_type(BodyType::Athletic);
 }
 const std::wstring& name()const{return name_;}
 bool set_name(const std::wstring& name){
  if(name.empty()||name.size()>120||name.find_first_of(L"\r\n\t")!=std::wstring::npos)return false;
  name_=name;return true;
 }
 const std::vector<std::wstring>& tags()const{return tags_;}
 bool add_tag(const std::wstring& tag){
  if(tag.empty()||tag.size()>40||tag.find_first_of(L" \r\n\t")!=std::wstring::npos||tags_.size()>=16)return false;
  for(const auto& existing:tags_)if(existing==tag)return false;
  tags_.push_back(tag);return true;
 }
 bool remove_tag(const std::wstring& tag){
  for(auto it=tags_.begin();it!=tags_.end();++it)if(*it==tag){tags_.erase(it);return true;}
  return false;
 }
 double body(Body which)const{return body_[static_cast<unsigned>(which)];}
 bool set_body(Body which,double value){
  const auto index=static_cast<unsigned>(which);
  if(index>=body_count||!std::isfinite(value))return false;
  const auto range=body_range(which);
  if(value<range.low||value>range.high)return false;
  body_[index]=value;return true;
 }
 double face(Face which)const{return face_[static_cast<unsigned>(which)];}
 bool set_face(Face which,double value){
  const auto index=static_cast<unsigned>(which);
  if(index>=face_count||!std::isfinite(value)||value<0||value>1)return false;
  face_[index]=value;return true;
 }
 double morph(Morph which)const{return morph_[static_cast<unsigned>(which)];}
 bool set_morph(Morph which,double value){
  const auto index=static_cast<unsigned>(which);
  if(index>=morph_count||!std::isfinite(value)||value<0||value>1)return false;
  morph_[index]=value;return true;
 }
 void clear_morphs(){morph_.fill(0);}
 bool part_shown(Part which)const{return parts_[static_cast<unsigned>(which)];}
 bool show_part(Part which,bool shown){
  const auto index=static_cast<unsigned>(which);
  if(index>=part_count)return false;
  parts_[index]=shown;return true;
 }
 bool rig_step(RigStep step)const{return rig_[static_cast<unsigned>(step)];}
 bool set_rig_step(RigStep step,bool on){
  const auto index=static_cast<unsigned>(step);
  if(index>=rig_count)return false;
  rig_[index]=on;
  // Automatic rigging and retargeting both need a rig to work on.
  if(index!=static_cast<unsigned>(RigStep::CreateRig)&&on)rig_[static_cast<unsigned>(RigStep::CreateRig)]=true;
  if(step==RigStep::CreateRig&&!on)rig_.fill(false);
  return true;
 }
 bool option(Option which)const{return options_[static_cast<unsigned>(which)];}
 bool set_option(Option which,bool on){
  const auto index=static_cast<unsigned>(which);
  if(index>=option_count)return false;
  options_[index]=on;
  // Cloth and hair can only be simulated once their physics step is rigged.
  if(on&&(which==Option::RealtimeCloth||which==Option::HairPhysics))
   set_rig_step(RigStep::PhysicsClothHair,true);
  return true;
 }
 bool lod_enabled(unsigned level)const{return level<lod_count&&lods_[level];}
 unsigned lod_triangles(unsigned level)const{return level<lod_count?lod_budget[level]:0;}
 bool enable_lod(unsigned level,bool on){
  if(level>=lod_count)return false;
  if(level==0&&!on)return false; // the full-detail model is always kept
  lods_[level]=on;return true;
 }
 const Worn& worn(Slot slot)const{return worn_[static_cast<unsigned>(slot)];}
 // Dressing a slot. A full-body outfit replaces the upper and lower pieces, and
 // either of those takes the full-body one off, so the character is never
 // wearing two things in the same place.
 bool wear(Slot slot,const std::wstring& piece,Material material){
  const auto index=static_cast<unsigned>(slot);
  if(index>=slot_count||static_cast<unsigned>(material)>=material_count)return false;
  if(piece.size()>120||piece.find_first_of(L"\r\n\t")!=std::wstring::npos)return false;
  worn_[index]={piece,material};
  if(piece.empty())return true;
  const auto full=static_cast<unsigned>(Slot::FullBody);
  if(slot==Slot::FullBody){
   worn_[static_cast<unsigned>(Slot::Upper)].piece.clear();
   worn_[static_cast<unsigned>(Slot::Lower)].piece.clear();
  }else if(slot==Slot::Upper||slot==Slot::Lower)worn_[full].piece.clear();
  return true;
 }
 bool take_off(Slot slot){
  const auto index=static_cast<unsigned>(slot);
  if(index>=slot_count)return false;
  worn_[index].piece.clear();return true;
 }
 Colour hair_colour()const{return hair_colour_;}
 void set_hair_colour(Colour colour){hair_colour_=colour;}
 BodyType body_type()const{return type_;}
 // A starting point for the build; every measure can still be moved afterwards.
 bool apply_body_type(BodyType type){
  const auto index=static_cast<unsigned>(type);
  if(index>=static_cast<unsigned>(BodyType::Count))return false;
  struct Shape { double mass,muscle,fat,chest,waist,hips,shoulders,limbs; };
  static constexpr Shape shapes[]={
   {0.30,0.30,0.22,0.40,0.34,0.42,0.40,0.38}, // slim
   {0.48,0.62,0.24,0.52,0.42,0.52,0.56,0.52}, // athletic
   {0.52,0.40,0.46,0.70,0.44,0.74,0.46,0.50}, // curvy
   {0.68,0.88,0.26,0.70,0.52,0.60,0.78,0.70}, // muscular
   {0.82,0.52,0.70,0.74,0.76,0.76,0.70,0.66}, // large
  };
  const auto& shape=shapes[index];
  body_[static_cast<unsigned>(Body::Mass)]=shape.mass;
  body_[static_cast<unsigned>(Body::Muscle)]=shape.muscle;
  body_[static_cast<unsigned>(Body::Fat)]=shape.fat;
  body_[static_cast<unsigned>(Body::Chest)]=shape.chest;
  body_[static_cast<unsigned>(Body::Waist)]=shape.waist;
  body_[static_cast<unsigned>(Body::Hips)]=shape.hips;
  body_[static_cast<unsigned>(Body::Shoulders)]=shape.shoulders;
  for(auto limb:{Body::Arms,Body::Legs,Body::Thighs,Body::Calves})
   body_[static_cast<unsigned>(limb)]=shape.limbs;
  type_=type;
  return true;
 }
 // Triangles the character costs at a level, scaled by how much of it is shown.
 unsigned triangles(unsigned level)const{
  if(!lod_enabled(level))return 0;
  unsigned shown=0;
  for(const auto part:parts_)if(part)++shown;
  if(!shown)return 0;
  return static_cast<unsigned>(double(lod_budget[level])*double(shown)/double(part_count));
 }
 static constexpr const char* format="MTB_CHARACTER_1";
 bool save(std::ostream& out)const;
 static bool load(std::istream& in,CharacterModel& result);
};
namespace detail {
inline bool write_wide(std::ostream& out,const std::wstring& text){
 out<<text.size();
 for(auto character:text)out<<' '<<static_cast<std::uint32_t>(character);
 return bool(out);
}
inline bool read_wide(std::istream& in,std::wstring& text,std::size_t limit){
 std::size_t size=0;
 if(!(in>>size)||size>limit)return false;
 std::wstring next;next.reserve(size);
 for(std::size_t i=0;i<size;++i){
  std::uint32_t code=0;
  if(!(in>>code)||code==0||code>0x10FFFF)return false;
  // A code that does not fit wchar_t would be cut short (Windows has 16 bits).
  if(code>static_cast<std::uint32_t>((std::numeric_limits<wchar_t>::max)()))return false;
  next.push_back(static_cast<wchar_t>(code));
 }
 // Surrogates only come in high-then-low pairs (how Windows saves characters
 // outside the BMP); a lone or reversed one is not text.
 for(std::size_t i=0;i<next.size();++i){
  const auto unit=static_cast<std::uint32_t>(next[i]);
  if(unit>=0xDC00&&unit<=0xDFFF)return false;
  if(unit>=0xD800&&unit<=0xDBFF){
   if(i+1>=next.size())return false;
   const auto low=static_cast<std::uint32_t>(next[i+1]);
   if(low<0xDC00||low>0xDFFF)return false;
   ++i;
  }
 }
 text=std::move(next);return true;
}
}
inline bool CharacterModel::save(std::ostream& out)const{
 // Measures are written with every digit, so opening the file gives back the
 // same values; the caller's stream precision is put back afterwards.
 struct Precision {
  std::ostream& out; std::streamsize kept;
  ~Precision(){out.precision(kept);}
 } restore{out,out.precision(std::numeric_limits<double>::max_digits10)};
 out<<format<<' '<<body_count<<' '<<face_count<<' '<<morph_count<<' '<<part_count<<' '
    <<rig_count<<' '<<option_count<<' '<<lod_count<<' '<<static_cast<unsigned>(type_)<<' '<<slot_count<<'\n';
 if(!detail::write_wide(out,name_))return false;
 out<<' '<<tags_.size();
 for(const auto& tag:tags_){out<<' ';if(!detail::write_wide(out,tag))return false;}
 out<<'\n';
 for(auto value:body_)out<<value<<' ';
 for(auto value:face_)out<<value<<' ';
 for(auto value:morph_)out<<value<<' ';
 out<<'\n';
 for(auto shown:parts_)out<<int(shown)<<' ';
 for(auto step:rig_)out<<int(step)<<' ';
 for(auto on:options_)out<<int(on)<<' ';
 for(auto level:lods_)out<<int(level)<<' ';
 out<<'\n'<<unsigned(hair_colour_.r)<<' '<<unsigned(hair_colour_.g)<<' '<<unsigned(hair_colour_.b)<<'\n';
 for(const auto& slot:worn_){
  out<<static_cast<unsigned>(slot.material)<<' ';
  if(!detail::write_wide(out,slot.piece))return false;
  out<<'\n';
 }
 return bool(out);
}
inline bool CharacterModel::load(std::istream& in,CharacterModel& result){
 std::string magic;
 unsigned bodies=0,faces=0,morphs=0,parts=0,rigs=0,options=0,lods=0,type=0,slots=0;
 if(!(in>>magic>>bodies>>faces>>morphs>>parts>>rigs>>options>>lods>>type>>slots))return false;
 if(slots!=slot_count)return false;
 if(magic!=format||bodies!=body_count||faces!=face_count||morphs!=morph_count||
    parts!=part_count||rigs!=rig_count||options!=option_count||lods!=lod_count||
    type>=static_cast<unsigned>(BodyType::Count))return false;
 CharacterModel next;
 std::wstring name;
 if(!detail::read_wide(in,name,120)||!next.set_name(name))return false;
 std::size_t tag_count=0;
 if(!(in>>tag_count)||tag_count>16)return false;
 for(std::size_t i=0;i<tag_count;++i){
  std::wstring tag;
  if(!detail::read_wide(in,tag,40)||!next.add_tag(tag))return false;
 }
 for(unsigned i=0;i<body_count;++i){
  double value=0;
  if(!(in>>value)||!next.set_body(static_cast<Body>(i),value))return false;
 }
 for(unsigned i=0;i<face_count;++i){
  double value=0;
  if(!(in>>value)||!next.set_face(static_cast<Face>(i),value))return false;
 }
 for(unsigned i=0;i<morph_count;++i){
  double value=0;
  if(!(in>>value)||!next.set_morph(static_cast<Morph>(i),value))return false;
 }
 auto flags=[&in](auto& destination){
  for(auto& flag:destination){
   int value=0;
   if(!(in>>value)||(value!=0&&value!=1))return false;
   flag=value!=0;
  }
  return true;
 };
 if(!flags(next.parts_)||!flags(next.rig_)||!flags(next.options_)||!flags(next.lods_))return false;
 if(!next.lods_[0])return false; // the full-detail model is always kept
 // The builder never makes a rig step without a rig, or cloth and hair physics
 // without their rig step; such a file was not written by it.
 if(!next.rig_[static_cast<unsigned>(RigStep::CreateRig)])
  for(unsigned i=0;i<rig_count;++i)if(next.rig_[i])return false;
 if((next.options_[static_cast<unsigned>(Option::RealtimeCloth)]||next.options_[static_cast<unsigned>(Option::HairPhysics)])&&
    !next.rig_[static_cast<unsigned>(RigStep::PhysicsClothHair)])return false;
 unsigned red=0,green=0,blue=0;
 if(!(in>>red>>green>>blue)||red>255||green>255||blue>255)return false;
 next.hair_colour_={static_cast<std::uint8_t>(red),static_cast<std::uint8_t>(green),static_cast<std::uint8_t>(blue)};
 for(unsigned i=0;i<slot_count;++i){
  unsigned material=0;std::wstring piece;
  if(!(in>>material)||material>=material_count)return false;
  if(!detail::read_wide(in,piece,120)||piece.find_first_of(L"\r\n\t")!=std::wstring::npos)return false;
  next.worn_[i]={piece,static_cast<Material>(material)};
 }
 // Never two things in the same place: a full-body outfit with an upper or lower piece.
 if(!next.worn_[static_cast<unsigned>(Slot::FullBody)].piece.empty()&&
    (!next.worn_[static_cast<unsigned>(Slot::Upper)].piece.empty()||
     !next.worn_[static_cast<unsigned>(Slot::Lower)].piece.empty()))return false;
 next.type_=static_cast<BodyType>(type);
 result=next;return true;
}
}
