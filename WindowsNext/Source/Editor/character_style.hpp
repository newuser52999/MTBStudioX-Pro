#pragma once
#include "../Core/character_model.hpp"
#include <QColor>
#include <QJsonObject>
#include <QStringList>
#include <algorithm>

namespace mtb::editor::style {
// Keep clothing IDs stable in the existing character record. Additional paint
// and fit parameters live in editor state alongside the core measurements.
using character::Slot;
using character::CharacterModel;
inline const QStringList hair{"Sweep","Bob","Curls","Ponytail","Top knot","Buzz","Bald"};
inline const QStringList tops{"Jacket","T-shirt","Sweater","Vest"};
inline const QStringList bottoms{"Trousers","Shorts","Cargo"};
inline const QStringList shoes{"Trainers","Boots","High tops"};
inline const QStringList extras{"None","Glasses","Scarf","Glasses and scarf"};
inline int index(const CharacterModel& m,Slot slot,const QStringList& list){
 return std::max(0,int(list.indexOf(QString::fromStdWString(m.worn(slot).piece))));
}
inline float amount(const QJsonObject& o,const char* key,float fallback=.5f){
 return std::clamp(float(o.value(key).toDouble(fallback)),0.f,1.f);
}
// Shared cross sections for garment cutting and arm clearance.
struct Build {
 float chest,waist,arm,bulk;
 Build(const CharacterModel& m,const QJsonObject& appearance){
  auto body=[&](character::Body b){return float(m.body(b));};
  using character::Body;
  const float fit=.94f+.17f*amount(appearance,"fit");
  bulk=.74f+.18f*body(Body::Mass)+.15f*body(Body::OverallSize)+.13f*body(Body::Fat)+.12f*body(Body::Muscle);
  chest=(.141f+.084f*body(Body::Chest))*fit*bulk;
  waist=(.137f+.064f*body(Body::Waist))*fit*bulk;
  arm=(.049f+.046f*body(Body::Arms))*bulk;
  if(appearance.value("human").toBool(true)){
   chest*=.91f;waist*=.9f;arm*=.82f;
  }
 }
};
struct Dye {const char* key;const char* name;const char* initial;bool roots=false;};
inline constexpr Dye skin{"skin","Skin","#BD7952"},eyes{"eyes","Iris","#25898F"},
 lips{"lips","Lips","#903F41"},hairBase{"hair","Roots","#785032",true},
 highlight{"highlight","Highlights","#D99257"},top{"top","Top","#226379"},
 bottom{"bottom","Bottoms","#344056"},trim{"trim","Trim","#F6B74C"},
 shoe{"shoe","Footwear","#283041"};
inline QColor color(const CharacterModel& m,const QJsonObject& o,Dye dye){
 if(dye.roots){
  const auto c=m.hair_colour();
  return {c.r,c.g,c.b};
 }
 const auto name=o.value(dye.key).toString();
 const auto c=name.size()==7&&name.startsWith('#')?QColor(name):QColor();
 return c.isValid()?c:QColor(dye.initial);
}
}
