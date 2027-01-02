#include "character_panel.hpp"
#include "editor_document.hpp"
#include "editor_views.hpp"
#include "cinema_scene.hpp"
#include "glb_mesh.hpp"
#include <QComboBox>
#include "cinema_outfit.hpp"
#include <QCheckBox>
#include <QColorDialog>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <cmath>

namespace mtb::editor {
using namespace character;
void CharacterPanel::edit(const QString& what,const Edit& change){
 doc_.apply(what,[&]{
  auto appearance=doc_.state().value("appearance").toObject();
  change(doc_.character(),appearance);
  if(appearance.isEmpty())doc_.state().remove("appearance");
  else doc_.state()["appearance"]=appearance;
  return true;
 });
}
QFormLayout* CharacterPanel::section(const QString& name){
 auto* scroll=new QScrollArea;
 scroll->setWidgetResizable(true);
 scroll->setFrameShape(QFrame::NoFrame);
 auto* page=new QWidget;
 auto* layout=new QFormLayout(page);
 layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
 layout->setContentsMargins(6,10,6,10);
 layout->setVerticalSpacing(7);
 scroll->setWidget(page);
 addTab(scroll,name);
 return layout;
}
void CharacterPanel::slider(QFormLayout* layout,QString name,QString key,Getter read,Setter write,bool metres){
 auto* bar=new QSlider(Qt::Horizontal);
 auto* field=new QDoubleSpinBox;
 field->setKeyboardTracking(false);
 field->setDecimals(metres?3:1);
 field->setRange(metres?1.2:0,metres?2.4:100);
 field->setSingleStep(metres?.01:1);
 field->setSuffix(metres?tr(" m"):"%");
 field->setAccessibleName(name);
 field->setObjectName(key+"Value");
 bar->setObjectName(key);
 bar->setAccessibleName(name);
 bar->setRange(metres?1200:0,metres?2400:1000);
 auto* pair=new QHBoxLayout;
 pair->addWidget(bar,1);pair->addWidget(field);
 layout->addRow(name,pair);
 const auto label=tr("Set %1").arg(name);
 auto commit=[this,label,write](double value){
  edit(label,[&](Model& m,QJsonObject& o){write(m,o,value);});
 };
 connect(bar,&QSlider::valueChanged,this,[=,this](int n){
  const auto value=n/1000.;
  const QSignalBlocker block(field);
  field->setValue(metres?value:value*100);
  if(!bar->isSliderDown()){commit(value);return;}
  auto m=doc_.character();
  auto o=doc_.state().value("appearance").toObject();
  write(m,o,value);
  view_.set_model(m,o);
 });
 connect(bar,&QSlider::sliderReleased,this,[=]{commit(bar->value()/1000.);});
 connect(field,&QDoubleSpinBox::valueChanged,this,[=](double n){commit(metres?n:n/100);});
 sync_.push_back([=](const Model& m,const QJsonObject& o){
  const QSignalBlocker a(bar),b(field);
  const double value=read(m,o);
  bar->setValue(int(std::lround(value*1000)));
  field->setValue(metres?value:value*100);
 });
}
void CharacterPanel::choice(QFormLayout* layout,QString name,Slot slot,const QStringList& items,Material material){
 auto* box=new QComboBox;
 box->setAccessibleName(name);
 box->setObjectName(QString("Piece%1").arg(unsigned(slot)));
 for(const auto& id:items)box->addItem(tr(qPrintable(id)),id);
 layout->addRow(name,box);
 connect(box,&QComboBox::currentIndexChanged,this,[=,this](int index){
  if(index<0)return;
  edit(tr("Change %1").arg(name),[&](Model& m,QJsonObject&){
   const auto item=box->itemData(index).toString();
   if(item=="None")m.take_off(slot);
   else m.wear(slot,item.toStdWString(),material);
   if(slot==Slot::Hair)m.show_part(Part::Hair,item!="Bald");
  });
 });
 sync_.push_back([=](const Model& m,const QJsonObject&){
  const QSignalBlocker block(box);
  box->setCurrentIndex(slot==Slot::Hair&&!m.part_shown(Part::Hair)?items.indexOf("Bald"):style::index(m,slot,items));
 });
}
void CharacterPanel::dye(QFormLayout* layout,style::Dye d){
 auto* button=new QPushButton;
 const auto title=tr(d.name);
 button->setObjectName(d.key);
 button->setAccessibleName(title);
 layout->addRow(title,button);
 connect(button,&QPushButton::clicked,this,[=,this]{
  const auto current=style::color(doc_.character(),doc_.state().value("appearance").toObject(),d);
  const auto color=QColorDialog::getColor(current,this,title);
  if(!color.isValid()||color==current)return;
  edit(tr("Change %1").arg(title),[&](Model& m,QJsonObject& o){
   if(d.roots)m.set_hair_colour({quint8(color.red()),quint8(color.green()),quint8(color.blue())});
   else o[d.key]=color.name();
  });
 });
 sync_.push_back([=](const Model& m,const QJsonObject& o){
  const auto color=style::color(m,o,d);
  button->setText(color.name().toUpper());
  const int brightness=qGray(color.rgb());
  button->setStyleSheet(QString("QPushButton {background-color:%1;color:%2;border:1px solid #83909c;border-radius:4px;padding:4px;} QPushButton:hover {border-color:white;}")
                        .arg(color.name(),brightness>143?"#101622":"#ffffff"));
 });
}
CharacterPanel::CharacterPanel(EditorDocument& doc,CharacterView& view):doc_(doc),view_(view){
 auto property=[this](QFormLayout* page,QString name,const char* key,float initial=.5f){
  slider(page,name,key,[=](const Model&,const QJsonObject& o){return style::amount(o,key,initial);},
         [=](Model&,QJsonObject& o,double x){o[key]=x;});
 };
 auto action=[this](QFormLayout* page,QString name,Edit apply){
  auto* button=new QPushButton(name);
  connect(button,&QPushButton::clicked,this,[=,this]{edit(name,apply);});
  page->addRow(button);
 };
 auto* body=section(tr("Body"));
 for(unsigned i=0;i<body_count;++i){
  auto b=Body(i);
  slider(body,QString::fromWCharArray(body_name(b)),QString("Body%1").arg(i),
   [=](const Model& m,const QJsonObject&){return m.body(b);},
   [=](Model& m,QJsonObject&,double x){m.set_body(b,x);},b==Body::Height);
 }
 property(body,tr("Arm length"),"reach");
 action(body,tr("Reset body to current type"),[](Model& m,QJsonObject& o){
  m.set_body(Body::Height,1.7);m.set_body(Body::OverallSize,.5);m.apply_body_type(m.body_type());o.remove("reach");
 });
 auto* face=section(tr("Face"));
 auto* human=new QCheckBox(tr("Human anatomy"));
 human->setObjectName("human");
 face->addRow(human);
 connect(human,&QCheckBox::toggled,this,[this](bool value){
  edit(tr("Change head model"),[=](Model&,QJsonObject& o){o["human"]=value;});
 });
 sync_.push_back([human](const Model&,const QJsonObject& o){
  const QSignalBlocker block(human);human->setChecked(o.value("human").toBool(true));
 });
 auto* sculpt=new QHBoxLayout;
 auto shape=[&](QString name,std::array<double,face_count> values){
  auto* preset=new QPushButton(name);
  connect(preset,&QPushButton::clicked,this,[=,this]{
   edit(tr("Sculpt %1 face").arg(name),[&](Model& m,QJsonObject&){
    for(unsigned i=0;i<face_count;++i)m.set_face(Face(i),values[i]);
   });
  });
  sculpt->addWidget(preset);
 };
 shape(tr("Oval"),{.36,.62,.38,.48,.47,.46,.46,.41,.55,.54,.53});
 shape(tr("Round"),{.68,.27,.45,.26,.66,.72,.52,.34,.22,.41,.62});
 shape(tr("Angular"),{.53,.59,.87,.73,.78,.32,.58,.52,.7,.67,.36});
 face->addRow(tr("Shape"),sculpt);
 dye(face,style::skin);dye(face,style::eyes);dye(face,style::lips);
 for(unsigned i=0;i<face_count;++i){
  auto f=Face(i);
  slider(face,QString::fromWCharArray(face_name(f)),QString("Face%1").arg(i),
   [=](const Model& m,const QJsonObject&){return m.face(f);},
   [=](Model& m,QJsonObject&,double x){m.set_face(f,x);});
 }
 property(face,tr("Iris size"),"irisSize");property(face,tr("Eye tilt"),"eyeTilt");
 property(face,tr("Melanin"),"melanin");property(face,tr("Redness"),"redness",0);
 property(face,tr("Blush"),"blush",.25f);
 property(face,tr("Brow weight"),"brow");property(face,tr("Brow tilt"),"browTilt");
 property(face,tr("Freckles"),"freckles",0);
 action(face,tr("Reset face shape"),[](Model& m,QJsonObject& o){
  for(unsigned i=0;i<face_count;++i)m.set_face(Face(i),.5);
  for(auto key:{"brow","browTilt","freckles","irisSize","eyeTilt","blush"})o.remove(key);
 });
 auto* hair=section(tr("Hair"));
 choice(hair,tr("Style"),Slot::Hair,style::hair,Material::Hair);
 dye(hair,style::hairBase);dye(hair,style::highlight);
 property(hair,tr("Length"),"length");property(hair,tr("Volume"),"volume");
 property(hair,tr("Highlight mix"),"streak",.36f);
 property(hair,tr("Dark pigment"),"hairDensity");property(hair,tr("Copper"),"copper",0);
 sync_.push_back([hair](const Model& m,const QJsonObject&){
  const int cut=style::index(m,Slot::Hair,style::hair);
  // Roots also colour the brows on a shaved head.
  for(int i=2;i<6;++i)hair->setRowVisible(i,cut<5&&m.part_shown(Part::Hair));
 });
 auto* clothing=section(tr("Outfit"));
 choice(clothing,tr("Top"),Slot::Upper,style::tops,Material::Cloth);
 choice(clothing,tr("Bottoms"),Slot::Lower,style::bottoms,Material::Fabric);
 choice(clothing,tr("Footwear"),Slot::Shoes,style::shoes,Material::Leather);
 choice(clothing,tr("Accessory"),Slot::Accessories,style::extras,Material::Custom);
 property(clothing,tr("Top fit"),"fit");
 property(clothing,tr("Stripe width"),"stripe",.22f);
 {
  // Procedural outfit texture (exported GLB only; the preview keeps the
  // Top dye). Every change bumps the outfit revision that takes record.
  auto* box=new QComboBox;
  box->setObjectName("OutfitPattern");
  box->setAccessibleName(tr("Outfit pattern"));
  const QStringList names{tr("Plain (vertex colour)"),tr("Chevron"),tr("Check"),tr("Stripes"),tr("Tartan")};
  Q_ASSERT(names.size()==cinema::outfitPatterns.size());
  for(int i=0;i<cinema::outfitPatterns.size();++i)box->addItem(names.at(i),cinema::outfitPatterns.at(i));
  clothing->addRow(tr("Outfit texture"),box);
  connect(box,&QComboBox::currentIndexChanged,this,[=,this](int index){
   if(index<0)return;
   edit(tr("Change outfit texture"),[&](Model&,QJsonObject& o){
    const auto id=box->itemData(index).toString();
    if(id=="none")o.remove("pattern");else o["pattern"]=id;
    o["outfitRevision"]=o.value("outfitRevision").toInt()+1;
   });
  });
  sync_.push_back([box](const Model&,const QJsonObject& o){
   const QSignalBlocker block(box);
   box->setCurrentIndex(std::max(0,int(cinema::outfitPatterns.indexOf(cinema::outfit_pattern(o)))));
  });
 }
 for(auto dyeId:{style::top,style::bottom,style::shoe,style::trim})dye(clothing,dyeId);
 auto* expression=section(tr("Mood"));
 const QStringList expressions{tr("Smile"),tr("Frown"),tr("Left blink"),tr("Right blink"),tr("Brow up"),tr("Brow down"),tr("Mouth open")};
 for(unsigned i=0;i<morph_count;++i){
  auto key=Morph(i);
  slider(expression,expressions.at(i),QString("Morph%1").arg(i),
    [=](const Model& m,const QJsonObject&){return m.morph(key);},
    [=](Model& m,QJsonObject&,double x){m.set_morph(key,x);});
 }
 action(expression,tr("Neutral expression"),[](Model& m,QJsonObject&){m.clear_morphs();});
}
void CharacterPanel::refresh(){
 const auto o=doc_.state().value("appearance").toObject();
 for(const auto& sync:sync_)sync(doc_.character(),o);
 view_.set_model(doc_.character(),o);
}
}

namespace mtb::editor {
bool CharacterPanel::smoke(QString& report){
 auto failure=[&](int line){report+=QString("Character design check failed on line %1\n").arg(line);return false;};
 auto select=[this](Slot slot,const QString& piece){
  auto* box=findChild<QComboBox*>(QString("Piece%1").arg(unsigned(slot)));
  if(!box||box->findData(piece)<0)return false;
  box->setCurrentIndex(box->findData(piece));
  return QString::fromStdWString(doc_.character().worn(slot).piece)==piece;
 };
 auto* eye=findChild<QSlider*>("Face5");
 auto* anatomy=findChild<QCheckBox*>("human");
 if(!anatomy||!anatomy->isChecked())return failure(__LINE__);
 anatomy->click();
 if(doc_.state().value("appearance").toObject().value("human").toBool(true))return failure(__LINE__);
 anatomy->click();
 if(!doc_.state().value("appearance").toObject().value("human").toBool())return failure(__LINE__);
 auto* smile=findChild<QSlider*>("Morph0");
 auto* fit=findChild<QDoubleSpinBox*>("fitValue");
 if(!eye||!smile||!fit)return failure(__LINE__);
 setCurrentIndex(1);
 const auto before=doc_.snapshot();
 const int count=doc_.undo_stack()->index();
 eye->setSliderDown(true);eye->setValue(610);eye->setValue(780);
 if(doc_.snapshot()!=before)return failure(__LINE__);
 eye->setSliderDown(false);
 if(doc_.undo_stack()->index()!=count+1||doc_.character().face(Face::EyeSize)!=.78)return failure(__LINE__);
 doc_.undo_stack()->undo();
 if(doc_.snapshot()!=before)return failure(__LINE__);
 doc_.undo_stack()->redo();
 smile->setValue(740);
 fit->setValue(68);
 if(!select(Slot::Hair,"Curls")||!select(Slot::Upper,"Sweater")||
    !select(Slot::Lower,"Cargo")||!select(Slot::Shoes,"High tops")||
    !select(Slot::Accessories,"Scarf"))return failure(__LINE__);
 edit("Character colours",[](Model& model,QJsonObject& o){
  model.set_hair_colour({51,32,43});o["highlight"]="#91493C";o["freckles"]=.75;
 });
 auto recipe=cinema::Recipe::from(doc_.character(),{{"palette","studio"},{"shots","portrait:2"}});
 recipe.appearance=doc_.state().value("appearance").toObject();
 if(!recipe.studio()||recipe.appearance["fit"].toDouble()!=.68||
    recipe.model.morph(Morph::Smile)!=.74||recipe.model.face(Face::EyeSize)!=.78)return failure(__LINE__);
 cinema::Scene scene;
 if(!scene.build(recipe)||scene.vertices.empty())return failure(__LINE__);
 GlbMesh glb;
 if(!read_glb_mesh(scene.glb(),glb)||glb.triangles()!=scene.indices.size()/3)return failure(__LINE__);
 for(const auto& vertex:scene.vertices)
  if(!std::isfinite(vertex.position.lengthSquared())||std::abs(vertex.normal.lengthSquared()-1)>.001f)return failure(__LINE__);
 // Exercise each haircut on different builds, including both endpoints
 // of the body and face measurements. Do this on copies to preserve the user's undo history.
 for(int i=0;i<style::hair.size();++i){
  auto model=recipe.model;
  const double fraction=(i%3)*.5;
  for(unsigned k=0;k<body_count;++k){
   const auto range=body_range(Body(k));
   model.set_body(Body(k),std::lerp(range.low,range.high,fraction));
  }
  for(unsigned k=0;k<face_count;++k)model.set_face(Face(k),fraction);
  model.set_morph(Morph::BlinkLeft,fraction);
  model.wear(Slot::Hair,style::hair.at(i).toStdWString(),Material::Hair);
  model.wear(Slot::Upper,style::tops.at(i%style::tops.size()).toStdWString(),Material::Cloth);
  model.wear(Slot::Lower,style::bottoms.at(i%style::bottoms.size()).toStdWString(),Material::Fabric);
  auto sample=cinema::Recipe::from(model,recipe.settings());
  sample.appearance={{"volume",fraction},{"length",fraction},{"reach",fraction},{"fit",fraction},{"eyes","#FFFFFF"}};
  if(!scene.build(sample)||scene.joints.size()!=52||scene.indices.empty())return failure(__LINE__);
  for(auto index:scene.indices)if(index>=scene.vertices.size())return failure(__LINE__);
  int weighted=0;
  for(const auto& v:scene.vertices){
   if(!(v.blend>=0&&v.blend<=1&&v.secondary>=0&&v.secondary<52))return failure(__LINE__);
   if(v.blend>0&&v.secondary!=v.joint)++weighted;
   if(!std::isfinite(v.position.lengthSquared())||!(std::abs(v.normal.lengthSquared()-1)<.001f)||
      v.joint<0||v.joint>=52)return failure(__LINE__);
   for(int channel=0;channel<3;++channel)
    if(!(v.color[channel]>=0&&v.color[channel]<=1))return failure(__LINE__);
  }
  if(weighted==0)return failure(__LINE__);
 }
 report+="Character: seven hairstyles, body and face extremes, indices and rig passed\n";
 const auto styled=doc_.snapshot();
 if(!doc_.save())return failure(__LINE__);
 EditorDocument reopened;
 if(!reopened.open(doc_.path(),false)||reopened.snapshot()!=styled)return failure(__LINE__);
 report+=QString("Character: live face drag, undo/redo, expression, hair, wardrobe, colour, project reopen and %1 GLB triangles passed\n").arg(glb.triangles());
 return true;
}
}
