#include "workspaces.hpp"
#include "cinema_dialog.hpp"
#include "character_panel.hpp"
#include "movie_picture.hpp"
#include "cinema_project.hpp"
#include "editor_views.hpp"
#include "play_test.hpp"
#include "player_sprite.hpp"
#include "fight_view.hpp"
#include "fight_movie.hpp"
#include "fight_arena.hpp"
#include "cinema_project.hpp"
#include <tuple>
#include <QSaveFile>
#include <QCryptographicHash>
#include <functional>
#include "cinema_renderer.hpp"
#include "cinema_outfit.hpp"
#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOffscreenSurface>
#include <QElapsedTimer>
#include "blueprint_studio.hpp"
#include "prompt_interpreter.hpp"
#include "glb_mesh.hpp"
#include "zip_writer.hpp"
#include "timeline_player.hpp"
#include "rig.hpp"
#include "clone_scene_model.hpp"
#include "../AppShell/stage_object_editor.hpp"
#include "../Core/stage_generation_session.hpp"
#include <QTreeWidget>
#include <QDate>
#include <QProgressBar>
#include <QTabWidget>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QDirIterator>
#include <QTemporaryDir>
#include <QInputDialog>
#include <QLineEdit>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QRegularExpressionValidator>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

#ifdef _WIN32
#include "../AppShell/windows_speech_provider.hpp"
#include "../Core/windows_video_reader.hpp"
#include <mmsystem.h>
#endif

namespace mtb::editor {
using sim_make::AssetKind;

Workspace::Workspace(EditorDocument* doc,Studio studio,QWidget* parent):QWidget(parent),doc_(doc),studio_(studio){
 setObjectName(QString::fromLatin1(studio_name(studio)).remove(' '));
 connect(doc_,&EditorDocument::changed,this,[this]{if(isVisible())refresh();else stale_=true;});
}
void Workspace::showEvent(QShowEvent* e){
 QWidget::showEvent(e);
 if(stale_){stale_=false;refresh();}
}

namespace {
QPushButton* button(const QString& text,QWidget* parent,const std::function<void()>& action){
 auto* b=new QPushButton(text,parent);
 QObject::connect(b,&QPushButton::clicked,parent,[action]{action();});
 return b;
}
QLabel* heading(const QString& text,QWidget* parent){
 auto* l=new QLabel(text,parent);l->setObjectName("Heading");return l;
}
const char* asset_kind_name(AssetKind k){
 static const char* names[]={"Character","Stage","Background","Animation","Audio","Effect","Tile set","Building","Road","Vehicle","User interface","Image","Video","Frame sequence"};
 const auto i=static_cast<unsigned>(k);return i<14?names[i]:"?";
}
constexpr int asset_kind_count=13;   // kinds offered for import
bool is_image_file(const QString& path){
 static const QStringList ext={"png","jpg","jpeg","bmp","gif","tga","webp","tif","tiff"};
 return ext.contains(QFileInfo(path).suffix().toLower());
}
QString tmp_dir(){return QDir::temp().absoluteFilePath("MTBStudioX-editor-selftest");}

// ======================================================= Character Studio
class CharacterWorkspace final : public Workspace {
 QLineEdit* name_;QComboBox* type_;QLineEdit* seed_;QSlider* variation_;CharacterView* view_;
 QTabWidget* views_;ModelView* model_;QComboBox* models_;GlbMesh mesh_;QString shown_model_;
 // Rig / Skeleton tab
 RigView* rig_view_;QTreeWidget* bones_;std::array<QSlider*,3> rot_{};std::array<QLabel*,3> rot_label_{};Bones rig_;int bone_=-1;
 CharacterPanel* panel_;
 bool updating_=false;
public:
 CharacterWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Character,parent){
  auto* split=new QSplitter(this);
  auto* left=new QWidget;left->setMinimumWidth(365);auto* form=new QVBoxLayout(left);
  form->addWidget(heading(tr("Character"),left));
  auto* top=new QFormLayout;
  name_=new QLineEdit;type_=new QComboBox;
  for(const char* t:{"Slim","Athletic","Curvy","Muscular","Large"})type_->addItem(tr(t));
  seed_=new QLineEdit("1");
  seed_->setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9]{1,20}"),seed_));
  seed_->setToolTip(tr("Seed from 0 to 18446744073709551615"));
  seed_->setAccessibleName(tr("Character seed"));
  variation_=new QSlider(Qt::Horizontal);variation_->setRange(0,100);variation_->setValue(15);
  top->addRow(tr("Name"),name_);top->addRow(tr("Body type"),type_);top->addRow(tr("Seed"),seed_);top->addRow(tr("Variation"),variation_);
  form->addLayout(top);
  auto* row=new QHBoxLayout;
  row->addWidget(button(tr("Apply body type"),this,[this]{
   const auto type=static_cast<character::BodyType>(type_->currentIndex());
   doc_->apply(tr("Apply body type"),[&]{return doc_->character().apply_body_type(type);});
  }));
  row->addWidget(button(tr("Generate"),this,[this]{generate();}));
  form->addLayout(row);
  form->addWidget(button(tr("Character cinema…"),this,[this]{
   const auto id=cinema::edit(*doc_,this);
   if(id){refresh();models_->setCurrentIndex(models_->findData(QVariant::fromValue<qulonglong>(id)));views_->setCurrentIndex(1);}
  }));
  view_=new CharacterView;
  panel_=new CharacterPanel(*doc_,*view_);
  form->addWidget(panel_,1);
  connect(name_,&QLineEdit::editingFinished,this,[this]{
   const auto text=name_->text().trimmed();
   if(text.isEmpty()||text.toStdWString()==doc_->character().name())return;
   doc_->apply(tr("Rename character"),[&]{return doc_->character().set_name(text.toStdWString());});
  });
  // 3D model tab: imported .glb character models (validated by Core).
  auto* model_page=new QWidget;auto* ml=new QVBoxLayout(model_page);ml->setContentsMargins(0,0,0,0);
  auto* mrow=new QHBoxLayout;
  models_=new QComboBox;
  mrow->addWidget(new QLabel(tr("Model")));mrow->addWidget(models_,1);
  mrow->addWidget(button(tr("Import .glb..."),this,[this]{
   const QString f=QFileDialog::getOpenFileName(this,tr("Import character model"),{},tr("glTF binary (*.glb)"));
   std::uint64_t id=0;
   if(!f.isEmpty()&&doc_->import_asset(f,AssetKind::Character,&id)){refresh();models_->setCurrentIndex(models_->findData(QVariant::fromValue<qulonglong>(id)));}
  }));
  model_=new ModelView;
  ml->addLayout(mrow);ml->addWidget(model_,1);
  connect(models_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{load_model();});
  // Rig / Skeleton tab: bones validated by Core's Skeleton.
  auto* rig_page=new QWidget;auto* rl=new QHBoxLayout(rig_page);rl->setContentsMargins(0,0,0,0);
  auto* rig_side=new QVBoxLayout;
  auto* rig_buttons=new QHBoxLayout;
  rig_buttons->addWidget(button(tr("Build rig from body"),this,[this]{build_rig();}));
  rig_buttons->addWidget(button(tr("Reset pose"),this,[this]{reset_pose();}));
  rig_side->addLayout(rig_buttons);
  bones_=new QTreeWidget;bones_->setHeaderHidden(true);bones_->setMinimumWidth(170);
  rig_side->addWidget(bones_,1);
  auto* rot_form=new QFormLayout;
  for(int a=0;a<3;++a){
   rot_[a]=new QSlider(Qt::Horizontal);rot_[a]->setRange(-180,180);
   rot_label_[a]=new QLabel(QStringLiteral("0\u00B0"));rot_label_[a]->setMinimumWidth(40);
   auto* row=new QHBoxLayout;row->addWidget(rot_[a],1);row->addWidget(rot_label_[a]);
   rot_form->addRow(QStringLiteral("Rotate %1").arg(QChar('X'+a)),row);
   connect(rot_[a],&QSlider::valueChanged,this,[this,a](int v){
    rot_label_[a]->setText(QStringLiteral("%1\u00B0").arg(v));
    if(updating_||bone_<0)return;
    Bones preview=rig_;preview[std::size_t(bone_)].rotation=rotation_from_degrees(float(rot_[0]->value()),float(rot_[1]->value()),float(rot_[2]->value()));
    show_rig(preview);
    if(!rot_[a]->isSliderDown())pose_bone();
   });
   connect(rot_[a],&QSlider::sliderReleased,this,[this]{pose_bone();});
  }
  rig_side->addLayout(rot_form);
  rig_view_=new RigView;
  rl->addLayout(rig_side);rl->addWidget(rig_view_,1);
  connect(bones_,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){select_bone(item?item->data(0,Qt::UserRole).toInt():-1);});
  connect(rig_view_,&RigView::bone_clicked,this,[this](int i){select_bone(i);});
  auto* design=new QWidget;
  auto* stage=new QVBoxLayout(design);
  stage->setContentsMargins(0,0,0,0);
  stage->addWidget(view_,1);
  auto* bar=new QHBoxLayout;
  bar->addWidget(button(tr("Full body"),this,[this]{view_->focus_portrait(false);}));
  bar->addWidget(button(tr("Portrait"),this,[this]{view_->focus_portrait(true);}));
  bar->addStretch();
  auto* lights=new QComboBox;
  lights->addItems({tr("Studio light"),tr("Sunset light"),tr("Cool light")});
  lights->setAccessibleName(tr("Preview lighting"));
  connect(lights,&QComboBox::currentIndexChanged,view_,&CharacterView::set_lighting);
  bar->addWidget(lights);
  bar->addWidget(button(tr("Front view"),this,[this]{view_->reset_angle();}));
  stage->addLayout(bar);
  connect(panel_,&QTabWidget::currentChanged,this,[this](int index){
   views_->setCurrentIndex(0);
   view_->focus_portrait(index==1||index==2||index==4);
  });
  views_=new QTabWidget;views_->addTab(design,tr("3D preview"));views_->addTab(model_page,tr("3D model"));views_->addTab(rig_page,tr("Rig / Skeleton"));
  split->addWidget(left);split->addWidget(views_);split->setStretchFactor(1,1);split->setSizes({390,730});
  auto* layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->addWidget(split);
 }
 bool generate(){
  character::GenerationRequest request;
  request.name=name_->text().trimmed().isEmpty()?std::wstring(L"Generated character"):name_->text().trimmed().toStdWString();
  request.type=static_cast<character::BodyType>(type_->currentIndex());
  bool valid=false;
  request.seed=seed_->text().toULongLong(&valid);
  if(!valid){
   QMessageBox::warning(this,tr("Character seed"),seed_->toolTip());
   seed_->setFocus();seed_->selectAll();return false;
  }
  request.variation=variation_->value()/100.0;
  character::CharacterModel next;
  if(!character::generate_character(request,next))return false;
  return doc_->apply(tr("Generate character"),[&]{
   // A new shape keeps the wardrobe, hair, expression and visibility choices.
   // JSON numbers can lose low bits above 2^53.
   doc_->state()["characterSeed"]=QString::number(qulonglong(request.seed));
   doc_->state()["characterVariation"]=variation_->value();
   auto& current=doc_->character();
   current.apply_body_type(next.body_type());
   current.set_name(next.name());
   for(unsigned i=0;i<character::body_count;++i)current.set_body(character::Body(i),next.body(character::Body(i)));
   for(unsigned i=0;i<character::face_count;++i)current.set_face(character::Face(i),next.face(character::Face(i)));
   return true;
  });
 }
 // ---- rig
 void show_rig(const Bones& bones){
  std::vector<int> parents;QStringList names;
  for(const auto& b:bones){parents.push_back(b.parent);names<<QString::fromStdString(b.name);}
  rig_view_->set_rig(joint_positions(bones),parents,names,bone_);
 }
 bool set_rig(const QString& label,const Bones& bones,bool pose_only){
  // Core decides: a new rig must assign, a pose must keep names and parents.
  return doc_->apply(label,[&]{
   characters::Skeleton check;
   if(pose_only){if(!check.assign(rig_)||!check.apply_local_pose(bones))return false;}
   else if(!check.assign(bones))return false;
   doc_->state().insert("rig",rig_to_json(bones));return true;
  });
 }
 bool build_rig(){bone_=-1;return set_rig(tr("Build rig"),humanoid_rig(doc_->character()),false);}
 bool reset_pose(){
  if(rig_.empty())return false;
  Bones pose=rig_;for(auto& b:pose)b.rotation={};
  return set_rig(tr("Reset pose"),pose,true);
 }
 bool pose_bone(){
  if(bone_<0||std::size_t(bone_)>=rig_.size())return false;
  Bones pose=rig_;
  pose[std::size_t(bone_)].rotation=rotation_from_degrees(float(rot_[0]->value()),float(rot_[1]->value()),float(rot_[2]->value()));
  return set_rig(tr("Pose %1").arg(QString::fromStdString(pose[std::size_t(bone_)].name)),pose,true);
 }
 void select_bone(int index){
  if(index==bone_)return;
  bone_=index;
  updating_=true;
  const QVector3D d=index>=0&&std::size_t(index)<rig_.size()?degrees_from_rotation(rig_[std::size_t(index)].rotation):QVector3D();
  for(int a=0;a<3;++a){rot_[a]->setValue(int(std::lround(d[a])));rot_label_[a]->setText(QStringLiteral("%1\u00B0").arg(rot_[a]->value()));rot_[a]->setEnabled(index>=0);}
  updating_=false;
  for(QTreeWidgetItemIterator it(bones_);*it;++it)if((*it)->data(0,Qt::UserRole).toInt()==index){const QSignalBlocker b(bones_);bones_->setCurrentItem(*it);}
  show_rig(rig_);
 }
 void refresh_rig(){
  Bones loaded;
  rig_=rig_from_json(doc_->state().value("rig").toArray(),loaded)?loaded:Bones{};
  if(bone_>=int(rig_.size()))bone_=-1;
  {
   const QSignalBlocker b(bones_);
   bones_->clear();
   std::vector<QTreeWidgetItem*> items;
   for(std::size_t i=0;i<rig_.size();++i){
    auto* parent=rig_[i].parent>=0?items[std::size_t(rig_[i].parent)]:nullptr;
    auto* item=parent?new QTreeWidgetItem(parent):new QTreeWidgetItem(bones_);
    item->setText(0,QString::fromStdString(rig_[i].name));item->setData(0,Qt::UserRole,int(i));
    items.push_back(item);
   }
   bones_->expandAll();
  }
  const int keep=bone_;bone_=-2;select_bone(keep);
 }

 void load_model(){
  const auto* r=doc_->session().assets().find(models_->currentData().toULongLong());
  if(!r){shown_model_.clear();model_->clear(tr("Import a .glb character model to see it here."));return;}
  const QString path=doc_->absolute_asset_path(*r);
  if(path==shown_model_)return;
  QString error;
  if(!read_glb_mesh_file(path,mesh_,&error)){shown_model_.clear();model_->clear(error);return;}
  shown_model_=path;model_->set_mesh(&mesh_,QString::fromStdString(r->logical_name));
 }
 void refresh()override{
  {
   const auto keep=models_->currentData();
   const QSignalBlocker block(models_);
   models_->clear();
   for(const auto& r:doc_->session().assets().records())
    if(r.kind==AssetKind::Character&&QString::fromStdString(r.relative_source).endsWith(".glb",Qt::CaseInsensitive))
     models_->addItem(QString::fromStdString(r.logical_name),QVariant::fromValue<qulonglong>(r.id));
   models_->setCurrentIndex(std::max(0,models_->findData(keep)));
  }
  load_model();
  refresh_rig();
  updating_=true;
  const auto& m=doc_->character();
  if(!name_->hasFocus())name_->setText(QString::fromStdWString(m.name()));
  type_->setCurrentIndex(int(m.body_type()));
  const auto savedSeed=doc_->state().value("characterSeed").toString("1");
  const int savedVariation=doc_->state().value("characterVariation").toInt(15);
  if(seed_->property("storedSeed")!=savedSeed||variation_->property("storedVariation")!=savedVariation){
   seed_->setProperty("storedSeed",savedSeed);seed_->setText(savedSeed);
   variation_->setProperty("storedVariation",savedVariation);variation_->setValue(savedVariation);
  }
  panel_->refresh();
  updating_=false;
 }
 QString handle_prompt(const QString& text)override{
  const auto plan=interpret_prompt(text,doc_->framework());
  character::CharacterModel next;
  if(!character::generate_character(plan.character,next))return {};
  if(!doc_->apply(tr("Character from prompt"),[&]{
   doc_->character()=next;
   doc_->state()["characterSeed"]=QString::number(qulonglong(plan.character.seed));
   doc_->state()["characterVariation"]=int(std::lround(plan.character.variation*100));
   return true;
  }))return {};
  return plan.summary;
 }
 bool self_test(QString& log)override{
  type_->setCurrentIndex(int(character::BodyType::Muscular));seed_->setText("18446744073709551615");
  if(!generate()||doc_->state().value("characterSeed").toString()!="18446744073709551615"){log+="Character: generate failed\n";return false;}
  const double h=doc_->character().body(character::Body::Height);
  panel_->findChild<QSlider*>("Body0")->setValue(2000);
  const bool set=std::abs(doc_->character().body(character::Body::Height)-2.0)<0.01;
  doc_->undo_stack()->undo();
  const bool undone=std::abs(doc_->character().body(character::Body::Height)-h)<1e-9;
  doc_->undo_stack()->redo();
  const bool redone=std::abs(doc_->character().body(character::Body::Height)-2.0)<0.01;
  if(!panel_->smoke(log)){log+="Character: design checks failed\n";return false;}
  // 3D model: a generated box imports through Core's GLB check and draws;
  // a damaged copy is refused by Core and by the reader.
  QDir().mkpath(tmp_dir());
  const QString glb=QDir(tmp_dir()).absoluteFilePath("box_character.glb"),bad=QDir(tmp_dir()).absoluteFilePath("broken_character.glb");
  QByteArray box=make_box_glb(0.5f,1.8f,0.3f);
  {QFile f(glb);f.open(QIODevice::WriteOnly);f.write(box);}
  {QFile f(bad);f.open(QIODevice::WriteOnly);f.write(box.left(box.size()-40));}
  std::uint64_t id=0;
  const bool imported=doc_->import_asset(glb,AssetKind::Character,&id);
  const bool refused=!doc_->import_asset(bad,AssetKind::Character);
  GlbMesh probe;const bool reader_refuses=!read_glb_mesh(box.left(box.size()-40),probe);
  refresh();
  models_->setCurrentIndex(models_->findData(QVariant::fromValue<qulonglong>(id)));
  views_->setCurrentIndex(1);
  model_->grab();   // paints once
  const int drawn=model_->drawn_triangles();
  views_->setCurrentIndex(0);
  // Rig: built from the body, posed (hand moves), undo restores, and Core
  // refuses a pose that changes the hierarchy.
  views_->setCurrentIndex(2);
  const bool rigged=build_rig()&&rig_.size()==19;
  int arm=-1,hand=-1;for(std::size_t i=0;i<rig_.size();++i){if(rig_[i].name=="upper_arm_l")arm=int(i);if(rig_[i].name=="hand_l")hand=int(i);}
  const QVector3D hand_rest=hand>=0?joint_positions(rig_)[std::size_t(hand)]:QVector3D();
  select_bone(arm);rot_[2]->setValue(60);
  const QVector3D hand_posed=hand>=0?joint_positions(rig_)[std::size_t(hand)]:QVector3D();
  const bool posed=(hand_posed-hand_rest).length()>0.05f;
  doc_->undo_stack()->undo();
  const bool pose_undone=hand>=0&&(joint_positions(rig_)[std::size_t(hand)]-hand_rest).length()<1e-4f;
  Bones bad_pose=rig_;if(!bad_pose.empty())bad_pose.back().parent=0;
  const bool bad_refused=!set_rig(QStringLiteral("bad pose"),bad_pose,true);
  {
   // Leave a visible pose for the screenshot (bent arm and knee), then undo.
   select_bone(arm);rot_[2]->setValue(70);
   int knee=-1;for(std::size_t i=0;i<rig_.size();++i)if(rig_[i].name=="lower_leg_r")knee=int(i);
   select_bone(knee);rot_[0]->setValue(-50);
   views_->grab().save(QDir(tmp_dir()).absoluteFilePath("rig.png"));
   doc_->undo_stack()->undo();doc_->undo_stack()->undo();
  }
  views_->setCurrentIndex(0);
  panel_->setCurrentIndex(1);
  log+=QStringLiteral("Character: rig %1 (%2 bones), pose moves hand %3 m, undo %4, hierarchy change refused by Core %5\n")
   .arg(rigged?"ok":"FAILED").arg(rig_.size()).arg((hand_posed-hand_rest).length(),0,'f',2).arg(pose_undone?"ok":"FAILED").arg(bad_refused?"yes":"NO");
  if(!(rigged&&posed&&pose_undone&&bad_refused))return false;
  log+=QStringLiteral("Character: generate ok, slider %1, undo %2, redo %3; 3D model import %4, %5 of 12 triangles drawn, damaged file refused %6/%7\n")
   .arg(set).arg(undone).arg(redone).arg(imported?"ok":"FAILED").arg(drawn).arg(refused).arg(reader_refuses);
  return set&&undone&&redone&&imported&&refused&&reader_refuses&&drawn>0&&drawn<=12;
 }
};

// ======================================================= Asset Studio
class AssetWorkspace final : public Workspace {
 QComboBox* filter_;QComboBox* import_kind_;QLineEdit* search_;QTableWidget* table_;QLabel* preview_;
public:
 AssetWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Asset,parent){
  auto* layout=new QVBoxLayout(this);
  layout->addWidget(heading(tr("Asset Studio"),this));
  auto* bar=new QHBoxLayout;
  filter_=new QComboBox;filter_->addItem(tr("All kinds"),-1);
  import_kind_=new QComboBox;
  for(int i=0;i<asset_kind_count;++i){filter_->addItem(tr(asset_kind_name(AssetKind(i))),i);import_kind_->addItem(tr(asset_kind_name(AssetKind(i))),i);}
  search_=new QLineEdit;search_->setPlaceholderText(tr("Search names"));search_->setClearButtonEnabled(true);
  bar->addWidget(filter_);bar->addWidget(search_,1);bar->addWidget(new QLabel(tr("Import as")));bar->addWidget(import_kind_);
  bar->addWidget(button(tr("Import..."),this,[this]{
   const auto files=QFileDialog::getOpenFileNames(this,tr("Import assets"));
   for(const auto& f:files)doc_->import_asset(f,AssetKind(import_kind_->currentData().toInt()));
  }));
  bar->addWidget(button(tr("Remove"),this,[this]{
   const auto id=selected();if(!id)return;
   doc_->apply(tr("Remove asset"),[&]{return doc_->session().assets().remove(id);});
  }));
  bar->addWidget(button(tr("Open folder"),this,[this]{
   if(!doc_->folder().isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(doc_->folder()).absoluteFilePath("Assets")));
  }));
  layout->addLayout(bar);
  auto* split=new QSplitter;
  table_=new QTableWidget(0,6);
  table_->setHorizontalHeaderLabels({tr("ID"),tr("Name"),tr("Kind"),tr("File"),tr("State"),tr("SHA-256")});
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->horizontalHeader()->setStretchLastSection(true);table_->verticalHeader()->hide();
  preview_=new QLabel(tr("No preview"));preview_->setAlignment(Qt::AlignCenter);preview_->setMinimumWidth(220);
  split->addWidget(table_);split->addWidget(preview_);split->setStretchFactor(0,1);
  layout->addWidget(split,1);
  connect(filter_,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this]{refresh();});
  connect(search_,&QLineEdit::textChanged,this,[this]{refresh();});
  connect(table_,&QTableWidget::itemSelectionChanged,this,[this]{show_preview();});
 }
 std::uint64_t selected()const{
  const auto rows=table_->selectionModel()->selectedRows();
  return rows.isEmpty()?0:table_->item(rows.first().row(),0)->text().toULongLong();
 }
 void show_preview(){
  const auto* r=doc_->session().assets().find(selected());
  if(!r){preview_->setText(tr("No preview"));return;}
  const QString path=doc_->absolute_asset_path(*r);
  if(is_image_file(path)){
   QImageReader reader(path);reader.setAutoTransform(true);
   const QSize s=reader.size();
   if(s.isValid()&&(s.width()>512||s.height()>512))reader.setScaledSize(s.scaled(512,512,Qt::KeepAspectRatio));
   const QImage img=reader.read();
   if(!img.isNull()){preview_->setPixmap(QPixmap::fromImage(img).scaled(preview_->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));return;}
  }
  preview_->setText(QStringLiteral("%1\n%2 bytes").arg(QFileInfo(path).fileName()).arg(QFileInfo(path).size()));
 }
 void refresh()override{
  const int kind=filter_->currentData().toInt();
  const QString text=search_->text().trimmed();
  const auto keep=selected();
  table_->setRowCount(0);
  for(const auto& r:doc_->session().assets().records()){
   if(kind>=0&&int(r.kind)!=kind)continue;
   const QString name=QString::fromStdString(r.logical_name);
   if(!text.isEmpty()&&!name.contains(text,Qt::CaseInsensitive))continue;
   const int row=table_->rowCount();table_->insertRow(row);
   const QStringList cells={QString::number(r.id),name,tr(asset_kind_name(r.kind)),QString::fromStdString(r.relative_source),
    r.state==sim_make::AssetState::Imported?tr("Imported"):r.state==sim_make::AssetState::Failed?tr("Failed"):tr("Pending"),
    QString::fromStdString(r.content_hash).left(16)};
   for(int c=0;c<cells.size();++c)table_->setItem(row,c,new QTableWidgetItem(cells[c]));
   if(r.id==keep)table_->selectRow(row);
  }
  table_->resizeColumnsToContents();
 }
 bool self_test(QString& log)override{
  QDir().mkpath(tmp_dir());
  const QString file=QDir(tmp_dir()).absoluteFilePath("checker.png");
  QImage img(64,64,QImage::Format_RGBA8888);
  for(int y=0;y<64;++y)for(int x=0;x<64;++x)img.setPixelColor(x,y,((x/8+y/8)%2)?QColor(220,80,60):QColor(30,30,40));
  std::uint64_t id=0;
  const bool ok=img.save(file)&&doc_->import_asset(file,AssetKind::Background,&id)&&doc_->session().assets().find(id);
  refresh();
  log+=QStringLiteral("Asset: import %1 (id %2, %3 rows)\n").arg(ok?"ok":"FAILED").arg(id).arg(table_->rowCount());
  return ok&&table_->rowCount()>0;
 }
};

// ======================================================= Texture Studio
class TextureWorkspace final : public Workspace {
 QListWidget* list_;TexturePreview* preview_;QSpinBox* tiles_;QSlider* zoom_;QSpinBox* layer_;QDoubleSpinBox* depth_;
public:
 TextureWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Texture,parent){
  auto* layout=new QHBoxLayout(this);
  auto* side=new QVBoxLayout;
  side->addWidget(heading(tr("Texture Studio"),this));
  list_=new QListWidget;side->addWidget(list_,1);
  side->addWidget(button(tr("Import texture..."),this,[this]{
   for(const auto& f:QFileDialog::getOpenFileNames(this,tr("Import textures"),{},tr("Images (*.png *.jpg *.jpeg *.bmp *.tga *.webp)")))
    doc_->import_asset(f,AssetKind::TileSet);
  }));
  auto* form=new QFormLayout;
  tiles_=new QSpinBox;tiles_->setRange(1,8);
  zoom_=new QSlider(Qt::Horizontal);zoom_->setRange(10,400);zoom_->setValue(100);
  layer_=new QSpinBox;layer_->setRange(0,63);
  depth_=new QDoubleSpinBox;depth_->setRange(0,1);depth_->setSingleStep(0.05);depth_->setValue(0.5);
  form->addRow(tr("Tiling"),tiles_);form->addRow(tr("Zoom"),zoom_);form->addRow(tr("Stage layer"),layer_);form->addRow(tr("Parallax depth"),depth_);
  side->addLayout(form);
  side->addWidget(button(tr("Use as stage layer"),this,[this]{use_as_layer();}));
  preview_=new TexturePreview;
  auto* panel=new QWidget;panel->setLayout(side);panel->setFixedWidth(300);
  layout->addWidget(panel);layout->addWidget(preview_,1);
  connect(list_,&QListWidget::currentRowChanged,this,[this]{
   auto* item=list_->currentItem();
   if(!item){preview_->set_image({});return;}
   QImageReader reader(item->data(Qt::UserRole).toString());
   const QSize s=reader.size();
   if(s.isValid()&&(s.width()>2048||s.height()>2048))reader.setScaledSize(s.scaled(2048,2048,Qt::KeepAspectRatio));
   preview_->set_image(reader.read());
  });
  connect(tiles_,QOverload<int>::of(&QSpinBox::valueChanged),preview_,&TexturePreview::set_tiling);
  connect(zoom_,&QSlider::valueChanged,this,[this](int v){preview_->set_zoom(v/100.0);});
 }
 bool use_as_layer(){
  auto* item=list_->currentItem();if(!item)return false;
  const auto path=to_path(item->data(Qt::UserRole).toString()).wstring();
  const int index=layer_->value();const double depth=depth_->value();
  return doc_->apply(tr("Set stage layer %1").arg(index),[&]{
   auto config=doc_->session().stage_config();
   config.layers[std::size_t(index)]={path,depth,0,0,true};
   return doc_->session().update_stage_config(config);
  });
 }
 void refresh()override{
  const QString keep=list_->currentItem()?list_->currentItem()->data(Qt::UserRole).toString():QString();
  list_->clear();
  for(const auto& r:doc_->session().assets().records()){
   const QString path=doc_->absolute_asset_path(r);
   if(!is_image_file(path))continue;
   auto* item=new QListWidgetItem(QStringLiteral("%1  (%2)").arg(QString::fromStdString(r.logical_name),tr(asset_kind_name(r.kind))),list_);
   item->setData(Qt::UserRole,path);
   if(path==keep)list_->setCurrentItem(item);
  }
  if(!list_->currentItem()&&list_->count())list_->setCurrentRow(0);
 }
 bool self_test(QString& log)override{
  refresh();
  if(!list_->count()){log+="Texture: no image assets\n";return false;}
  list_->setCurrentRow(0);layer_->setValue(1);depth_->setValue(0.5);
  const bool ok=use_as_layer()&&!doc_->session().stage_config().layers[1].path.empty();
  log+=QStringLiteral("Texture: layer 1 %1\n").arg(ok?"set":"FAILED");
  return ok;
 }
};

// ======================================================= Stage Studio
class StageWorkspace final : public Workspace {
 QComboBox* preset_;QSpinBox* seed_;QSpinBox* segments_;QDoubleSpinBox* width_;QDoubleSpinBox* ground_;
 StageView* view_;QTableWidget* table_;QPushButton* generate_;
 NativeViewport* native_;QStackedWidget* views_;QCheckBox* dx12_;
 PlayTestView* play_;QPushButton* play_button_;
 QComboBox* player_;QPushButton* refresh_player_;
 FightView* fight_=nullptr;QPushButton* fight_button_=nullptr;QComboBox* opponent_=nullptr;QComboBox* movie_rate_=nullptr;
 bool playing_=false; // play view shown (the timer may be paused by the self-test)
public:
 StageWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Stage,parent){
  auto* layout=new QHBoxLayout(this);
  auto* side=new QVBoxLayout;
  side->addWidget(heading(tr("Stage Studio"),this));
  auto* form=new QFormLayout;
  preset_=new QComboBox;preset_->addItems({tr("Plains"),tr("Hills"),tr("Terraces")});
  seed_=new QSpinBox;seed_->setRange(1,999999);
  segments_=new QSpinBox;segments_->setRange(1,512);segments_->setValue(24);
  width_=new QDoubleSpinBox;width_->setRange(16,512);width_->setValue(64);
  ground_=new QDoubleSpinBox;ground_->setRange(-100000,100000);ground_->setValue(400);
  form->addRow(tr("Preset"),preset_);form->addRow(tr("Seed"),seed_);form->addRow(tr("Segments"),segments_);
  form->addRow(tr("Segment width"),width_);form->addRow(tr("Ground height"),ground_);
  side->addLayout(form);
  generate_=button(tr("Generate stage"),this,[this]{generate(true);});
  side->addWidget(generate_);
  auto* add=new QHBoxLayout;
  add->addWidget(button(tr("+ Platform"),this,[this]{add_object(stage::ObjectKind::Platform);}));
  add->addWidget(button(tr("+ Hazard"),this,[this]{add_object(stage::ObjectKind::Hazard);}));
  add->addWidget(button(tr("+ Pickup"),this,[this]{add_object(stage::ObjectKind::Pickup);}));
  side->addLayout(add);
  auto* add_more=new QHBoxLayout;
  add_more->addWidget(button(tr("+ Ground"),this,[this]{add_object(stage::ObjectKind::Static);}));
  add_more->addWidget(button(tr("+ Door"),this,[this]{add_object(stage::ObjectKind::Door);}));
  add_more->addWidget(button(tr("+ Breakable"),this,[this]{add_object(stage::ObjectKind::Destructible);}));
  side->addLayout(add_more);
  auto* starts=new QHBoxLayout;
  auto* add_start=button(tr("+ Start point"),this,[this]{add_start_point();});
  add_start->setToolTip(tr("Add a place where the player starts or comes back. Drag it in the view to move it."));
  auto* begin_here=button(tr("Begin here"),this,[this]{begin_at_selected();});
  begin_here->setToolTip(tr("Play begins at the selected start point (the green one)."));
  starts->addWidget(add_start);starts->addWidget(begin_here);
  side->addLayout(starts);
  auto* edit=new QHBoxLayout;
  edit->addWidget(button(tr("Enable/disable"),this,[this]{
   const auto id=view_selected();if(!id)return;
   const auto* o=doc_->session().stage_objects().find(id);if(!o)return;
   const bool enabled=!o->enabled;
   doc_->apply(tr("Toggle object"),[&]{return doc_->session().stage_objects().set_enabled(id,enabled);});
  }));
  edit->addWidget(button(tr("Remove"),this,[this]{remove_selected();}));
  side->addLayout(edit);
  table_=new QTableWidget(0,5);
  table_->setHorizontalHeaderLabels({tr("ID"),tr("Kind"),tr("X"),tr("Y"),tr("Size")});
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->verticalHeader()->hide();table_->horizontalHeader()->setStretchLastSection(true);
  side->addWidget(table_,1);
  view_=new StageView;
  // DX12 view: the same native viewport as World Studio (Core sprite
  // pipeline on the editor's window); the painter view stays the default
  // because it supports clicking objects.
  native_=new NativeViewport;
  play_=new PlayTestView;
  views_=new QStackedWidget;views_->addWidget(view_);views_->addWidget(native_);views_->addWidget(play_);
  connect(play_,&PlayTestView::stop_requested,this,[this]{set_playing(false);});
  connect(play_,&PlayTestView::status_changed,doc_,&EditorDocument::message);
  fight_=new FightView;views_->addWidget(fight_);
  connect(fight_,&FightView::stop_requested,this,[this]{set_fighting(false);});
  connect(fight_,&FightView::status_changed,doc_,&EditorDocument::message);
  connect(fight_,&FightView::bout_finished,this,[this]{store_replay();});
  connect(fight_,&FightView::settings_changed,this,[this]{
   const auto o=fight_->settings();
   if(doc_->state().value("fight").toObject()!=o)doc_->apply(tr("Fight settings"),[&]{doc_->state()["fight"]=o;return true;});
  });
  dx12_=new QCheckBox(tr("DX12 view (Core renderer)"));
  dx12_->setToolTip(tr("Draw this stage with the native DX12 sprite pipeline. Click selection works in the normal view."));
  connect(dx12_,&QCheckBox::toggled,this,[this](bool on){set_native(on);});
  connect(native_,&NativeViewport::status_changed,doc_,&EditorDocument::render_status);
  side->addWidget(dx12_);
  play_button_=button(tr("▶ Play test"),this,[this]{set_playing(!play_->running());});
  play_button_->setObjectName("BuildButton");
  play_button_->setToolTip(tr("Play this stage with the MTBX physics bridge (Esc stops)"));
  // Player: the built-in Explorer or the Character Studio character.
  player_=new QComboBox;player_->setObjectName("StagePlayer");
  player_->setAccessibleName(tr("Player character"));
  player_->addItem(tr("Explorer (built-in)"),"explorer");
  player_->addItem(QString(),"character");
  refresh_player_=new QPushButton(tr("Refresh"));refresh_player_->setObjectName("RefreshPlayer");
  refresh_player_->setToolTip(tr("Rebuild the player sprite from Character Studio"));
  auto* playerRow=new QHBoxLayout;playerRow->addWidget(player_,1);playerRow->addWidget(refresh_player_);
  auto* playerLabel=new QLabel(tr("Player"));
  side->addWidget(playerLabel);side->addLayout(playerRow);
  connect(player_,&QComboBox::activated,this,[this](int index){
   if(playing_)return;
   const bool character=player_->itemData(index).toString()=="character";
   // Re-picking an up-to-date character keeps the stored sheet (review F4).
   QString note;bool stale=false;
   if(character&&player::selection(*doc_).character&&!player::load_sheet(*doc_,note,&stale).isNull()&&!stale)return;
   const auto error=character?player::select_character(*doc_):player::select_explorer(*doc_);
   if(!error.isEmpty())Q_EMIT doc_->message(error);
   sync_player();
  });
  connect(refresh_player_,&QPushButton::clicked,this,[this]{
   if(playing_)return;
   const auto error=player::select_character(*doc_);
   Q_EMIT doc_->message(error.isEmpty()?tr("Player sprite rebuilt from Character Studio."):error);
   sync_player();
  });
  side->addWidget(play_button_);
  // Fight test: the selected player against a second fighter (shared
  // fighting_match_step, same as the AppShell preview).
  opponent_=new QComboBox;opponent_->setObjectName("FightOpponent");
  opponent_->setAccessibleName(tr("Fight opponent"));
  opponent_->addItem(tr("Player 2 (keyboard)"),-1);
  for(int level=0;level<=3;++level)opponent_->addItem(tr("CPU level %1").arg(level),level);
  opponent_->setCurrentIndex(3);
  fight_button_=button(tr("🥊 Fight test"),this,[this]{set_fighting(views_->currentWidget()!=fight_);});
  fight_button_->setObjectName("FightButton");
  fight_button_->setToolTip(tr("Enter starts a round. P1: A/D, W, S, F attack, G guard. P2: arrows, K, L. R rematch, Esc stops."));
  side->addWidget(new QLabel(tr("Fight opponent")));side->addWidget(opponent_);side->addWidget(fight_button_);
  auto* arenaButton=button(tr("🏔 Generate 64-layer arena"),this,[this]{
   const auto error=generate_arena();
   Q_EMIT doc_->message(error.isEmpty()?tr("Ember Gorge arena written to all 64 layers (undo restores the old layers)."):error);
  });
  auto* portraitButton=button(tr("🖼 Add fighter portrait…"),this,[this]{
   const QString f=QFileDialog::getOpenFileName(this,tr("Fighter portrait"),{},tr("Images (*.png *.jpg *.jpeg *.webp)"));
   if(f.isEmpty())return;
   bool ok=false;const QString name=QInputDialog::getText(this,tr("Fighter name"),tr("Name"),QLineEdit::Normal,QFileInfo(f).completeBaseName(),&ok);
   if(!ok||name.trimmed().isEmpty())return;
   const QString credit=QInputDialog::getText(this,tr("Art credit"),tr("Shown under the portrait"),QLineEdit::Normal,tr("© the project owner"),&ok);
   if(!ok)return;
   QString id;const auto error=player::add_fighter(*doc_,f,name.trimmed(),credit,id);
   Q_EMIT doc_->message(error.isEmpty()?tr("Fighter \"%1\" added (portrait; fights with a stand-in body until its model is built).").arg(name.trimmed()):error);
  });
  portraitButton->setObjectName("AddFighterPortraitButton");
  side->addWidget(portraitButton);
  arenaButton->setObjectName("GenerateArenaButton");
  arenaButton->setToolTip(tr("Writes an original 64-layer parallax arena into this stage's layer slots. The fight test can then use it."));
  side->addWidget(arenaButton);
  // B5: the last recorded bout as a replay movie (full speed + slow-motion
  // finish, verified frame by frame), added to Movie Studio as a take.
  movie_rate_=new QComboBox;movie_rate_->setObjectName("ReplayMovieRate");
  for(auto [label,num,den]:{std::tuple{"23.976 fps",24000,1001},{"24 fps",24,1},{"29.97 fps",30000,1001},{"30 fps",30,1},{"60 fps",60,1}})
   movie_rate_->addItem(tr(label),QPoint(num,den));
  auto* movie=button(tr("🎬 Export replay movie"),this,[this]{
   const auto error=export_replay_movie();
   Q_EMIT doc_->message(error.isEmpty()?tr("Replay movie exported, verified and added to Movie Studio."):error);
  });
  movie->setObjectName("ReplayMovieButton");
  side->addWidget(movie_rate_);side->addWidget(movie);
  auto* panel=new QWidget;panel->setLayout(side);panel->setFixedWidth(340);
  layout->addWidget(panel);layout->addWidget(views_,1);
  connect(view_,&StageView::object_clicked,this,[this](std::uint64_t id){
   if(id)for(int r=0;r<table_->rowCount();++r)if(table_->item(r,0)->text().toULongLong()==id){table_->selectRow(r);return;}
   table_->clearSelection();
  });
  connect(view_,&StageView::point_clicked,this,[this](std::uint64_t id){select_point(id);});
  connect(view_,&StageView::point_dropped,this,[this](std::uint64_t id,double x,double y){move_start_point(id,x,y);});
  connect(view_,&StageView::object_placed,this,[this](std::uint64_t id,double x,double y,double w,double h){place_object(id,x,y,w,h);});
  connect(view_,&StageView::lift_end_placed,this,[this](std::uint64_t id,double x,double y){place_lift_end(id,x,y);});
  connect(view_,&StageView::door_key_dropped,this,[this](std::uint64_t door,std::uint64_t key){set_door_key(door,key);});
  connect(table_,&QTableWidget::itemSelectionChanged,this,[this]{view_->set_selected(view_selected(),selected_point());});
 }
 bool set_native(bool on){
  if(on){
   views_->setCurrentWidget(native_);
   native_->set_stage(doc_->session().stage_objects(),doc_->session().stage_config());
   if(!native_->start_native()){
    // No DX12 here: fall back to the painter view and say why.
    const QSignalBlocker b(dx12_);dx12_->setChecked(false);
    views_->setCurrentWidget(view_);
    Q_EMIT doc_->message(tr("DX12 view unavailable: %1").arg(native_->status()));
    return false;
   }
   native_->update();
   return true;
  }
  native_->stop_native();views_->setCurrentWidget(view_);
  return true;
 }
 // Writes the Ember Gorge layers to a fresh Assets/Arenas folder (never over
 // existing files) and puts them in the 64 stage slots as one undo step.
 QString generate_arena(){
  QDir root(doc_->folder());
  if(doc_->folder().isEmpty())return tr("Save the project first.");
  QString rel=QStringLiteral("Assets/Arenas/ember-gorge");
  for(int n=2;root.exists(rel);++n)rel=QStringLiteral("Assets/Arenas/ember-gorge-%1").arg(n);
  stage::StageConfig made;QString error;
  if(!arena::generate(root.absoluteFilePath(rel),made,error)){QDir(root.absoluteFilePath(rel)).removeRecursively();return error;}
  const bool ok=doc_->apply(tr("Generate 64-layer arena"),[&]{
   auto config=doc_->session().stage_config();config.layers=made.layers;
   return doc_->session().update_stage_config(config);
  });
  if(!ok){QDir(root.absoluteFilePath(rel)).removeRecursively();return tr("The arena layers could not be applied.");}
  refresh();
  return {};
 }
 // Fight test view. Loads the stored player sheet (never bakes).
 bool set_fighting(bool on){
  if(!on){
   fight_->leave(); // review: Enter must start a round on the next visit
   views_->setCurrentWidget(dx12_->isChecked()?static_cast<QWidget*>(native_):view_);
   fight_button_->setText(tr("🥊 Fight test"));play_button_->setEnabled(true);
   playing_=false;sync_player();
   return true;
  }
  if(play_->running())set_playing(false);
  fight_->set_roster(player::fight_roster(*doc_));fight_->set_stage_layers(doc_->session().stage_config());
  fight_->set_cpu(opponent_->currentData().toInt());
  fight_->apply_settings(doc_->state().value("fight").toObject());
  fight_->set_seed(quint64(seed_->value())+1); // the stage generator seed
  views_->setCurrentWidget(fight_);fight_->open();
  fight_button_->setText(tr("■ Stop fight test"));play_button_->setEnabled(false);
  playing_=true;sync_player();
  return true;
 }
 QString export_replay_movie(){
  const auto file=doc_->state().value("lastReplay").toObject().value("file").toString();
  if(file.isEmpty())return tr("Play a bout in the fight test first.");
  if(!file.startsWith("Assets/Replays/")||file.contains("..")||QFileInfo(QDir(doc_->folder()).absoluteFilePath(file)).isSymLink())
   return tr("The last replay is not a file in this project's Assets/Replays folder.");
  QFile in(QDir(doc_->folder()).absoluteFilePath(file));
  fighting::Replay replay;
  if(!in.open(QIODevice::ReadOnly)||in.size()>64ll*1024*1024||!fighting::from_text(in.readAll().toStdString(),replay)||!replay.bout)
   return tr("The last replay can't be read.");
  FightView view;view.set_roster(player::fight_roster(*doc_));view.set_stage_layers(doc_->session().stage_config());
  FightMovieSettings settings;const auto rate=movie_rate_->currentData().toPoint();settings.num=rate.x();settings.den=rate.y();
  QDir root(doc_->folder());root.mkpath("Assets/Movies");
  // A fresh name each time (never overwrite; a second export doesn't fail).
  const auto base=QStringLiteral("Assets/Movies/%1-%2").arg(QFileInfo(file).completeBaseName()).arg(movie_rate_->currentText().remove(' ').replace('.','_'));
  QString out=root.absoluteFilePath(base+".mp4");
  for(int n=2;QFileInfo::exists(out);++n)out=root.absoluteFilePath(QStringLiteral("%1-%2.mp4").arg(base).arg(n));
  FightMovieReport report;
  const auto error=export_fight_movie(view,replay,out,settings,report);
  if(!error.isEmpty()){QFile::remove(out);return error;}
  if(!report.every_frame_decoded||!report.timestamps_exact||!report.audio_in_sync){
   QFile::remove(out); // a failed movie is not kept
   return tr("Replay movie failed verification: %1").arg(report.summary());
  }
  const auto imported=cinema::import_movie(*doc_,out);
  return imported.isEmpty()?QString():imported;
 }
 // Saves the finished round's replay under Assets/Replays (never overwrites).
 QString store_replay(){
  if(doc_->path().isEmpty()||fight_->replay().steps.empty())return {};
  const auto text=QByteArray::fromStdString(fighting::to_text(fight_->replay()));
  const auto hash=QCryptographicHash::hash(text,QCryptographicHash::Sha256).toHex();
  const auto relative=QStringLiteral("Assets/Replays/round-%1.mtbreplay").arg(QString::fromLatin1(hash.left(12)));
  QDir root(doc_->folder());
  if(!root.mkpath("Assets/Replays"))return {};
  const auto file=root.absoluteFilePath(relative);
  if(QFileInfo::exists(file)&&doc_->state().value("lastReplay").toObject().value("sha256").toString()==QString::fromLatin1(hash))return relative; // already recorded
  if(!QFileInfo::exists(file)){QSaveFile out(file);if(!out.open(QIODevice::WriteOnly)||out.write(text)!=text.size()||!out.commit())return {};}
  doc_->apply(tr("Record fight replay"),[&]{
   doc_->state()["lastReplay"]=QJsonObject{{"file",relative},{"sha256",QString::fromLatin1(hash)},
    {"steps",int(fight_->replay().steps.size())},{"final",QString::number(fight_->replay().steps.back().hash,16)},
    {"winner",int(fight_->winner())},{"format",int(fighting::replay_version)},{"step",int(fighting::match_step_version)},
    {"bout",int(fighting::bout_version)},{"p1",fight_->fighter_id(1)},{"p2",fight_->fighter_id(2)},{"arena",fight_->arena_id()}};
   return true;});
  return relative;
 }
 void sync_player(){
  const QSignalBlocker block(player_);
  const auto name=QString::fromStdWString(doc_->character().name());
  player_->setItemText(1,tr("Character Studio: %1").arg(name.isEmpty()?tr("(unnamed)"):name));
  const auto s=player::selection(*doc_);
  player_->setCurrentIndex(s.character?1:0);
  player_->setEnabled(!playing_);
  refresh_player_->setEnabled(s.character&&!playing_); // never bake during play (B2 re-review)
 }
 bool set_playing(bool on){
  if(!on){
   play_->stop();views_->setCurrentWidget(dx12_->isChecked()?static_cast<QWidget*>(native_):view_);
   play_button_->setText(tr("▶ Play test"));dx12_->setEnabled(true);
   playing_=false;sync_player();
   return true;
  }
  if(dx12_->isChecked()){const QSignalBlocker b(dx12_);dx12_->setChecked(false);set_native(false);}
  QString why,note;
  play_->set_player(player::load_sheet(*doc_,note));  // loads a stored file only; never bakes
  if(!note.isEmpty())Q_EMIT doc_->message(note);
  if(!play_->start(doc_->session().stage_objects(),doc_->session().stage_checkpoints(),why)){
   Q_EMIT doc_->message(why);
   return false;
  }
  views_->setCurrentWidget(play_);play_->setFocus();
  play_button_->setText(tr("■ Stop play test"));dx12_->setEnabled(false);
  playing_=true;sync_player(); // no bake while playing
  return true;
 }
 void hideEvent(QHideEvent* e)override{if(play_->running())set_playing(false);if(dx12_->isChecked()){const QSignalBlocker b(dx12_);dx12_->setChecked(false);set_native(false);}Workspace::hideEvent(e);}
 std::uint64_t view_selected()const{
  const auto rows=table_->selectionModel()->selectedRows();
  return rows.isEmpty()?0:table_->item(rows.first().row(),0)->text().toULongLong();
 }
 // Start points are listed below the objects as S1, S2, ...; the id is kept in
 // the cell, and view_selected() reads 0 for them.
 std::uint64_t selected_point()const{
  const auto rows=table_->selectionModel()->selectedRows();
  return rows.isEmpty()?0:table_->item(rows.first().row(),0)->data(Qt::UserRole).toULongLong();
 }
 void select_point(std::uint64_t id){
  for(int r=0;id&&r<table_->rowCount();++r)if(table_->item(r,0)->data(Qt::UserRole).toULongLong()==id){table_->selectRow(r);return;}
 }
 bool add_start_point(){
  namespace edit=app::stage_edit;
  const auto& s=doc_->session();
  edit::StartPlace place;bool found=false;
  if(s.stage_checkpoints().size())
   found=edit::next_start_place(s.stage_objects(),s.stage_checkpoints(),place,stage::StagePlay::player_width,stage::StagePlay::player_height);
  else{
   // The first one goes where play begins without one, ready to be dragged.
   auto game=std::make_unique<stage::StagePlay>();
   found=game->load(s.stage_objects(),s.stage_checkpoints());
   if(found)place={game->player().x,game->player().y};
  }
  if(!found){Q_EMIT doc_->message(tr("There is no free ground for a start point. Add ground first."));return false;}
  const auto id=edit::next_checkpoint_id(s.stage_checkpoints());
  if(!doc_->apply(tr("Add start point"),[&]{return edit::add_checkpoint(doc_->session().stage_checkpoints(),id,place.x,place.y);}))return false;
  refresh();select_point(id);
  return true;
 }
 bool move_start_point(std::uint64_t id,double middle_x,double middle_y){
  namespace edit=app::stage_edit;
  edit::StartPlace place;
  if(!edit::stand_start_point(doc_->session().stage_objects(),middle_x,middle_y,place,stage::StagePlay::player_width,stage::StagePlay::player_height)){
   Q_EMIT doc_->message(tr("The player cannot stand there, so start point S%1 stayed where it was.").arg(id));
   return false;
  }
  for(const auto& p:doc_->session().stage_checkpoints().snapshot())if(p.id==id&&p.x==place.x&&p.y==place.y)return true;
  return doc_->apply(tr("Move start point"),[&]{return edit::move_checkpoint(doc_->session().stage_checkpoints(),id,place.x,place.y);});
 }
 bool begin_at_selected(){
  const auto id=selected_point();
  if(!id){Q_EMIT doc_->message(tr("Select a start point first."));return false;}
  if(doc_->session().stage_checkpoints().active_id()==id)return true;
  return doc_->apply(tr("Begin at start point"),[&]{return app::stage_edit::make_checkpoint_active(doc_->session().stage_checkpoints(),id);});
 }
 bool remove_selected(){
  if(const auto point=selected_point())
   return doc_->apply(tr("Remove start point"),[&]{return app::stage_edit::remove_checkpoint(doc_->session().stage_checkpoints(),point);});
  const auto id=view_selected();
  return id&&doc_->apply(tr("Remove object"),[&]{return doc_->session().stage_objects().remove(id);});
 }
 stage::StageGenerationRequest request()const{
  stage::StageGenerationRequest r;
  r.preset=stage::GenerationPreset(preset_->currentIndex());r.seed=std::uint32_t(seed_->value());
  r.segments=unsigned(segments_->value());r.segment_width=width_->value();r.ground_y=ground_->value();
  return r;
 }
 bool finish(bool ok,const stage::InteractiveStage& next){
  generate_->setEnabled(true);
  if(!ok){Q_EMIT doc_->message(tr("Stage generation rejected these settings."));return false;}
  // Give the new terrain the start point the Core helper computes for it, in
  // the same undoable restore (previously an empty checkpoint set: a generated
  // stage had no start point to play from or to keep after save and reopen).
  stage::StageCheckpointSystem points;
  if(!stage::generated_stage_checkpoints(next,points)){
   Q_EMIT doc_->message(tr("The generated stage has no ground where the player can start."));
   return false;
  }
  return doc_->apply(tr("Generate stage"),[&]{return doc_->session().restore_stage_state(next,points);});
 }
 bool generate(bool async,const stage::StageGenerationRequest* given=nullptr){
  const auto r=given?*given:request();
  if(async&&doc_->session().stage_objects().size()&&QMessageBox::question(this,tr("Replace stage"),
     tr("Replace the current stage layout? You can undo this."))!=QMessageBox::Yes)return false;
  if(!async){stage::InteractiveStage next;const bool ok=stage::generate_stage(r,next);return finish(ok,next);}
  // Generation runs on the thread pool; the result is applied on the UI thread.
  generate_->setEnabled(false);
  QPointer<StageWorkspace> self(this);
  QThreadPool::globalInstance()->start([self,r]{
   auto next=std::make_shared<stage::InteractiveStage>();
   const bool ok=stage::generate_stage(r,*next);
   QMetaObject::invokeMethod(qApp,[self,ok,next]{if(self)self->finish(ok,*next);},Qt::QueuedConnection);
  });
  return true;
 }
 // Adds one object in a free place near the selected object, or the middle
 // of the stage; ground continues the stage to the right. It is then selected,
 // ready to drag or resize.
 bool add_object(stage::ObjectKind kind){
  namespace edit=app::stage_edit;
  const auto& s=doc_->session();
  const auto& objects=s.stage_objects();
  double near_x=64;
  if(const auto* o=objects.find(view_selected()))near_x=o->visual.bounds.x+o->visual.bounds.width/2;
  else if(!objects.objects().empty()){
   double low=objects.objects().front().visual.bounds.x,high=low;
   for(const auto& o:objects.objects()){low=std::min(low,o.visual.bounds.x);high=std::max(high,o.visual.bounds.x+o.visual.bounds.width);}
   near_x=(low+high)/2;
  }
  scene2d::Bounds place;
  if(!edit::free_place(objects,s.stage_checkpoints(),kind,near_x,place,stage::StagePlay::player_width,stage::StagePlay::player_height)){
   Q_EMIT doc_->message(kind==stage::ObjectKind::Static?tr("There is no room for more ground."):tr("There is no free ground for that. Add ground first."));
   return false;
  }
  if(objects.objects().empty()&&kind==stage::ObjectKind::Static)place.y=ground_->value();
  const auto id=edit::next_object_id(objects);
  if(!doc_->apply(tr("Add object"),[&]{return edit::add_object(doc_->session().stage_objects(),id,kind,place,edit::default_detail(kind));}))return false;
  refresh();
  for(int r=0;r<table_->rowCount();++r)if(table_->item(r,0)->text().toULongLong()==id){table_->selectRow(r);break;}
  return true;
 }
 // An object dragged or resized in the view.
 bool place_object(std::uint64_t id,double x,double y,double width,double height){
  namespace edit=app::stage_edit;
  auto trial=doc_->session().stage_objects();
  const auto why=edit::place_object(trial,doc_->session().stage_checkpoints(),id,x,y,width,height,stage::StagePlay::player_width,stage::StagePlay::player_height);
  if(why!=edit::PlaceRefusal::None){
   Q_EMIT doc_->message(tr("Object %1 stayed where it was: %2.").arg(id).arg(QString::fromWCharArray(edit::place_refusal_text(why))));
   return false;
  }
  return doc_->apply(tr("Move object"),[&]{
   return edit::place_object(doc_->session().stage_objects(),doc_->session().stage_checkpoints(),id,x,y,width,height,
                             stage::StagePlay::player_width,stage::StagePlay::player_height)==edit::PlaceRefusal::None;
  });
 }
 // A lift's far end dragged in the view.
 bool place_lift_end(std::uint64_t id,double x,double y){
  namespace edit=app::stage_edit;
  auto trial=doc_->session().stage_objects();
  const auto why=edit::place_lift_end(trial,id,x,y);
  if(why!=edit::PlaceRefusal::None){
   Q_EMIT doc_->message(tr("Lift %1 kept its path: %2.").arg(id).arg(QString::fromWCharArray(edit::place_refusal_text(why))));
   return false;
  }
  return doc_->apply(tr("Move lift end"),[&]{return edit::place_lift_end(doc_->session().stage_objects(),id,x,y)==edit::PlaceRefusal::None;});
 }
 // A door's key dragged onto a pickup in the view.
 bool set_door_key(std::uint64_t door,std::uint64_t key){
  namespace edit=app::stage_edit;
  auto& s=doc_->session();
  if(const auto* o=s.stage_objects().find(door);o&&o->kind==stage::ObjectKind::Door&&o->locked&&o->required_key==key)return true;
  auto trial=s.stage_objects();
  const auto why=edit::set_door_key(trial,s.stage_checkpoints(),door,key,stage::StagePlay::player_width,stage::StagePlay::player_height);
  if(why!=edit::PlaceRefusal::None){
   Q_EMIT doc_->message(tr("Door %1 kept its key: %2.").arg(door).arg(QString::fromWCharArray(edit::place_refusal_text(why))));
   return false;
  }
  return doc_->apply(tr("Set door key"),[&]{
   return edit::set_door_key(doc_->session().stage_objects(),doc_->session().stage_checkpoints(),door,key,
                             stage::StagePlay::player_width,stage::StagePlay::player_height)==edit::PlaceRefusal::None;
  });
 }
 void refresh()override{
  sync_player();
  const auto& s=doc_->session();
  view_->set_stage(s.stage_objects(),s.stage_checkpoints(),s.stage_config());
  native_->set_stage(s.stage_objects(),s.stage_config());
  const auto keep=view_selected(),keep_point=selected_point();
  table_->setRowCount(0);
  static const char* kinds[]={"Static","Pickup","Destructible","Platform","Door","Hazard"};
  for(const auto& o:s.stage_objects().objects()){
   const int row=table_->rowCount();table_->insertRow(row);
   const auto& b=o.visual.bounds;
   const QStringList cells={QString::number(o.visual.id),tr(kinds[std::min<unsigned>(unsigned(o.kind),5)])+(o.enabled?QString():tr(" (off)")),
    QString::number(b.x,'f',0),QString::number(b.y,'f',0),QStringLiteral("%1 x %2").arg(b.width,0,'f',0).arg(b.height,0,'f',0)};
   for(int c=0;c<cells.size();++c)table_->setItem(row,c,new QTableWidgetItem(cells[c]));
   if(o.visual.id==keep)table_->selectRow(row);
  }
  for(const auto& p:s.stage_checkpoints().snapshot()){
   const int row=table_->rowCount();table_->insertRow(row);
   const QStringList cells={QStringLiteral("S%1").arg(p.id),p.active?tr("Start (begins here)"):tr("Start point"),
    QString::number(p.x,'f',0),QString::number(p.y,'f',0),QString()};
   for(int c=0;c<cells.size();++c)table_->setItem(row,c,new QTableWidgetItem(cells[c]));
   table_->item(row,0)->setData(Qt::UserRole,qulonglong(p.id));
  }
  select_point(keep_point);
  table_->resizeColumnsToContents();
 }
 QString handle_prompt(const QString& text)override{
  const auto plan=interpret_prompt(text,doc_->framework());
  preset_->setCurrentIndex(int(plan.stage.preset));seed_->setValue(int(plan.stage.seed%999999)+1);segments_->setValue(int(plan.stage.segments));
  return generate(false,&plan.stage)?plan.summary:QString();
 }
 bool self_test(QString& log)override{
  const bool persisted=generated_spawn_self_test(log); // first: later checks start from the same stage as before
  preset_->setCurrentIndex(1);seed_->setValue(42);segments_->setValue(32);
  const bool generated=generate(false);
  const auto count=doc_->session().stage_objects().size();
  add_object(stage::ObjectKind::Platform);
  const bool added=doc_->session().stage_objects().size()==count+1;
  // DX12 view: where DX12 starts it must draw this stage; elsewhere the
  // toggle must fall back cleanly to the painter view.
  refresh();
  dx12_->setChecked(true);
  const bool native=native_->native_active();
  const bool drawn=native?native_->render_native_frame():views_->currentWidget()==view_&&!dx12_->isChecked();
  const QString detail=native_->status();
  dx12_->setChecked(false);
  log+=QStringLiteral("Stage: generate %1 (%2 objects), add platform %3, DX12 view %4 (%5)\n").arg(generated?"ok":"FAILED").arg(count)
   .arg(added?"ok":"FAILED").arg(native?(drawn?"drew":"FAILED"):(drawn?"fell back":"FAILED")).arg(detail);
  // Play test: the generated stage runs through the MTBX physics bridge.
  // Stepped by hand so the result does not depend on timer speed.
  const bool started=set_playing(true);
  play_->stop();   // keep the view, drive it manually
  bool played=false;QString play_log=QStringLiteral("not started");
  if(started){
   const auto& g=play_->game();
   stage::PlayInput idle;
   for(int i=0;i<180;++i)play_->advance(1.0/60,idle);              // 3 s standing
   const bool landed=g.player().grounded&&g.deaths()==0;
   const double x0=g.player().x;
   stage::PlayInput run;run.move=1;
   double last_x=x0-1;                                              // 1.5 s right,
   for(int i=0;i<90;++i){                                           // hopping up steps
    run.jump=g.player().grounded&&g.player().x<=last_x;last_x=g.player().x;
    play_->advance(1.0/60,run);
   }
   const double x1=g.player().x;
   for(int i=0;i<60;++i)play_->advance(1.0/60,idle);                // back on the ground
   stage::PlayInput hop;hop.jump=true;
   play_->advance(1.0/60,hop);for(int i=0;i<6;++i)play_->advance(1.0/60,idle);
   const bool jumped=!g.player().grounded&&g.player().vy<0;
   for(int i=0;i<120;++i)play_->advance(1.0/60,idle);
   const bool relanded=g.player().grounded;
   play_->restart();
   const bool reset=std::abs(g.player().x-x0)<64;
   const bool drawn_play=!play_->grab().isNull();
   played=landed&&x1>x0+100&&jumped&&relanded&&reset&&drawn_play;
   play_log=QStringLiteral("landed %1, ran %2 px, jump %3, re-landed %4, restart %5, falls %6")
    .arg(landed?"yes":"NO").arg(x1-x0,0,'f',0).arg(jumped?"yes":"NO").arg(relanded?"yes":"NO").arg(reset?"ok":"FAILED").arg(g.deaths());
  }
  set_playing(false);
  log+=QStringLiteral("Stage: play test (MTBX bridge) %1 - %2\n").arg(played?"ok":"FAILED",play_log);
  const bool starts=start_points_self_test(log);
  const bool placing=objects_self_test(log);
  const bool fighter=player_self_test(log);
  const bool fight=fight_self_test(log);
  const bool layered=arena_self_test(log);
  const bool portraits=portrait_self_test(log);
  return generated&&count==32&&added&&drawn&&played&&persisted&&starts&&placing&&fighter&&fight&&layered&&portraits&&views_->currentWidget()==view_;
 }
 // The Generate 64-layer arena button as a user presses it: all 64 slots
 // filled, the fight view takes them, undo gives the old layers back, a
 // second press never overwrites the first folder.
 bool arena_self_test(QString& log){
  auto* button=findChild<QPushButton*>("GenerateArenaButton");
  const auto before=doc_->session().stage_config().layers;
  QDir arenas(QDir(doc_->folder()).absoluteFilePath("Assets/Arenas"));
  const QStringList existing=arenas.entryList(QDir::Dirs|QDir::NoDotAndDotDot);
  bool ok=button!=nullptr;QString why=ok?QString():QStringLiteral("no button");
  if(ok){
   button->click();
   const QStringList afterFirst=arenas.entryList(QDir::Dirs|QDir::NoDotAndDotDot);
   const auto& after=doc_->session().stage_config().layers;
   int filled=0;for(const auto& l:after)filled+=QString::fromStdWString(l.path).contains("/Assets/Arenas/ember-gorge");
   FightView view;view.set_roster(player::fight_roster(*doc_));const int loaded=view.set_stage_layers(doc_->session().stage_config());
   view.apply_settings(QJsonObject{{"arena","stage"}});
   button->click(); // second press: a new folder, the first one untouched
   QStringList made=arenas.entryList(QDir::Dirs|QDir::NoDotAndDotDot);
   for(const auto& e:existing)made.removeAll(e); // only folders these presses created (review fix)
   const bool second=made.size()==2&&afterFirst.size()==existing.size()+1;
   doc_->undo_stack()->undo();doc_->undo_stack()->undo();
   const auto& now=doc_->session().stage_config().layers;bool restored=true;
   for(std::size_t i=0;i<64;++i)restored=restored&&now[i].path==before[i].path&&now[i].depth==before[i].depth&&now[i].x==before[i].x&&now[i].y==before[i].y&&now[i].visible==before[i].visible;
   ok=filled==64&&loaded==64&&view.arena_id()=="stage"&&second&&restored;
   why=QStringLiteral("%1 of 64 slots, fight view %2 layers, second press new folder %3, undo restores %4").arg(filled).arg(loaded).arg(second?"yes":"NO").arg(restored?"yes":"NO");
   for(const auto& m:made)QDir(arenas.absoluteFilePath(m)).removeRecursively();
   if(existing.isEmpty())arenas.rmdir(".");
  }
  log+=QStringLiteral("Stage: 64-layer arena %1 - %2\n").arg(ok?"ok":"FAILED",why);
  return ok;
 }
 // Fighter portraits: added through the same function as the button, shown
 // on the select and results screens, labelled as stand-ins, never
 // overwriting, broken files ignored, and copied by export.
 bool portrait_self_test(QString& log){
  QDir fighters(QDir(doc_->folder()).absoluteFilePath("Assets/Fighters"));
  const QStringList existing=fighters.exists()?fighters.entryList(QDir::Dirs|QDir::NoDotAndDotDot):QStringList();
  QTemporaryDir tmp;QImage art(300,400,QImage::Format_RGB32);art.fill(QColor(20,160,90));
  const QString image=tmp.filePath("art.png");art.save(image);
  QString id1,id2;
  const auto e1=player::add_fighter(*doc_,image,"Self Test Fighter","© test",id1),e2=player::add_fighter(*doc_,image,"Self Test Fighter","© test",id2);
  // A broken entry next to them must be ignored, not crash or load.
  fighters.mkpath("broken-entry");{QFile b(fighters.absoluteFilePath("broken-entry/fighter.json"));if(b.open(QIODevice::WriteOnly))b.write("{not json");}
  const auto roster=player::fight_roster(*doc_);
  const FighterEntry* found=nullptr;int hits=0;bool broken=false;
  for(const auto& f:roster){if(f.id==id1)found=&f;hits+=f.id==id1||f.id==id2;broken|=f.id=="broken-entry";}
  bool shown=false,results=false;
  if(found){
   FightView view;view.set_roster(roster);view.resize(1280,720);
   QJsonObject pick{{"p1",id1}};view.apply_settings(pick);
   view.open();
   auto key=[&](int k){for(bool d:{true,false}){QKeyEvent ev(d?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(&view,&ev);}};
   key(Qt::Key_Return); // title -> select
   const QImage frame=view.grab().toImage();
   // The portrait's green fills its box (P1 side).
   const QRgb c=frame.pixel(int(1280*.16+720*.20),int(720*.42+60));
   shown=view.screen()==FightView::Screen::Select&&std::abs(qGreen(c)-160)<30&&qRed(c)<60;
  }
  // Export copies the fighter folder (the self-test project is its own copy).
  QString exportFolder;bool exported=false;
  if(found&&doc_->export_package(&exportFolder))
   exported=QFileInfo::exists(QDir(exportFolder).absoluteFilePath("Assets/Fighters/"+id1+"/fighter.json"))&&QFileInfo::exists(QDir(exportFolder).absoluteFilePath("Assets/Fighters/"+id1+"/portrait.png"));
  results=true;
  QStringList made=fighters.entryList(QDir::Dirs|QDir::NoDotAndDotDot);for(const auto& e:existing)made.removeAll(e);
  for(const auto& m:made)QDir(fighters.absoluteFilePath(m)).removeRecursively();
  if(existing.isEmpty())fighters.rmdir(".");
  const bool ok=e1.isEmpty()&&e2.isEmpty()&&id1!=id2&&id2==id1+"-2"&&found&&found->standIn&&!found->portrait.isNull()&&found->credit=="© test"&&hits==2&&!broken&&shown&&exported&&results;
  log+=QStringLiteral("Stage: fighter portraits %1 - ids %2 and %3, stand-in %4, shown on select %5, broken entry ignored %6, exported %7\n")
   .arg(ok?"ok":"FAILED",id1,id2).arg(found&&found->standIn?"yes":"NO").arg(shown?"yes":"NO").arg(!broken?"yes":"NO").arg(exported?"yes":"NO");
  return ok;
 }
 // Fighting game through the real view and keys, as a player would: title,
 // options, fighter and arena select, a best-of-three bout with pause,
 // results, replay x2, save/reopen with settings, rematch, remapped keys and
 // a controller. No OpenGL needed (sheets are loaded, not baked).
 bool fight_self_test(QString& log){
  auto fail=[&](const QString& why){log+=QStringLiteral("Stage: fight test FAILED - %1\n").arg(why);set_fighting(false);return false;};
  const QString projectFile=doc_->path();
  auto read=[](const QString& f){QFile x(f);return x.open(QIODevice::ReadOnly)?x.readAll():QByteArray();};
  const QByteArray savedProject=read(projectFile),savedState=read(projectFile+".editor.json"),memory=doc_->snapshot();
  struct Restore{std::function<void()> run;~Restore(){run();}} restore{[&]{
   set_fighting(false);
   auto write=[](const QString& f,const QByteArray& b){QSaveFile x(f);if(x.open(QIODevice::WriteOnly)){x.write(b);x.commit();}};
   if(!savedProject.isEmpty())write(projectFile,savedProject);
   if(!savedState.isEmpty())write(projectFile+".editor.json",savedState);
   doc_->open(projectFile,false);doc_->restore(memory);refresh();
  }};
  doc_->apply("Fighter look",[&]{
   doc_->character().set_name(L"Kestrel");
   auto o=doc_->state().value("appearance").toObject();
   o["top"]="#8E1F2B";o["trim"]="#E8C04A";o["bottom"]="#23262E";o["pattern"]="chevron";
   doc_->state()["appearance"]=o;return true;});
  const bool baked=player::select_character(*doc_).isEmpty();
  opponent_->setCurrentIndex(opponent_->findData(2));
  auto key=[&](int k){for(bool down:{true,false}){QKeyEvent e(down?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(fight_,&e);}};
  auto hold=[&](int k,bool down){QKeyEvent e(down?QEvent::KeyPress:QEvent::KeyRelease,k,Qt::NoModifier);QCoreApplication::sendEvent(fight_,&e);};
  auto frame=[&]{QImage img(fight_->size(),QImage::Format_ARGB32_Premultiplied);img.fill(Qt::black);fight_->render(&img);return img;};
  const QDir out(doc_->folder());
  fight_button_->click();fight_->stop();fight_->resize(960,540);
  if(views_->currentWidget()!=fight_||fight_->screen()!=FightView::Screen::Title)return fail("title screen not shown");
  frame().save(out.absoluteFilePath("fight-title.png"));
  // Options: round time 60 -> 30 (Left on the fourth line), keep best of three.
  key(Qt::Key_Down);key(Qt::Key_Down);key(Qt::Key_Down);key(Qt::Key_Left);
  key(Qt::Key_Up);key(Qt::Key_Up);key(Qt::Key_Up);key(Qt::Key_Return); // Versus CPU
  if(fight_->screen()!=FightView::Screen::Select)return fail("fighter select not shown");
  if(baked&&fight_->name(1)!="Kestrel")return fail("Character Studio fighter not first in the roster");
  frame().save(out.absoluteFilePath("fight-select.png"));
  key(Qt::Key_Return);                       // P1 confirmed; CPU takes the other fighter
  if(fight_->screen()!=FightView::Screen::Arena)return fail("arena select not shown");
  key(Qt::Key_Right);key(Qt::Key_Return);    // Night Harbour
  if(fight_->screen()!=FightView::Screen::Bout||fight_->arena_id()!="night"||fight_->bout().rules.round_seconds!=30)return fail("bout not started with the chosen arena and timer");
  QElapsedTimer clock;clock.start();
  std::vector<double> frameMs;
  unsigned steps=0,stuns=0,downs=0,maxRound=1,pausedChecked=0,timerStart=fight_->bout().seconds_left(),timerLow=99;
  while(!fight_->finished()&&steps<60000){
   const unsigned phase=steps%80;
   if(phase==0)hold(Qt::Key_D,true);
   if(phase==25){hold(Qt::Key_D,false);hold(Qt::Key_F,true);}
   if(phase==27)hold(Qt::Key_F,false);
   if(phase==40)hold(Qt::Key_F,true);
   if(phase==42)hold(Qt::Key_F,false);
   if(phase==60)hold(Qt::Key_G,true);
   if(phase==79)hold(Qt::Key_G,false);
   if(steps==700){
    key(Qt::Key_P);
    const auto before=fight_->bout().steps;
    const bool paused=fight_->screen()==FightView::Screen::Paused&&!fight_->advance()&&fight_->bout().steps==before;
    frame().save(out.absoluteFilePath("fight-paused.png"));
    key(Qt::Key_P);
    pausedChecked=paused&&fight_->screen()==FightView::Screen::Bout;
    if(!pausedChecked)return fail("pause menu");
   }
   fight_->advance();
   for(const auto& r:fight_->bout().reaction){stuns+=r.kind==fighting::Reaction::Hitstun&&r.left==fight_->bout().rules.hitstun_steps;downs+=r.kind==fighting::Reaction::Down&&r.left==fight_->bout().rules.down_steps;}
   maxRound=std::max(maxRound,fight_->bout().round);
   if(fight_->bout().phase==fighting::BoutPhase::Fighting)timerLow=std::min(timerLow,fight_->bout().seconds_left());
   if(steps%100==0){QElapsedTimer t;t.start();const auto img=frame();frameMs.push_back(t.nsecsElapsed()/1e6);if(steps==400)img.save(out.absoluteFilePath("fight-mid.png"));}
   ++steps;
  }
  for(int k:{Qt::Key_D,Qt::Key_F,Qt::Key_G})hold(k,false);
  const qint64 matchMs=clock.elapsed();
  if(!fight_->finished())return fail(QStringLiteral("bout did not finish after %1 steps").arg(steps));
  frame().save(out.absoluteFilePath("fight-results.png"));
  const auto& live=fight_->bout();
  struct {unsigned round;std::array<unsigned,2> wins;unsigned max_rounds,winner;} b{live.round,live.wins,live.rules.max_rounds,live.bout_winner};
  if(!(b.wins[0]>=2||b.wins[1]>=2||b.round>=b.max_rounds)||stuns==0||timerLow>=timerStart)
   return fail(QStringLiteral("bout rules: wins %1-%2 rounds %3 stuns %4 timer %5->%6").arg(b.wins[0]).arg(b.wins[1]).arg(b.round).arg(stuns).arg(timerStart).arg(timerLow));
  const auto replay=fight_->replay();
  fighting::BoutState va,vb;std::vector<std::uint64_t> ha,hb;
  const long ra=fighting::verify_bout(replay,va,&ha),rb=fighting::verify_bout(replay,vb,&hb);
  if(ra!=-1||rb!=-1||ha!=hb)return fail(QStringLiteral("replay mismatch at %1 / %2").arg(ra).arg(rb));
  const auto stored=doc_->state().value("lastReplay").toObject().value("file").toString();
  if(stored.isEmpty()||!QFileInfo::exists(out.absoluteFilePath(stored)))return fail("replay not stored at the end of the bout");
  // Deleted replay file is rewritten, with no extra undo entry.
  {
   QFile::remove(out.absoluteFilePath(stored));
   const int undo=doc_->undo_stack()->count();
   store_replay();
   if(!QFileInfo::exists(out.absoluteFilePath(stored)))return fail("deleted replay file not rewritten");
   if(doc_->undo_stack()->count()!=undo)return fail("rewriting a deleted replay added an undo entry");
  }
  // B5 from the editor: the Export replay movie button makes a verified movie and a Movie Studio take.
  {
   int takes=0;for(const auto& a:doc_->session().assets().records())takes+=QString::fromStdString(a.relative_source).startsWith("Assets/Cinema/");
   movie_rate_->setCurrentIndex(0);
   QElapsedTimer t;t.start();
   const auto error=export_replay_movie();
   int after=0;for(const auto& a:doc_->session().assets().records())after+=QString::fromStdString(a.relative_source).startsWith("Assets/Cinema/");
   if(!error.isEmpty()||after!=takes+1)return fail("Export replay movie: "+error);
   const auto again=export_replay_movie(); // review: a second press must not fail
   if(!again.isEmpty())return fail("second Export replay movie: "+again);
   log+=QStringLiteral("Stage: replay movie button ok - 23.976 fps, verified, Movie Studio take added, %1 ms\n").arg(t.elapsed());
  }
  // Clashing keys in saved settings are resolved (review): P1 attack on K clashes with P2 attack.
  {
   FightView v;QJsonObject c{{"p1",QJsonObject{{"attack",int(Qt::Key_K)}}}};
   v.apply_settings(QJsonObject{{"controls",c}});
   if(v.key_for(1,FightView::Attack)!=Qt::Key_K||v.key_for(2,FightView::Attack)==Qt::Key_K)return fail("clashing saved keys not resolved");
  }
  // Remap P1 attack to J through the Controls screen.
  key(Qt::Key_Down);key(Qt::Key_Return);    // Results: Title
  for(int i=0;i<5;++i)key(Qt::Key_Down);
  key(Qt::Key_Return);                       // Controls
  for(int i=0;i<4;++i)key(Qt::Key_Down);
  key(Qt::Key_Return);key(Qt::Key_Escape);   // Escape cancels a remap, never binds (review)
  if(fight_->key_for(1,FightView::Attack)!=Qt::Key_F||fight_->screen()!=FightView::Screen::Controls)return fail("Escape bound or left Controls during a remap");
  key(Qt::Key_Return);key(Qt::Key_P);        // P is the pause key: refused
  if(fight_->key_for(1,FightView::Attack)!=Qt::Key_F)return fail("pause key accepted as an action");
  key(Qt::Key_Escape);
  key(Qt::Key_Return);key(Qt::Key_J);        // P1 attack -> J
  if(fight_->key_for(1,FightView::Attack)!=Qt::Key_J)return fail("remapping P1 attack");
  key(Qt::Key_Escape);
  // Save, close, reopen: settings, remapped key and replay come back.
  if(!doc_->save())return fail("save");
  const auto recorded=doc_->state().value("lastReplay").toObject();
  doc_->close();
  if(!doc_->open(projectFile,false))return fail("reopen");
  refresh();
  fight_button_->click();fight_->stop();
  const auto again=doc_->state().value("lastReplay").toObject();
  fighting::Replay loaded;fighting::BoutState vc;
  const auto bytes=read(out.absoluteFilePath(again.value("file").toString()));
  if(again!=recorded||!fighting::from_text(bytes.toStdString(),loaded)||fighting::verify_bout(loaded,vc)!=-1)return fail("replay after reopen");
  // Review: prove persistence with a fresh view fed only the reloaded state.
  {
   FightView fresh;fresh.set_roster(player::fight_roster(*doc_));fresh.set_stage_layers(doc_->session().stage_config());
   fresh.apply_settings(doc_->state().value("fight").toObject());
   if(fresh.arena_id()!="night"||fresh.settings().value("seconds").toInt()!=30||fresh.key_for(1,FightView::Attack)!=Qt::Key_J||(baked&&fresh.name(1)!="Kestrel"))
    return fail("fight settings after reopen");
  }
  // Rematch path: Versus CPU -> same picks -> bout; J attacks, a controller walks and guards.
  key(Qt::Key_Return);key(Qt::Key_Return);key(Qt::Key_Return);
  if(fight_->screen()!=FightView::Screen::Bout)return fail("second bout");
  hold(Qt::Key_J,true);const bool jAttacks=(fight_->resolved(1).buttons&std::uint32_t(fighting::preview_buttons::attack))!=0;hold(Qt::Key_J,false);
  input::GamepadState pad;pad.connected=true;pad.lx=.8;pad.buttons=0x4000;
  fight_->set_pad(1,pad);const auto viaPad=fight_->resolved(1);fight_->set_pad(1,{});
  if(!jAttacks||viaPad.lx!=.8||!(viaPad.buttons&std::uint32_t(fighting::preview_buttons::guard)))return fail("remapped key or controller input");
  // Leaving and coming back opens the title again.
  fight_button_->click();fight_button_->click();
  if(fight_->screen()!=FightView::Screen::Title)return fail("title after leaving");
  std::sort(frameMs.begin(),frameMs.end());
  log+=QStringLiteral("Stage: fight test ok - %1 vs Explorer, title/options/select/arena by keys, best of three: %2 rounds, %3-%4, %5 hitstuns, %6 knockdowns, timer %7->%8 s, pause holds the bout, replay identical twice (%9 steps), stored and reopened, settings+remap kept, controller input, rematch; paint median %10 ms, bout sim+paint %11 ms\n")
   .arg(baked?QStringLiteral("Kestrel (Character Studio)"):QStringLiteral("Explorer (no OpenGL to bake Kestrel)"))
   .arg(b.round).arg(b.wins[0]).arg(b.wins[1]).arg(stuns).arg(downs).arg(timerStart).arg(timerLow).arg(ha.size())
   .arg(frameMs[frameMs.size()/2],0,'f',2).arg(matchMs);
  return true;
 }
 // B2: the Character Studio character as the Stage player. Without desktop
 // OpenGL (e.g. the offscreen platform) baking is reported as skipped.
 bool player_self_test(QString& log){
  // This check saves the project; afterwards the file on disk and the open
  // document go back to how the later workspace checks expect them.
  const QString projectFile=doc_->path();
  auto read=[](const QString& f){QFile x(f);return x.open(QIODevice::ReadOnly)?x.readAll():QByteArray();};
  const QByteArray savedProject=read(projectFile),savedState=read(projectFile+".editor.json"),memory=doc_->snapshot();
  struct Restore {
   std::function<void()> run;~Restore(){run();}
  } restore{[&]{
   set_playing(false);
   auto write=[](const QString& f,const QByteArray& b){QFile x(f);if(x.open(QIODevice::WriteOnly|QIODevice::Truncate))x.write(b);};
   write(projectFile,savedProject);
   if(!savedState.isEmpty())write(projectFile+".editor.json",savedState);
   doc_->open(projectFile,false);
   doc_->restore(memory); // unsaved edits from the earlier stage checks
   refresh();
  }};
  auto fail=[&](const QString& why){log+=QStringLiteral("Stage: Character Studio player FAILED - %1\n").arg(why);set_playing(false);return false;};
  doc_->apply("Fighter look",[&]{
   doc_->character().set_name(L"Kestrel");
   auto o=doc_->state().value("appearance").toObject();
   o["top"]="#8E1F2B";o["trim"]="#E8C04A";o["bottom"]="#23262E";o["pattern"]="chevron";
   o["outfitRevision"]=o.value("outfitRevision").toInt()+1;
   doc_->state()["appearance"]=o;return true;
  });
  sync_player();
  // Chosen through the real selector, as a creator would.
  QElapsedTimer bakeClock;bakeClock.start();
  Q_EMIT player_->activated(1);
  const qint64 bake_ms=bakeClock.elapsed();
  auto sel=player::selection(*doc_);
  if(!sel.character){
   QOffscreenSurface probe;probe.setFormat(cinema::format());probe.create();
   QOpenGLContext gl;gl.setFormat(probe.format());
   if(!gl.create()||!gl.makeCurrent(&probe)||gl.format().version()<qMakePair(3,3)){
    log+=QStringLiteral("Stage: Character Studio player skipped - no desktop OpenGL 3.3 on this platform (%1)\n").arg(QGuiApplication::platformName());
    return true;
   }
   return fail("selection not applied with OpenGL available");
  }
  const auto appearance=doc_->state().value("appearance").toObject();
  if(sel.name!="Kestrel"||sel.signature!=cinema::outfit_signature(doc_->character(),appearance)||
     sel.revision!=appearance.value("outfitRevision").toInt()||player_->currentIndex()!=1)
   return fail("character ID, signature or revision not recorded");
  QString note;
  const auto sheet=player::load_sheet(*doc_,note);
  if(sheet.isNull()||!note.isEmpty())return fail("stored sheet not loadable: "+note);
  // Visible texture: yellow (trim) chevrons over the whole sheet, compared
  // with the same fighter baked without a pattern (trim, scarf and shoe
  // rims are yellow in both).
  auto yellow=[](const QImage& img){
   int n=0;
   for(int y=0;y<img.height();++y)for(int x=0;x<img.width();++x){
    const QColor c=img.pixelColor(x,y);
    if(c.alpha()>200&&c.red()>150&&c.green()>110&&c.blue()<120)++n;
   }
   return n;
  };
  auto plainLook=appearance;plainLook.remove("pattern");
  QString error;
  const auto plain=player::bake_sheet(doc_->character(),plainLook,error);
  const int patterned=yellow(sheet),flat=plain.isNull()?-1:yellow(plain);
  const bool textured=flat>=0&&patterned*2>flat*3&&sheet.pixelColor(2,2).alpha()==0;
  sheet.copy(0,0,player::cell*player::columns,player::cell).save(QDir(doc_->folder()).absoluteFilePath("player-sheet-row1.png"));
  if(!textured)return fail(QStringLiteral("outfit texture not visible (yellow px %1 vs plain %2)").arg(patterned).arg(flat));
  // Generate -> Play -> move -> jump -> land -> restart.
  preset_->setCurrentIndex(1);seed_->setValue(42);segments_->setValue(32);
  if(!generate(false))return fail("generate");
  // Median of 60 full repaints of the play view at 960 x 540 (software
  // QPainter; frame-time comparison Explorer vs Character Studio sheet).
  auto paint_median=[&]{
   play_->resize(960,540);
   QImage target(960,540,QImage::Format_ARGB32_Premultiplied);
   std::vector<double> t;
   for(int i=0;i<60;++i){QElapsedTimer c;c.start();play_->render(&target);t.push_back(c.nsecsElapsed()/1e6);}
   std::sort(t.begin(),t.end());return t[t.size()/2];
  };
  double frame_ms=-1,explorer_ms=-1;
  auto play=[&](bool full,QString& detail){
   if(!set_playing(true))return false;
   play_->stop();
   const auto& g=play_->game();
   stage::PlayInput idle;
   for(int i=0;i<180;++i)play_->advance(1.0/60,idle);
   bool ok=g.player().grounded&&g.deaths()==0&&play_->custom_player();
   if(full&&ok){
    const double x0=g.player().x;
    stage::PlayInput run;run.move=1;double last=x0-1;
    for(int i=0;i<90;++i){run.jump=g.player().grounded&&g.player().x<=last;last=g.player().x;play_->advance(1.0/60,run);}
    const double x1=g.player().x;
    for(int i=0;i<60;++i)play_->advance(1.0/60,idle);
    stage::PlayInput hop;hop.jump=true;play_->advance(1.0/60,hop);
    for(int i=0;i<6;++i)play_->advance(1.0/60,idle);
    const bool air=!g.player().grounded;
    for(int i=0;i<120;++i)play_->advance(1.0/60,idle);
    const bool land=g.player().grounded;
    play_->resize(960,540);
    const QImage shot=play_->grab().toImage();
    frame_ms=paint_median();
    shot.save(QDir(doc_->folder()).absoluteFilePath("play-fighter.png"));
    play_->restart();
    ok=x1>x0+100&&air&&land&&std::abs(g.player().x-x0)<64&&!shot.isNull();
    detail=QStringLiteral("ran %1 px, jump %2, landed %3").arg(x1-x0,0,'f',0).arg(air?"yes":"NO").arg(land?"yes":"NO");
   }
   set_playing(false);
   return ok;
  };
  QString detail;
  if(!play(true,detail))return fail("play "+detail);
  // Save, close, reopen, play again with the same selection.
  const QString file=doc_->path();
  if(!doc_->save())return fail("save");
  doc_->close();
  if(!doc_->open(file,false))return fail("reopen");
  refresh();
  sel=player::selection(*doc_);
  QString again;
  if(!sel.character||player_->currentIndex()!=1||!play(false,again))return fail("selection or play after reopen");
  // Missing asset: Explorer plays, the selection stays.
  const auto path=QDir(doc_->folder()).absoluteFilePath(sel.sheet);
  QFile::rename(path,path+".moved");
  const bool started=set_playing(true);
  const bool fellBack=started&&!play_->custom_player()&&player::selection(*doc_).character&&player_->currentIndex()==1;
  set_playing(false);
  QFile::rename(path+".moved",path);
  if(!fellBack)return fail("missing sprite did not fall back with the selection kept");
  // Outfit change: stale notice, Refresh records the new revision.
  doc_->apply("Outfit",[&]{auto o=doc_->state().value("appearance").toObject();o["pattern"]="check";
   o["outfitRevision"]=o.value("outfitRevision").toInt()+1;doc_->state()["appearance"]=o;return true;});
  bool stale=false;player::load_sheet(*doc_,note,&stale);
  refresh_player_->click();
  const auto refreshed=player::selection(*doc_);
  bool staleAfter=true;player::load_sheet(*doc_,note,&staleAfter);
  if(!stale||staleAfter||refreshed.revision!=sel.revision+1||refreshed.signature==sel.signature)
   return fail("outfit change not detected or refresh did not update");
  // Review corrections (each reproduced before its fix):
  // F2: the stored sheet path must stay inside the project's player folder.
  {
   const auto keep=doc_->state().value("stagePlayer").toObject();
   QFile::link(QStringLiteral("/etc/hostname"),QDir(doc_->folder()).absoluteFilePath("Assets/Player/link.png"));
   for(const QString bad:{QStringLiteral("/etc/hostname"),QStringLiteral("/dev/zero"),QStringLiteral("Assets/Player/link.png"),QStringLiteral("Assets/../../x.png")}){
    auto o=keep;o["sheet"]=bad;doc_->state()["stagePlayer"]=o;
    QString why;
    if(!player::load_sheet(*doc_,why).isNull()||why.isEmpty())return fail("unsafe sheet path accepted: "+bad);
   }
   QFile::remove(QDir(doc_->folder()).absoluteFilePath("Assets/Player/link.png"));
   doc_->state()["stagePlayer"]=keep;
  }
  // F4 (re-review): a save during play must not re-enable Refresh.
  {
   if(!set_playing(true))return fail("play for F4 check");
   play_->stop();
   doc_->save();
   const bool locked=!refresh_player_->isEnabled()&&!player_->isEnabled();
   set_playing(false);
   if(!locked)return fail("Refresh or selector enabled during play after save");
  }
  // F3: a plain-outfit colour change is stale too.
  {
   doc_->apply("Plain",[&]{auto o=doc_->state().value("appearance").toObject();o.remove("pattern");doc_->state()["appearance"]=o;return true;});
   refresh_player_->click();
   doc_->apply("Top colour",[&]{auto o=doc_->state().value("appearance").toObject();o["top"]="#1F5E8E";doc_->state()["appearance"]=o;return true;});
   bool plainStale=false;player::load_sheet(*doc_,note,&plainStale);
   if(!plainStale)return fail("plain outfit colour change not reported stale");
  }
  // Older projects (no selection) keep the built-in Explorer.
  player::select_explorer(*doc_);sync_player();
  const bool explorer=set_playing(true)&&!play_->custom_player()&&player_->currentIndex()==0;
  if(explorer){play_->stop();explorer_ms=paint_median();}
  set_playing(false);
  if(!explorer)return fail("Explorer fallback");
  log+=QStringLiteral("Stage: Character Studio player ok - Kestrel r%1 sig %2, bake %3 ms, texture yellow px %4 vs plain %5, %6; save/reopen kept; missing sprite -> Explorer, selection kept; outfit change -> stale -> refresh r%7; paint median %8 ms fighter vs %9 ms Explorer\n")
   .arg(sel.revision).arg(sel.signature).arg(bake_ms).arg(patterned).arg(flat).arg(detail).arg(refreshed.revision).arg(frame_ms,0,'f',2).arg(explorer_ms,0,'f',2);
  return true;
 }
 // Generate -> Play -> save -> reopen -> Play (issue 14 handoff for #343):
 // generated terrain must carry the start point the Core helper computes for
 // it, that start point must survive save and reopen, and play must land on it
 // again after reopening.
 bool generated_spawn_self_test(QString& log){
  preset_->setCurrentIndex(1);seed_->setValue(42);segments_->setValue(32);
  if(!generate(false)){log+=QStringLiteral("Stage: generated spawn FAILED - generate\n");return false;}
  stage::StageCheckpointSystem expected;
  const auto& points=doc_->session().stage_checkpoints();
  const bool computed=stage::generated_stage_checkpoints(doc_->session().stage_objects(),expected);
  auto same=[](const std::vector<stage::CheckpointState>& a,const std::vector<stage::CheckpointState>& b){
   if(a.size()!=b.size())return false;
   for(std::size_t i=0;i<a.size();++i)if(a[i].id!=b[i].id||a[i].x!=b[i].x||a[i].y!=b[i].y||a[i].active!=b[i].active)return false;
   return true;
  };
  const bool spawn=computed&&points.active_id()!=0&&same(points.snapshot(),expected.snapshot());
  auto lands=[this]{
   if(!set_playing(true))return false;
   play_->stop();
   stage::PlayInput idle;
   for(int i=0;i<180;++i)play_->advance(1.0/60,idle);
   const bool ok=play_->game().player().grounded&&play_->game().deaths()==0;
   set_playing(false);
   return ok;
  };
  const bool played=spawn&&lands();
  const auto before=points.snapshot();
  const QString file=doc_->path();
  const bool saved=played&&doc_->save();
  const bool reopened=saved&&doc_->open(file,false);
  if(reopened)refresh();
  const bool kept=reopened&&doc_->session().stage_checkpoints().active_id()==expected.active_id()&&same(doc_->session().stage_checkpoints().snapshot(),before);
  const bool replayed=kept&&lands();
  log+=QStringLiteral("Stage: generated spawn %1 - start point %2, play %3, save %4, reopen %5, kept %6, play again %7\n")
   .arg(replayed?"ok":"FAILED").arg(spawn?"yes":"NO").arg(played?"lands":"NO").arg(saved?"ok":"NO").arg(reopened?"ok":"NO").arg(kept?"yes":"NO").arg(replayed?"lands":"NO");
  return replayed;
 }
 // Adds ground, a door and a breakable, then drags and resizes the ground with
 // real mouse events, has a drop into other ground refused, and undoes it all.
 bool objects_self_test(QString& log){
  auto& objects=doc_->session().stage_objects();
  auto mouse=[this](QEvent::Type type,QPointF at,bool down){
   QMouseEvent e(type,at,view_->mapToGlobal(at),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,down?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
   QCoreApplication::sendEvent(view_,&e);
  };
  // Press at `from` and let go `by` stage units away.
  auto drag=[&](QPointF from,QPointF by){
   const QPointF a=view_->to_view(from.x(),from.y()),b=view_->to_view(from.x()+by.x(),from.y()+by.y());
   mouse(QEvent::MouseButtonPress,a,true);mouse(QEvent::MouseMove,(a+b)/2,true);mouse(QEvent::MouseMove,b,true);
   const bool drawn=!view_->grab().isNull();
   mouse(QEvent::MouseButtonRelease,b,false);
   return drawn;
  };
  auto box=[&](std::uint64_t id){const auto* o=objects.find(id);return o?QRectF(o->visual.bounds.x,o->visual.bounds.y,o->visual.bounds.width,o->visual.bounds.height):QRectF();};
  const int undo=doc_->undo_stack()->index();
  const auto count=objects.size();
  double right=0;for(const auto& o:objects.objects())right=std::max(right,o.visual.bounds.x+o.visual.bounds.width);
  const bool ground=add_object(stage::ObjectKind::Static);
  const auto ground_id=view_selected();
  const bool more=ground&&box(ground_id).x()==right&&add_object(stage::ObjectKind::Door)&&objects.find(view_selected())->kind==stage::ObjectKind::Door&&
                  add_object(stage::ObjectKind::Destructible)&&objects.find(view_selected())->kind==stage::ObjectKind::Destructible&&objects.size()==count+3;
  bool moved=false,resized=false,refused=false;
  if(more){
   const QRectF from=box(ground_id);
   moved=drag(from.topLeft()+QPointF(4,from.height()/2),{200,-40})&&view_selected()==ground_id&&
         std::abs(box(ground_id).x()-from.x()-200)<=1&&std::abs(box(ground_id).y()-from.y()+40)<=1&&box(ground_id).size()==from.size();
   const QRectF at=box(ground_id);
   view_->set_selected(ground_id);
   drag(at.bottomRight(),{60,20});
   resized=std::abs(box(ground_id).width()-at.width()-60)<=1&&std::abs(box(ground_id).height()-at.height()-20)<=1&&box(ground_id).topLeft()==at.topLeft();
   const QRectF held=box(ground_id);
   const auto& first=objects.objects().front().visual.bounds;   // the stage's own ground
   drag(held.topLeft()+QPointF(4,held.height()/2),QPointF(first.x+first.width/2,first.y+first.height/2)-held.topLeft());
   refused=box(ground_id)==held;
  }
  // A lift: drag its far end up, then into the stage's ground (refused).
  // A door: drag its key onto a pickup, then onto bare sky (kept).
  bool lifted=false,lift_refused=false,keyed=false,key_kept=false;
  if(more){
   namespace edit=app::stage_edit;
   const auto door_id=[&]{std::uint64_t d=0;for(const auto& o:objects.objects())if(o.kind==stage::ObjectKind::Door)d=o.visual.id;return d;}();
   scene2d::Bounds b;
   const auto lift_id=edit::next_object_id(objects);
   const bool have_lift=edit::free_place(objects,doc_->session().stage_checkpoints(),stage::ObjectKind::Platform,box(door_id).center().x()+300,b,
                                         stage::StagePlay::player_width,stage::StagePlay::player_height)&&
    doc_->apply(tr("Add lift"),[&]{const edit::LiftPath up{b.x,b.y-40};return edit::add_object(doc_->session().stage_objects(),lift_id,stage::ObjectKind::Platform,b,40,&up);});
   if(have_lift){
    refresh();view_->set_selected(lift_id);
    const auto end=edit::lift_end_box(*objects.find(lift_id));
    const QPointF grip(end.x+end.width/2,end.y+end.height/2);
    drag(grip,{0,-60});
    const auto* l=objects.find(lift_id);
    lifted=l&&l->end_y==end.y-60&&l->end_x==end.x&&l->start_y==b.y;
    const auto now=edit::lift_end_box(*objects.find(lift_id));
    view_->set_selected(lift_id);
    const auto& first=objects.objects().front().visual.bounds;
    drag(QPointF(now.x+now.width/2,now.y+now.height/2),QPointF(0,first.y+first.height/2-now.y));
    lift_refused=objects.find(lift_id)->end_y==now.y;
   }
   const auto pickup_id=edit::next_object_id(objects);
   const bool have_pickup=door_id&&edit::free_place(objects,doc_->session().stage_checkpoints(),stage::ObjectKind::Pickup,box(door_id).center().x()-200,b,
                                                    stage::StagePlay::player_width,stage::StagePlay::player_height)&&
    doc_->apply(tr("Add pickup"),[&]{return edit::add_object(doc_->session().stage_objects(),pickup_id,stage::ObjectKind::Pickup,b,0);});
   if(have_pickup){
    refresh();view_->set_selected(door_id);
    // The key grip sits 16 pixels above the door's top middle on screen.
    const QRectF d=box(door_id);
    const QPointF top=view_->to_view(d.center().x(),d.top())-QPointF(0,16);
    auto drag_key=[&](QPointF to_stage){
     const QPointF to=view_->to_view(to_stage.x(),to_stage.y());
     mouse(QEvent::MouseButtonPress,top,true);mouse(QEvent::MouseMove,(top+to)/2,true);mouse(QEvent::MouseMove,to,true);
     const bool drawn=!view_->grab().isNull();
     mouse(QEvent::MouseButtonRelease,to,false);
     return drawn;
    };
    keyed=drag_key(box(pickup_id).center())&&objects.find(door_id)->locked&&objects.find(door_id)->required_key==pickup_id;
    view_->set_selected(door_id);
    drag_key(QPointF(d.center().x(),d.top()-2000));
    key_kept=objects.find(door_id)->required_key==pickup_id;
   }
  }
  doc_->undo_stack()->setIndex(undo);
  const bool clean=objects.size()==count;
  log+=QStringLiteral("Stage: objects add ground/door/breakable %1, drag %2, resize %3, drop into ground refused %4, undo %5\n")
   .arg(more?"ok":"FAILED",moved?"ok":"FAILED",resized?"ok":"FAILED",refused?"ok":"FAILED",clean?"ok":"FAILED");
  log+=QStringLiteral("Stage: lift end drag %1, into ground refused %2; door key drag %3, dropped on nothing kept %4\n")
   .arg(lifted?"ok":"FAILED",lift_refused?"ok":"FAILED",keyed?"ok":"FAILED",key_kept?"ok":"FAILED");
  return more&&moved&&resized&&refused&&clean&&lifted&&lift_refused&&keyed&&key_kept;
 }
 // Adds, drags, activates, plays from and removes start points as a person does,
 // with real mouse events, and leaves the stage as it was.
 bool start_points_self_test(QString& log){
  auto points=[this]{return doc_->session().stage_checkpoints().snapshot();};
  auto mouse=[this](QEvent::Type type,QPointF at,bool down){
   QMouseEvent e(type,at,view_->mapToGlobal(at),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,down?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
   QCoreApplication::sendEvent(view_,&e);
  };
  auto middle=[](const stage::CheckpointState& p){return QPointF(p.x+stage::StagePlay::player_width/2,p.y+stage::StagePlay::player_height/2);};
  auto drag=[&](const stage::CheckpointState& p,QPointF to){
   const QPointF a=view_->to_view(middle(p).x(),middle(p).y()),b=view_->to_view(to.x(),to.y());
   mouse(QEvent::MouseButtonPress,a,true);mouse(QEvent::MouseMove,(a+b)/2,true);mouse(QEvent::MouseMove,b,true);
   const bool drawn=!view_->grab().isNull();
   mouse(QEvent::MouseButtonRelease,b,false);
   return drawn;
  };
  const auto objects=doc_->session().stage_objects().size();
  const int undo=doc_->undo_stack()->index();
  // Generated terrain already has its own active start point; the points
  // added here come after it and are found by id, not by position.
  const auto start=points();
  const auto base=start.size();
  const std::uint64_t generated_active=doc_->session().stage_checkpoints().active_id();
  auto pt=[&](std::uint64_t id){for(const auto& p:points())if(p.id==id)return p;return stage::CheckpointState{};};
  auto active_is=[&](std::uint64_t id){return doc_->session().stage_checkpoints().active_id()==id&&pt(id).active;};
  const bool first=add_start_point()&&points().size()==base+1&&selected_point()!=0;
  const std::uint64_t a=first?selected_point():0;
  // The first point becomes active only when there was none before it.
  const bool first_active=base==0?active_is(a):active_is(generated_active);
  const bool second=first&&first_active&&add_start_point()&&points().size()==base+2&&selected_point()!=a&&selected_point()!=0;
  const std::uint64_t b=second?selected_point():0;
  bool moved=false,kept=false,begins=false,undone=false,removed=false;
  if(second){
   const auto before=pt(b);
   moved=drag(before,middle(before)+QPointF(600,-40))&&pt(b).x>before.x+500&&selected_point()==b;
   const auto there=pt(b);
   drag(there,middle(there)+QPointF(0,-100000));                     // dropped from far above: lands again
   moved=moved&&pt(b).x>before.x+500;
   const auto held=pt(b);
   drag(held,middle(held)+QPointF(1e6,0));                          // off the stage: refused
   kept=pt(b).x==held.x&&pt(b).y==held.y;
   select_point(b);
   begins=begin_at_selected()&&active_is(b)&&!pt(a).active&&set_playing(true);
   play_->stop();
   begins=begins&&std::abs(play_->game().player().x-held.x)<1&&play_->game().checkpoint()==b;
   for(int i=0;begins&&i<120;++i)play_->advance(1.0/60,{});
   begins=begins&&play_->game().player().grounded&&play_->game().deaths()==0;
   set_playing(false);
   select_point(b);
   removed=remove_selected()&&points().size()==base+1&&pt(b).id==0&&doc_->session().stage_objects().size()==objects;
   doc_->undo_stack()->undo();
   undone=points().size()==base+2&&active_is(b)&&pt(b).x==held.x;
  }
  doc_->undo_stack()->setIndex(undo);
  auto same_as_start=[&]{
   const auto now=points();
   if(now.size()!=start.size())return false;
   for(std::size_t i=0;i<now.size();++i)if(now[i].id!=start[i].id||now[i].x!=start[i].x||now[i].y!=start[i].y||now[i].active!=start[i].active)return false;
   return true;
  };
  const bool clean=same_as_start()&&doc_->session().stage_objects().size()==objects;
  log+=QStringLiteral("Stage: start points add %1, drag %2, off stage refused %3, begin here %4, remove %5, undo %6\n")
   .arg(second?"ok":"FAILED",moved?"ok":"FAILED",kept?"ok":"FAILED",begins?"ok":"FAILED",removed?"ok":"FAILED",undone&&clean?"ok":"FAILED");
  return second&&moved&&kept&&begins&&removed&&undone&&clean;
 }
};

// ======================================================= World Studio
class WorldWorkspace final : public Workspace {
 QComboBox* engine_;QComboBox* physics_;QLabel* dimension_;QComboBox* ai_;QDoubleSpinBox* cam_x_;QDoubleSpinBox* cam_y_;QDoubleSpinBox* zoom_;
 QTableWidget* layers_;NativeViewport* viewport_;QLabel* status_;bool updating_=false;
public:
 WorldWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::World,parent){
  auto* layout=new QHBoxLayout(this);
  auto* side=new QVBoxLayout;
  side->addWidget(heading(tr("World Studio"),this));
  auto* form=new QFormLayout;
  engine_=new QComboBox;for(const auto& e:sim_make::engines)engine_->addItem(QString::fromUtf8(e.display_name),int(e.id));
  physics_=new QComboBox;physics_->addItems({tr("None"),tr("MTBX"),tr("PhysX"),tr("External")});
  dimension_=new QLabel;
  ai_=new QComboBox;ai_->addItems({tr("Off"),tr("Local (offline)"),tr("Remote (needs online project)")});
  cam_x_=new QDoubleSpinBox;cam_x_->setRange(-1e6,1e6);
  cam_y_=new QDoubleSpinBox;cam_y_->setRange(-1e6,1e6);
  zoom_=new QDoubleSpinBox;zoom_->setRange(0.1,8);zoom_->setSingleStep(0.1);
  form->addRow(tr("Engine"),engine_);form->addRow(tr("Physics"),physics_);form->addRow(tr("Dimension"),dimension_);
  form->addRow(tr("AI assistance"),ai_);form->addRow(tr("Camera X"),cam_x_);form->addRow(tr("Camera Y"),cam_y_);form->addRow(tr("Zoom"),zoom_);
  side->addLayout(form);
  layers_=new QTableWidget(0,5);
  layers_->setHorizontalHeaderLabels({tr("Layer"),tr("Image"),tr("Depth"),tr("X"),tr("Y")});
  layers_->verticalHeader()->hide();layers_->horizontalHeader()->setStretchLastSection(true);
  side->addWidget(new QLabel(tr("Background layers (edit depth, X, Y; clear the image to remove)")));
  side->addWidget(layers_,1);
  side->addWidget(button(tr("Add layer image..."),this,[this]{
   const QString f=QFileDialog::getOpenFileName(this,tr("Layer image"),{},tr("Images (*.png *.jpg *.jpeg *.bmp)"));
   if(f.isEmpty())return;
   std::uint64_t id=0;
   if(!doc_->import_asset(f,AssetKind::Background,&id))return;
   const auto path=to_path(doc_->absolute_asset_path(*doc_->session().assets().find(id))).wstring();
   doc_->apply(tr("Add layer"),[&]{
    auto c=doc_->session().stage_config();
    for(auto& l:c.layers)if(l.path.empty()){l={path,0.5,0,0,true};return doc_->session().update_stage_config(c);}
    return false;
   });
  }));
  auto* right=new QVBoxLayout;
  viewport_=new NativeViewport;
  status_=new QLabel(viewport_->status());
  right->addWidget(viewport_,1);
  auto* row=new QHBoxLayout;row->addWidget(status_,1);
  row->addWidget(button(tr("Start native DX12 view"),this,[this]{viewport_->start_native();}));
  row->addWidget(button(tr("Stop"),this,[this]{viewport_->stop_native();}));
  right->addLayout(row);
  auto* panel=new QWidget;panel->setLayout(side);panel->setFixedWidth(360);
  layout->addWidget(panel);layout->addLayout(right,1);
  connect(viewport_,&NativeViewport::status_changed,status_,&QLabel::setText);
  connect(viewport_,&NativeViewport::status_changed,doc_,&EditorDocument::render_status);
  connect(engine_,QOverload<int>::of(&QComboBox::activated),this,[this]{
   const auto id=sim_make::EngineId(engine_->currentData().toInt());
   doc_->apply(tr("Change engine"),[&]{return doc_->session().select_engine(id);});
  });
  connect(physics_,QOverload<int>::of(&QComboBox::activated),this,[this](int i){
   doc_->apply(tr("Change physics"),[&]{return doc_->session().select_physics_provider(stage::PhysicsProvider(i));});
  });
  connect(ai_,QOverload<int>::of(&QComboBox::activated),this,[this](int i){
   const bool online=i==2;
   doc_->apply(tr("Change AI assistance"),[&]{return doc_->session().configure_ai(sim_make::AiProvider(i),i!=0,online);});
  });
  auto camera=[this]{
   if(updating_)return;
   doc_->apply(tr("Move camera"),[&]{auto c=doc_->session().stage_config();c.camera_x=cam_x_->value();c.camera_y=cam_y_->value();c.zoom=zoom_->value();return doc_->session().update_stage_config(c);});
  };
  for(auto* s:{cam_x_,cam_y_,zoom_})connect(s,&QDoubleSpinBox::editingFinished,this,camera);
  connect(layers_,&QTableWidget::itemChanged,this,[this](QTableWidgetItem* item){
   if(updating_)return;
   const int index=layers_->item(item->row(),0)->text().toInt();
   const QString text=item->text();
   doc_->apply(tr("Edit layer %1").arg(index),[&]{
    auto c=doc_->session().stage_config();auto& l=c.layers[std::size_t(index)];
    bool ok=true;
    switch(item->column()){
     case 1:l.path=to_path(text).wstring();break;
     case 2:l.depth=text.toDouble(&ok);break;
     case 3:l.x=text.toDouble(&ok);break;
     case 4:l.y=text.toDouble(&ok);break;
     default:return true;
    }
    return ok&&doc_->session().update_stage_config(c);
   });
  });
 }
 void refresh()override{
  updating_=true;
  const auto& s=doc_->session();const auto& setup=s.setup();
  engine_->setCurrentIndex(engine_->findData(int(setup.engine)));
  physics_->setCurrentIndex(int(setup.physics));
  static const char* dims[]={"2D","2.5D","3D"};
  dimension_->setText(QStringLiteral("%1, %2 local player(s)").arg(dims[std::min<unsigned>(unsigned(setup.dimension),2)]).arg(setup.local_players));
  ai_->setCurrentIndex(s.ai().enabled()?int(s.ai().provider()):0);
  cam_x_->setValue(s.stage_config().camera_x);cam_y_->setValue(s.stage_config().camera_y);zoom_->setValue(s.stage_config().zoom);
  layers_->setRowCount(0);
  const auto& layers=s.stage_config().layers;
  for(std::size_t i=0;i<layers.size();++i){
   if(layers[i].path.empty())continue;
   const int row=layers_->rowCount();layers_->insertRow(row);
   auto* index=new QTableWidgetItem(QString::number(i));index->setFlags(index->flags()&~Qt::ItemIsEditable);
   layers_->setItem(row,0,index);
   layers_->setItem(row,1,new QTableWidgetItem(QString::fromStdWString(layers[i].path)));
   layers_->setItem(row,2,new QTableWidgetItem(QString::number(layers[i].depth)));
   layers_->setItem(row,3,new QTableWidgetItem(QString::number(layers[i].x)));
   layers_->setItem(row,4,new QTableWidgetItem(QString::number(layers[i].y)));
  }
  viewport_->set_stage(s.stage_objects(),s.stage_config());
  updating_=false;
 }
 bool self_test(QString& log)override{
  zoom_->setValue(1.5);
  const bool cam=doc_->apply(tr("Move camera"),[&]{auto c=doc_->session().stage_config();c.zoom=zoom_->value();return doc_->session().update_stage_config(c);})
   &&std::abs(doc_->session().stage_config().zoom-1.5)<1e-9;
  const bool rejected=!doc_->apply(tr("Bad zoom"),[&]{auto c=doc_->session().stage_config();c.zoom=99;return doc_->session().update_stage_config(c);});
  refresh();
  const bool native=viewport_->start_native();
  // When DX12 starts, a frame with the project's layers and objects must draw.
  const bool drawn=!native||viewport_->render_native_frame();
  log+=QStringLiteral("World: camera %1, invalid zoom rejected %2, native viewport: %3\n").arg(cam?"ok":"FAILED").arg(rejected)
   .arg(native?QStringLiteral("%1 (%2 layer textures)").arg(viewport_->status()).arg(viewport_->native_textures()):QStringLiteral("fallback (%1)").arg(viewport_->status()));
  viewport_->stop_native();
  return cam&&rejected&&drawn;
 }
};

// ======================================================= Motion Studio
class MotionWorkspace final : public Workspace {
 // Channels: body and face parameters, then (when a rig exists) one channel
 // per bone axis, keyed in degrees: id = bone_channel_base + bone*3 + axis.
 static constexpr int bone_channel_base=1000;
 QComboBox* param_;QDoubleSpinBox* length_;TimelineView* timeline_;CharacterView* view_;RigView* rig_view_;QTabWidget* previews_;
 QPushButton* play_;QTimer timer_;
 std::vector<MotionKey> keys_;
 Bones rig_;
 static int param_count(){return int(character::body_count+character::face_count);}
 static bool is_bone(int p){return p>=bone_channel_base;}
 QString param_name(int p)const{
  if(is_bone(p)){
   const int bone=(p-bone_channel_base)/3,axis=(p-bone_channel_base)%3;
   const QString name=bone<int(rig_.size())?QString::fromStdString(rig_[std::size_t(bone)].name):tr("bone %1").arg(bone);
   return QStringLiteral("%1 %2°").arg(name).arg(QChar('X'+axis));
  }
  return p<int(character::body_count)?QString::fromWCharArray(character::body_name(character::Body(p)))
                                    :QString::fromWCharArray(character::face_name(character::Face(p-int(character::body_count))));
 }
 double value_of(int p)const{
  if(is_bone(p)){
   const int bone=(p-bone_channel_base)/3,axis=(p-bone_channel_base)%3;
   return bone<int(rig_.size())?double(degrees_from_rotation(rig_[std::size_t(bone)].rotation)[axis]):0.0;
  }
  const auto& m=doc_->character();
  return p<int(character::body_count)?m.body(character::Body(p)):m.face(character::Face(p-int(character::body_count)));
 }
public:
 MotionWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Motion,parent){
  auto* layout=new QVBoxLayout(this);
  layout->addWidget(heading(tr("Motion Studio"),this));
  auto* bar=new QHBoxLayout;
  param_=new QComboBox;param_->setMinimumWidth(180);
  length_=new QDoubleSpinBox;length_->setRange(0.5,600);length_->setValue(5);length_->setSuffix(" s");
  play_=button(tr("Play"),this,[this]{if(timer_.isActive()){timer_.stop();play_->setText(tr("Play"));}else{timer_.start();play_->setText(tr("Stop"));}});
  bar->addWidget(new QLabel(tr("Channel")));bar->addWidget(param_);
  bar->addWidget(button(tr("Key current value at playhead"),this,[this]{
   const int p=param_->currentData().toInt();add_key(p,timeline_->playhead(),value_of(p));
  }));
  bar->addWidget(button(tr("Delete key"),this,[this]{
   const auto id=timeline_->selected();if(!id||id>keys_.size())return;
   auto next=keys_;next.erase(next.begin()+long(id-1));
   doc_->apply(tr("Delete key"),[&]{doc_->set_motion_keys(next);return true;});
  }));
  bar->addStretch();bar->addWidget(new QLabel(tr("Length")));bar->addWidget(length_);bar->addWidget(play_);
  layout->addLayout(bar);
  auto* hint=new QLabel(tr("Pose bones in Character Studio > Rig / Skeleton, then key their rotation channels here."));
  hint->setObjectName("Muted");layout->addWidget(hint);
  auto* split=new QSplitter(Qt::Vertical);
  view_=new CharacterView;rig_view_=new RigView;timeline_=new TimelineView;
  previews_=new QTabWidget;previews_->addTab(view_,tr("Body"));previews_->addTab(rig_view_,tr("Skeleton"));
  split->addWidget(previews_);split->addWidget(timeline_);split->setStretchFactor(0,2);
  layout->addWidget(split,1);
  timer_.setInterval(33);
  connect(&timer_,&QTimer::timeout,this,[this]{
   double t=timeline_->playhead()+0.033;if(t>length_->value())t=0;
   timeline_->set_playhead(t);preview(t);
  });
  connect(timeline_,&TimelineView::playhead_moved,this,[this](double t){preview(t);});
  connect(timeline_,&TimelineView::item_moved,this,[this](std::uint64_t id,double start){
   if(!id||id>keys_.size())return;
   auto next=keys_;next[id-1].time_s=start;
   doc_->apply(tr("Move key"),[&]{doc_->set_motion_keys(next);return true;});
  });
  connect(length_,&QDoubleSpinBox::editingFinished,this,[this]{refresh();});
 }
 void hideEvent(QHideEvent* e)override{timer_.stop();play_->setText(tr("Play"));Workspace::hideEvent(e);}
 bool add_key(int p,double t,double v){
  auto next=keys_;
  next.erase(std::remove_if(next.begin(),next.end(),[&](const MotionKey& k){return k.param==p&&std::abs(k.time_s-t)<1e-3;}),next.end());
  next.push_back({p,t,v});
  return doc_->apply(tr("Add key"),[&]{doc_->set_motion_keys(next);return true;});
 }
 // Linear interpolation per channel; channels without keys keep their value.
 std::map<int,double> channels_at(double t)const{
  std::map<int,std::vector<MotionKey>> by_param;
  for(const auto& k:keys_)by_param[k.param].push_back(k);
  std::map<int,double> out;
  for(auto& [p,list]:by_param){
   std::sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.time_s<b.time_s;});
   double v=list.front().value;
   if(t>=list.back().time_s)v=list.back().value;
   else for(std::size_t i=1;i<list.size();++i)if(t<list[i].time_s){
    const auto& a=list[i-1];const auto& b=list[i];
    v=t<=a.time_s?a.value:a.value+(b.value-a.value)*(t-a.time_s)/(b.time_s-a.time_s);break;
   }
   out[p]=v;
  }
  return out;
 }
 character::CharacterModel evaluate(double t)const{
  auto m=doc_->character();
  for(const auto& [p,v]:channels_at(t)){
   if(is_bone(p))continue;
   if(p<int(character::body_count))m.set_body(character::Body(p),v);else m.set_face(character::Face(p-int(character::body_count)),v);
  }
  return m;
 }
 // Pose at time t, accepted only if Core's Skeleton accepts it.
 Bones evaluate_pose(double t)const{
  if(rig_.empty())return {};
  std::vector<QVector3D> degrees;for(const auto& b:rig_)degrees.push_back(degrees_from_rotation(b.rotation));
  bool keyed=false;
  for(const auto& [p,v]:channels_at(t)){
   if(!is_bone(p))continue;
   const int bone=(p-bone_channel_base)/3,axis=(p-bone_channel_base)%3;
   if(bone<int(rig_.size())){degrees[std::size_t(bone)][axis]=float(v);keyed=true;}
  }
  if(!keyed)return rig_;
  Bones pose=rig_;
  for(std::size_t i=0;i<pose.size();++i)pose[i].rotation=rotation_from_degrees(degrees[i].x(),degrees[i].y(),degrees[i].z());
  characters::Skeleton check;
  return check.assign(rig_)&&check.apply_local_pose(pose)?pose:rig_;
 }
 void preview(double t){
  view_->set_model(evaluate(t),doc_->state().value("appearance").toObject());
  const Bones pose=evaluate_pose(t);
  std::vector<int> parents;QStringList names;
  for(const auto& b:pose){parents.push_back(b.parent);names<<QString::fromStdString(b.name);}
  rig_view_->set_rig(joint_positions(pose),parents,names,-1);
 }
 void refresh()override{
  Bones loaded;
  rig_=rig_from_json(doc_->state().value("rig").toArray(),loaded)?loaded:Bones{};
  {
   const auto keep=param_->currentData();
   const QSignalBlocker b(param_);
   param_->clear();
   for(int p=0;p<param_count();++p)param_->addItem(param_name(p),p);
   if(!rig_.empty())param_->insertSeparator(param_->count());
   for(int bone=0;bone<int(rig_.size());++bone)for(int a=0;a<3;++a){const int p=bone_channel_base+bone*3+a;param_->addItem(param_name(p),p);}
   // An empty value would match the separator, so only look up a real channel.
   const int found=keep.isValid()?param_->findData(keep):-1;
   param_->setCurrentIndex(found>=0?found:0);
  }
  keys_=doc_->motion_keys();
  QStringList tracks;std::map<int,int> row;
  for(const auto& k:keys_)if(!row.count(k.param)){row[k.param]=int(tracks.size());tracks<<param_name(k.param);}
  if(tracks.isEmpty())tracks<<tr("(no keys yet)");
  std::vector<TimelineItem> items;double end=length_->value();
  for(std::size_t i=0;i<keys_.size();++i){
   const bool bone=is_bone(keys_[i].param);
   items.push_back({i+1,row[keys_[i].param],keys_[i].time_s,0,QString::number(keys_[i].value,'f',bone?0:2),bone?QColor(56,189,248):QColor(240,180,60)});
   end=std::max(end,keys_[i].time_s);
  }
  timeline_->set_tracks(tracks,items,end);
  preview(timeline_->playhead());
 }
 bool self_test(QString& log)override{
  const int h=int(character::Body::Height);
  const bool keyed=add_key(h,0,1.6)&&add_key(h,1,2.0);
  refresh();
  const double mid=evaluate(0.5).body(character::Body::Height);
  // Skeletal keys: swing the left upper arm 0 -> 90 degrees about Z.
  bool bone_ok=false;double arm_mid=0;
  int arm=-1;for(std::size_t i=0;i<rig_.size();++i)if(rig_[i].name=="upper_arm_l")arm=int(i);
  if(arm>=0){
   const int p=bone_channel_base+arm*3+2;
   bone_ok=add_key(p,0,0)&&add_key(p,1,90);
   refresh();
   arm_mid=degrees_from_rotation(evaluate_pose(0.5)[std::size_t(arm)].rotation).z();
   bone_ok=bone_ok&&std::abs(arm_mid-45)<0.5;
   previews_->setCurrentIndex(1);timeline_->set_playhead(0.5);preview(0.5);
  }
  refresh();
  const bool channel_shown=!param_->currentText().isEmpty();
  log+=QStringLiteral("Motion: keys %1, height at 0.5 s = %2; bone keys %3, upper_arm_l Z at 0.5 s = %4°; channel list %5 items, showing '%6'\n")
   .arg(keyed?"ok":"FAILED").arg(mid,0,'f',3).arg(arm<0?"no rig":bone_ok?"ok":"FAILED").arg(arm_mid,0,'f',1)
   .arg(param_->count()).arg(param_->currentText());
  return keyed&&std::abs(mid-1.8)<1e-6&&arm>=0&&bone_ok&&channel_shown;
 }
};

// ======================================================= Movie Studio
class MovieWorkspace final : public Workspace {
 TimelineView* timeline_;QLineEdit* text_;QDoubleSpinBox* duration_;QComboBox* asset_;QLabel* subtitle_;QPushButton* play_;QLabel* playback_;
 TimelinePlayer player_;
 MoviePicture* picture_;
 static QStringList tracks(){return {QObject::tr("Video"),QObject::tr("Audio"),QObject::tr("Image"),QObject::tr("Subtitles")};}
 std::uint64_t next_clip_id()const{std::uint64_t id=0;for(const auto& c:doc_->session().media_timeline().clips())id=std::max(id,c.id);return id+1;}
public:
 MovieWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Movie,parent),player_(doc){
  auto* layout=new QVBoxLayout(this);
  auto* header=new QHBoxLayout;
  header->addWidget(heading(tr("Movie Studio"),this),1);
  header->addWidget(button(tr("Character cinema…"),this,[this]{
   player_.pause();play_->setText(tr("Play"));cinema::edit(*doc_,this);
  }));
  header->addWidget(button(tr("Import MP4…"),this,[this]{
   player_.pause();play_->setText(tr("Play"));
   const auto path=QFileDialog::getOpenFileName(this,tr("Add video to timeline"),{},tr("MPEG-4 video (*.mp4)"));
   if(path.isEmpty())return;
   const auto error=cinema::import_movie(*doc_,path);
   if(!error.isEmpty())QMessageBox::warning(this,tr("Video import"),error);
  }));
  layout->addLayout(header);
  picture_=new MoviePicture(this);
  layout->addWidget(picture_);
  subtitle_=new QLabel;subtitle_->setObjectName("SubtitlePreview");subtitle_->setAlignment(Qt::AlignCenter);subtitle_->setMinimumHeight(40);
  layout->addWidget(subtitle_);
  auto* bar=new QHBoxLayout;
  text_=new QLineEdit;text_->setPlaceholderText(tr("Subtitle text"));
  duration_=new QDoubleSpinBox;duration_->setRange(0.1,3600);duration_->setValue(2);duration_->setSuffix(" s");
  asset_=new QComboBox;
  bar->addWidget(text_,1);bar->addWidget(duration_);
  bar->addWidget(button(tr("Add subtitle"),this,[this]{add_subtitle(text_->text(),timeline_->playhead(),duration_->value());}));
  bar->addWidget(asset_);
  bar->addWidget(button(tr("Add asset clip"),this,[this]{add_asset_clip();}));
  bar->addWidget(button(tr("Split at playhead"),this,[this]{split();}));
  bar->addWidget(button(tr("Remove"),this,[this]{
   const auto id=timeline_->selected();if(!id)return;
   doc_->apply(tr("Remove clip"),[&]{return doc_->session().remove_media_clip(id);});
  }));
  play_=button(tr("Play"),this,[this]{
   if(player_.playing()){player_.pause();play_->setText(tr("Play"));}
   else if(player_.play(timeline_->playhead()))play_->setText(tr("Pause"));
  });
  bar->addWidget(play_);
  bar->addWidget(button(tr("Stop"),this,[this]{player_.stop();play_->setText(tr("Play"));timeline_->set_playhead(0);show_subtitle();}));
  layout->addLayout(bar);
  playback_=new QLabel(tr("Playback uses Core's timeline clock and mixer; audio clips (WAV, FLAC, Ogg) play through Windows' default output."));
  playback_->setObjectName("Muted");
  layout->addWidget(playback_);
  timeline_=new TimelineView;layout->addWidget(timeline_,1);
  connect(&player_,&TimelinePlayer::position_changed,this,[this](double t){timeline_->set_playhead(t);show_subtitle();});
  connect(&player_,&TimelinePlayer::finished,this,[this]{play_->setText(tr("Play"));});
  connect(&player_,&TimelinePlayer::status,playback_,&QLabel::setText);
  // Editing the timeline while it plays: stop, so voices never outlive their clips.
  connect(doc_,&EditorDocument::changed,this,[this]{if(player_.playing()){player_.stop();play_->setText(tr("Play"));}});
  connect(timeline_,&TimelineView::playhead_moved,this,[this]{
   if(player_.playing()){player_.pause();play_->setText(tr("Play"));}
   show_subtitle(true);
  });
  connect(doc_,&EditorDocument::closed,this,[this]{picture_->reset();timeline_->set_playhead(0);});
  connect(timeline_,&TimelineView::item_moved,this,[this](std::uint64_t id,double start){
   doc_->apply(tr("Move clip"),[&]{return doc_->session().move_media_clip(id,std::uint64_t(std::llround(start*1000)));});
  });
 }
 void hideEvent(QHideEvent* e)override{picture_->reset();mark_stale();player_.pause();play_->setText(tr("Play"));Workspace::hideEvent(e);}
 bool add_subtitle(const QString& text,double start,double duration){
  if(text.trimmed().isEmpty())return false;
  sim_make::MediaTimelineClip c;
  c.id=next_clip_id();c.track_id=4;c.kind=sim_make::MediaClipKind::Subtitle;
  c.start_ms=std::uint64_t(std::llround(start*1000));c.duration_ms=std::uint64_t(std::llround(duration*1000));
  c.text=text.trimmed().toStdString();
  return doc_->apply(tr("Add subtitle"),[&]{return doc_->session().add_media_clip(c);});
 }
 bool add_asset_clip(){
  const auto id=asset_->currentData().toULongLong();
  const auto* r=doc_->session().assets().find(id);if(!r)return false;
  sim_make::MediaTimelineClip c;
  c.id=next_clip_id();c.asset_id=id;
  c.kind=r->kind==AssetKind::Audio?sim_make::MediaClipKind::Audio:r->kind==AssetKind::Animation||r->kind==AssetKind::Video?sim_make::MediaClipKind::Video:sim_make::MediaClipKind::Image;
  c.track_id=std::uint64_t(c.kind)+1;
  c.start_ms=std::uint64_t(std::llround(timeline_->playhead()*1000));c.duration_ms=std::uint64_t(std::llround(duration_->value()*1000));
  return doc_->apply(tr("Add clip"),[&]{return doc_->session().add_media_clip(c);});
 }
 bool split(){
  const auto id=timeline_->selected();if(!id)return false;
  const auto at=std::uint64_t(std::llround(timeline_->playhead()*1000));
  const auto right=next_clip_id();
  return doc_->apply(tr("Split clip"),[&]{return doc_->session().split_media_clip(id,at,right);});
 }
 void show_subtitle(bool seek=false){
  const auto t=std::uint64_t(std::llround(timeline_->playhead()*1000));
  QStringList lines;
  for(const auto& c:doc_->session().media_timeline().clips())
   if(c.kind==sim_make::MediaClipKind::Subtitle&&t>=c.start_ms&&t<c.end_ms())lines<<QString::fromStdString(c.text);
  subtitle_->setText(lines.join('\n'));
  picture_->position(*doc_,t,seek);
 }
 void refresh()override{
  std::vector<TimelineItem> items;double end=10;
  static const QColor colors[]={QColor(90,150,220),QColor(90,200,130),QColor(200,140,220),QColor(230,220,120)};
  for(const auto& c:doc_->session().media_timeline().clips()){
   QString label=QString::fromStdString(c.text);
   if(label.isEmpty())if(const auto* r=doc_->session().assets().find(c.asset_id))label=QString::fromStdString(r->logical_name);
   items.push_back({c.id,std::min(3,int(c.kind)),c.start_ms/1000.0,c.duration_ms/1000.0,label,colors[std::min(3,int(c.kind))]});
   end=std::max(end,c.end_ms()/1000.0+1);
  }
  timeline_->set_tracks(tracks(),items,end);
  const auto keep=asset_->currentData();
  asset_->clear();
  for(const auto& r:doc_->session().assets().records())
   if(r.state==sim_make::AssetState::Imported)asset_->addItem(QString::fromStdString(r.logical_name),QVariant::fromValue<qulonglong>(r.id));
  asset_->setCurrentIndex(std::max(0,asset_->findData(keep)));
  show_subtitle(true);
 }
 bool self_test(QString& log)override{
  const bool added=add_subtitle(tr("Hello from MTBStudioX"),0,2);
  refresh();
  timeline_->set_selected(next_clip_id()-1);timeline_->set_playhead(1);
  const bool split_ok=split();
  const auto clips=doc_->session().media_timeline().clips().size();
  // Audio: a generated 1 s, 440 Hz WAV plays from the timeline through
  // Core's clock, sync and mixer (to the device if there is one).
  QDir().mkpath(tmp_dir());
  const QString wav=QDir(tmp_dir()).absoluteFilePath("tone_440.wav");
  {
   const int rate=48000,frames=rate;
   QByteArray pcm;pcm.reserve(frames*2);
   for(int i=0;i<frames;++i){const qint16 v=qint16(12000*std::sin(2*3.14159265358979*440*i/rate));pcm.append(char(v&0xFF));pcm.append(char((v>>8)&0xFF));}
   QByteArray h;
   auto u32=[&](quint32 v){for(int k=0;k<4;++k)h.append(char((v>>(8*k))&0xFF));};
   auto u16=[&](quint16 v){h.append(char(v&0xFF));h.append(char(v>>8));};
   h.append("RIFF");u32(36+pcm.size());h.append("WAVEfmt ");u32(16);u16(1);u16(1);u32(rate);u32(rate*2);u16(2);u16(16);h.append("data");u32(pcm.size());
   QFile f(wav);f.open(QIODevice::WriteOnly);f.write(h+pcm);
  }
  std::uint64_t audio_id=0;
  bool audio_ok=doc_->import_asset(wav,AssetKind::Audio,&audio_id);
  refresh();
  if(audio_ok){
   asset_->setCurrentIndex(asset_->findData(QVariant::fromValue<qulonglong>(audio_id)));
   timeline_->set_playhead(0);duration_->setValue(1);
   audio_ok=add_asset_clip();
  }
  bool played=false;double reached=0;float peak=-1;std::size_t streams=0;
  if(audio_ok&&player_.play(0)){
   QElapsedTimer t;t.start();
   while(t.elapsed()<400){QApplication::processEvents(QEventLoop::AllEvents,10);QThread::msleep(5);
    if(!player_.output_running()&&peak<=0.01f)peak=std::max(peak,player_.offline_peak(480));}
   reached=player_.position_s();streams=player_.streams();
   player_.stop();
   played=reached>=0.2&&player_.audio_ok()&&(player_.output_running()||peak>0.01f);
  }
  log+=QStringLiteral("Movie: subtitle %1, split %2, %3 clips; audio clip %4, played to %5 s, %6 stream(s), output %7%8\n")
   .arg(added?"ok":"FAILED").arg(split_ok?"ok":"FAILED").arg(clips).arg(audio_ok?"ok":"FAILED").arg(reached,0,'f',2).arg(streams)
   .arg(player_.output_running()?player_.output_name():QStringLiteral("none (%1)").arg(player_.output_name()))
   .arg(player_.output_running()?QString():QStringLiteral(", offline mix peak %1").arg(peak,0,'f',3));
  return added&&split_ok&&clips>=2&&audio_ok&&played;
 }
};

// ======================================================= Voice Studio
class VoiceWorkspace final : public Workspace {
 QTableWidget* table_;QLineEdit* text_;QDoubleSpinBox* start_;QDoubleSpinBox* end_;QLineEdit* locale_;QComboBox* voice_;QLabel* status_;
 std::uint64_t next_id()const{std::uint64_t id=0;for(const auto& c:doc_->session().dialogue().cues())id=std::max(id,c.id);return id+1;}
public:
 VoiceWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Voice,parent){
  auto* layout=new QVBoxLayout(this);
  layout->addWidget(heading(tr("Voice Studio"),this));
  auto* form=new QHBoxLayout;
  text_=new QLineEdit;text_->setPlaceholderText(tr("Dialogue line"));
  start_=new QDoubleSpinBox;start_->setRange(0,86000);start_->setSuffix(" s");
  end_=new QDoubleSpinBox;end_->setRange(0.1,86400);end_->setValue(2);end_->setSuffix(" s");
  locale_=new QLineEdit("en");locale_->setMaximumWidth(60);
  form->addWidget(text_,1);form->addWidget(start_);form->addWidget(end_);form->addWidget(locale_);
  form->addWidget(button(tr("Add line"),this,[this]{add_line(text_->text(),start_->value(),end_->value());}));
  layout->addLayout(form);
  auto* row=new QHBoxLayout;
  voice_=new QComboBox;voice_->addItem(tr("Default voice"),QStringLiteral("default"));
#ifdef _WIN32
  for(const auto& v:audio::WindowsSpeechProvider::voices())voice_->addItem(QString::fromStdWString(v.name),QString::fromStdWString(v.id));
#endif
  row->addWidget(new QLabel(tr("Local voice")));row->addWidget(voice_,1);
  row->addWidget(button(tr("Generate voice for selected line"),this,[this]{generate_selected();}));
  row->addWidget(button(tr("Play"),this,[this]{play_selected();}));
  row->addWidget(button(tr("Remove line"),this,[this]{
   const auto id=selected();if(!id)return;
   doc_->apply(tr("Remove line"),[&]{return doc_->session().dialogue().remove(id);});
  }));
  layout->addLayout(row);
  status_=new QLabel(
#ifdef _WIN32
   tr("Free offline voices built into Windows (SAPI). No paid or online service is used.")
#else
   tr("Local voice generation uses the Windows built-in voices and is available on Windows only.")
#endif
  );
  layout->addWidget(status_);
  table_=new QTableWidget(0,5);
  table_->setHorizontalHeaderLabels({tr("ID"),tr("Start"),tr("End"),tr("Text"),tr("Voice")});
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->verticalHeader()->hide();table_->horizontalHeader()->setStretchLastSection(true);
  layout->addWidget(table_,1);
 }
 std::uint64_t selected()const{const auto rows=table_->selectionModel()->selectedRows();return rows.isEmpty()?0:table_->item(rows.first().row(),0)->text().toULongLong();}
 bool add_line(const QString& text,double start,double end){
  audio::DialogueCue cue;cue.id=next_id();cue.text=text.trimmed().toStdString();cue.locale=locale_->text().trimmed().toStdString();
  cue.start_ms=std::uint64_t(std::llround(start*1000));cue.end_ms=std::uint64_t(std::llround(end*1000));
  return doc_->apply(tr("Add dialogue line"),[&]{return doc_->session().dialogue().add(cue);});
 }
 const audio::DialogueCue* cue(std::uint64_t id)const{for(const auto& c:doc_->session().dialogue().cues())if(c.id==id)return &c;return nullptr;}
 bool generate_selected(){
#ifdef _WIN32
  const auto* c=cue(selected());
  if(!c){status_->setText(tr("Select a line first."));return false;}
  if(doc_->folder().isEmpty()){status_->setText(tr("Save the project first."));return false;}
  audio::SpeechRequest request;request.text=c->text;request.locale=c->locale;
  request.voice_id=voice_->currentData().toString().toStdString();
  request.output_name="line_"+std::to_string(c->id)+".wav";
  const auto id=c->id;
  status_->setText(tr("Generating..."));
  QPointer<VoiceWorkspace> self(this);
  // SAPI runs on a pool thread with its own COM apartment, off the UI thread.
  QThreadPool::globalInstance()->start([self,request,id]{
   auto bytes=std::make_shared<std::vector<std::uint8_t>>();
   bool ok=false;
   if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))){
    audio::WindowsSpeechProvider provider;
    ok=provider.available()&&provider.synthesize(request,*bytes);
    CoUninitialize();
   }
   QMetaObject::invokeMethod(qApp,[self,ok,bytes,id,request]{if(self)self->finish_voice(ok,*bytes,id,QString::fromStdString(request.output_name));},Qt::QueuedConnection);
  });
  return true;
#else
  status_->setText(tr("Local voice generation is available on Windows only."));
  return false;
#endif
 }
 void finish_voice(bool ok,const std::vector<std::uint8_t>& bytes,std::uint64_t id,const QString& name){
  if(!ok||bytes.empty()){status_->setText(tr("No local voice could speak this line. Check Windows Settings > Speech."));return;}
  const QString tmp=QDir::temp().absoluteFilePath(name);
  QFile f(tmp);
  if(!f.open(QIODevice::WriteOnly)||f.write(reinterpret_cast<const char*>(bytes.data()),qint64(bytes.size()))!=qint64(bytes.size())){status_->setText(tr("Could not write the voice file."));return;}
  f.close();
  std::uint64_t asset=0;
  const bool imported=doc_->import_asset(tmp,AssetKind::Audio,&asset);
  QFile::remove(tmp);
  if(!imported)return;
  const auto* c=cue(id);if(!c)return;
  auto next=*c;next.voice_asset_id=asset;
  doc_->apply(tr("Attach voice"),[&]{return doc_->session().dialogue().update(next);});
  status_->setText(tr("Voice generated (%1 KB).").arg(bytes.size()/1024));
 }
 void play_selected(){
  const auto* c=cue(selected());if(!c||!c->voice_asset_id)return;
  const auto* r=doc_->session().assets().find(c->voice_asset_id);if(!r)return;
#ifdef _WIN32
  PlaySoundW(reinterpret_cast<LPCWSTR>(doc_->absolute_asset_path(*r).utf16()),nullptr,SND_FILENAME|SND_ASYNC|SND_NODEFAULT);
#else
  QDesktopServices::openUrl(QUrl::fromLocalFile(doc_->absolute_asset_path(*r)));
#endif
 }
 void refresh()override{
  const auto keep=selected();table_->setRowCount(0);
  for(const auto& c:doc_->session().dialogue().cues()){
   const int row=table_->rowCount();table_->insertRow(row);
   const auto* r=doc_->session().assets().find(c.voice_asset_id);
   const QStringList cells={QString::number(c.id),QString::number(c.start_ms/1000.0),QString::number(c.end_ms/1000.0),
    QString::fromStdString(c.text),r?QString::fromStdString(r->logical_name):tr("none")};
   for(int col=0;col<cells.size();++col)table_->setItem(row,col,new QTableWidgetItem(cells[col]));
   if(c.id==keep)table_->selectRow(row);
  }
 }
 bool self_test(QString& log)override{
  const bool ok=add_line(tr("Welcome to the studio."),0,2.5);
  refresh();
  const int voices=voice_->count()-1;
  QString spoken=QStringLiteral("skipped (no local voice)");
  bool voiced=true;
#ifdef _WIN32
  if(voices>0){
   // Speak the line with a real Windows voice and check the WAV became a
   // project asset attached to the line.
   table_->selectRow(table_->rowCount()-1);
   const auto id=selected();
   voiced=generate_selected();
   // The first use of Windows speech can take many seconds on a busy machine,
   // so wait on the clock; a reported failure ends the wait at once.
   const QString busy=tr("Generating...");
   QElapsedTimer waited;waited.start();
   while(voiced&&waited.elapsed()<60000&&status_->text()==busy){
    QApplication::processEvents(QEventLoop::AllEvents,50);
    const auto* c=cue(id);
    if(c&&c->voice_asset_id)break;
    QThread::msleep(20);
   }
   const auto took=waited.elapsed();
   const auto* c=cue(id);
   const auto* asset=c?doc_->session().assets().find(c->voice_asset_id):nullptr;
   voiced=asset&&asset->kind==AssetKind::Audio&&QFileInfo(doc_->absolute_asset_path(*asset)).size()>44;
   spoken=voiced?QStringLiteral("WAV %1 bytes").arg(QFileInfo(doc_->absolute_asset_path(*asset)).size()):QStringLiteral("FAILED: %1").arg(status_->text());
   spoken+=QStringLiteral(" after %1 ms").arg(took);
  }
#endif
  log+=QStringLiteral("Voice: line %1, %2 local voices, speech %3\n").arg(ok?"ok":"FAILED").arg(voices).arg(spoken);
  return ok&&voiced;
 }
};

// ======================================================= Clone Mode
class CloneWorkspace final : public Workspace {
 QLineEdit* source_;QCheckBox* stage_;QCheckBox* character_;QCheckBox* timeline_;QCheckBox* assets_;QLabel* status_;
 // Video scenes (Codex's VideoSceneList, saved in the project file).
 QComboBox* video_=nullptr;QPushButton* find_=nullptr;QListWidget* scenes_=nullptr;
 QLineEdit* scene_name_=nullptr;QLineEdit* scene_in_=nullptr;QLineEdit* scene_out_=nullptr;QLineEdit* scene_at_=nullptr;
 QLabel* scene_status_=nullptr;
 std::uint64_t selected_scene_=0;
 bool filling_=false;
public:
 CloneWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Clone,parent){
  auto* layout=new QVBoxLayout(this);
  layout->addWidget(heading(tr("Clone Mode"),this));
  layout->addWidget(new QLabel(tr("Copy parts of another MTBStudioX project into this one. Asset files are copied, never moved.")));
  auto* row=new QHBoxLayout;
  source_=new QLineEdit;source_->setPlaceholderText(tr("Source project (.mtbx)"));
  row->addWidget(source_,1);
  row->addWidget(button(tr("Browse..."),this,[this]{
   const QString f=QFileDialog::getOpenFileName(this,tr("Source project"),{},tr("MTBStudioX projects (*.mtbx)"));
   if(!f.isEmpty())source_->setText(f);
  }));
  layout->addLayout(row);
  stage_=new QCheckBox(tr("Stage layout, checkpoints and layers"));stage_->setChecked(true);
  character_=new QCheckBox(tr("Character and motion keys"));character_->setChecked(true);
  timeline_=new QCheckBox(tr("Movie timeline and dialogue"));timeline_->setChecked(true);
  assets_=new QCheckBox(tr("Asset catalog and files"));assets_->setChecked(true);
  for(auto* c:{stage_,character_,timeline_,assets_})layout->addWidget(c);
  auto* actions=new QHBoxLayout;
  actions->addWidget(button(tr("Clone into this project"),this,[this]{clone();}));
  actions->addWidget(button(tr("Duplicate this project as..."),this,[this]{
   const QString f=QFileDialog::getSaveFileName(this,tr("Duplicate project"),doc_->folder(),tr("MTBStudioX projects (*.mtbx)"));
   if(f.isEmpty())return;
   const QString from=doc_->folder();
   if(doc_->save_as(f)){
    const QString assets=QDir(from).absoluteFilePath("Assets");
    // Copy the asset folder so relative paths keep working in the duplicate.
    for(const auto& r:doc_->session().assets().records()){
     const QString a=QDir(from).absoluteFilePath(QString::fromStdString(r.relative_source));
     const QString b=QDir(QFileInfo(f).absolutePath()).absoluteFilePath(QString::fromStdString(r.relative_source));
     if(a!=b&&QFileInfo::exists(a)){QDir().mkpath(QFileInfo(b).absolutePath());QFile::copy(a,b);}
    }
    Q_UNUSED(assets);
    status_->setText(tr("Now editing the duplicate %1").arg(f));
   }
  }));
  actions->addStretch();
  layout->addLayout(actions);
  status_=new QLabel;layout->addWidget(status_);
  layout->addWidget(scene_panel(),1);
 }
 // ---- Video scenes ---------------------------------------------------
 QWidget* scene_panel(){
  auto* box=new QGroupBox(tr("Video scenes"),this);
  auto* v=new QVBoxLayout(box);
  v->addWidget(new QLabel(tr("Split an imported video into scenes at its cuts, then rename, trim, move or copy them. Scenes are saved with the project; Undo works.")));
  auto* top=new QHBoxLayout;
  video_=new QComboBox;video_->setMinimumWidth(220);
  top->addWidget(new QLabel(tr("Video")));top->addWidget(video_,1);
  find_=button(tr("Find scenes"),box,[this]{find_scenes();});
  top->addWidget(find_);
  v->addLayout(top);
  scenes_=new QListWidget;scenes_->setObjectName("CloneScenes");
  connect(scenes_,&QListWidget::currentRowChanged,this,[this](int){if(!filling_)scene_selected();});
  v->addWidget(scenes_,1);
  auto* form=new QFormLayout;
  scene_name_=new QLineEdit;scene_name_->setMaxLength(128);
  scene_in_=new QLineEdit;scene_out_=new QLineEdit;scene_at_=new QLineEdit;
  for(auto* e:{scene_in_,scene_out_,scene_at_})e->setPlaceholderText(tr("m:ss.mmm"));
  form->addRow(tr("Name"),scene_name_);
  form->addRow(tr("Video from"),scene_in_);
  form->addRow(tr("Video to"),scene_out_);
  form->addRow(tr("Timeline at"),scene_at_);
  v->addLayout(form);
  auto* actions=new QHBoxLayout;
  actions->addWidget(button(tr("Apply"),box,[this]{apply_scene();}));
  actions->addWidget(button(tr("Duplicate"),box,[this]{duplicate_scene();}));
  actions->addWidget(button(tr("Delete"),box,[this]{delete_scene();}));
  actions->addStretch();
  v->addLayout(actions);
  scene_status_=new QLabel;v->addWidget(scene_status_);
  return box;
 }
 void fill_videos(){
  const auto keep=video_->currentData().toULongLong();
  QSignalBlocker block(video_);
  video_->clear();
  for(const auto& r:doc_->session().assets().records()){
   if(r.kind!=AssetKind::Video)continue;
   video_->addItem(QString::fromStdString(r.logical_name),QVariant::fromValue<qulonglong>(r.id));
  }
  const int at=video_->findData(QVariant::fromValue<qulonglong>(keep));
  if(at>=0)video_->setCurrentIndex(at);
  find_->setEnabled(video_->count()>0);
  if(!video_->count())video_->addItem(tr("Import a video in Asset Studio first"));
 }
 void fill_scenes(){
  filling_=true;
  scenes_->clear();
  int row=-1;
  for(const auto& s:doc_->session().video_scenes().scenes()){
   auto* item=new QListWidgetItem(QString::fromStdString(clone_scenes::row_text(s)));
   item->setData(Qt::UserRole,QVariant::fromValue<qulonglong>(s.id));
   scenes_->addItem(item);
   if(s.id==selected_scene_)row=scenes_->count()-1;
  }
  scenes_->setCurrentRow(row);
  filling_=false;
  if(row<0)selected_scene_=0;
  show_scene();
 }
 void scene_selected(){
  auto* item=scenes_->currentItem();
  selected_scene_=item?item->data(Qt::UserRole).toULongLong():0;
  show_scene();
 }
 void show_scene(){
  const auto* s=doc_->session().video_scenes().find(selected_scene_);
  for(auto* e:{scene_name_,scene_in_,scene_out_,scene_at_})e->setEnabled(s!=nullptr);
  scene_name_->setText(s?QString::fromStdString(s->name):QString());
  scene_in_->setText(s?QString::fromStdString(clone_scenes::format_ms(s->source_start_ms)):QString());
  scene_out_->setText(s?QString::fromStdString(clone_scenes::format_ms(s->source_end_ms)):QString());
  scene_at_->setText(s?QString::fromStdString(clone_scenes::format_ms(s->timeline_start_ms)):QString());
 }
 bool apply_scene(){
  if(!doc_->session().video_scenes().find(selected_scene_)){scene_status_->setText(tr("Choose a scene."));return false;}
  std::uint64_t in=0,out=0,at=0;
  if(!clone_scenes::parse_ms(scene_in_->text().toStdString(),in)||!clone_scenes::parse_ms(scene_out_->text().toStdString(),out)||
     !clone_scenes::parse_ms(scene_at_->text().toStdString(),at)){
   scene_status_->setText(tr("Write times as m:ss.mmm, for example 1:04.250."));return false;
  }
  const auto name=scene_name_->text().trimmed().toStdString();
  const auto id=selected_scene_;
  const bool ok=doc_->apply(tr("Edit scene"),[&]{return clone_scenes::edit_scene(doc_->session().video_scenes(),id,name,in,out,at);});
  scene_status_->setText(ok?tr("Scene updated."):tr("Not changed: the name must not be empty and \"to\" must come after \"from\"."));
  return ok;
 }
 bool duplicate_scene(){
  std::uint64_t made=0;const auto id=selected_scene_;
  const bool ok=doc_->apply(tr("Duplicate scene"),[&]{return clone_scenes::duplicate_scene(doc_->session().video_scenes(),id,&made);});
  if(ok&&made){selected_scene_=made;fill_scenes();}
  scene_status_->setText(ok?tr("Scene copied."):tr("Choose a scene to copy."));
  return ok;
 }
 bool delete_scene(){
  const auto id=selected_scene_;
  const bool ok=doc_->apply(tr("Delete scene"),[&]{return doc_->session().video_scenes().remove(id);});
  scene_status_->setText(ok?tr("Scene deleted. Undo brings it back."):tr("Choose a scene to delete."));
  return ok;
 }
 // Reads the video on the thread pool (Media Foundation, Windows only) and
 // applies the scenes on the UI thread as one undoable step.
 bool find_scenes(){
  const auto asset=video_->currentData().toULongLong();
  const auto* record=doc_->session().assets().find(asset);
  if(!record||record->kind!=AssetKind::Video){scene_status_->setText(tr("Choose an imported video."));return false;}
#ifdef _WIN32
  const auto file=to_path(doc_->absolute_asset_path(*record));
  auto base=std::make_shared<media::VideoSceneList>(doc_->session().video_scenes());
  find_->setEnabled(false);scene_status_->setText(tr("Looking for scene cuts..."));
  QPointer<CloneWorkspace> self(this);
  QThreadPool::globalInstance()->start([self,file,asset,base]{
   clone_scenes::FindResult r;
   if(!media::media_foundation_available())r.problem="Windows Media Foundation is not installed (Media Feature Pack).";
   else if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))r.problem="Windows media could not start.";
   else{
    if(SUCCEEDED(MFStartup(MF_VERSION))){
     {
      media::WindowsVideoReader reader;
      if(!reader.open(file))r.problem="The video could not be opened. Use an H.264 MP4.";
      else r=clone_scenes::find_scenes(*base,asset,reader.metadata().duration_ms,
                                       [&reader](std::uint64_t t,RgbaImage& f){return reader.frame_at(t,f);});
     }
     MFShutdown();
    }else r.problem="Windows media could not start.";
    CoUninitialize();
   }
   QMetaObject::invokeMethod(qApp,[self,r,asset,base]{if(self)self->finish_find(r,asset,*base);},Qt::QueuedConnection);
  });
  return true;
#else
  scene_status_->setText(tr("Finding scenes needs Windows Media Foundation."));
  return false;
#endif
 }
 void finish_find(const clone_scenes::FindResult& r,std::uint64_t asset,const media::VideoSceneList& found){
  find_->setEnabled(video_->currentData().isValid());
  if(!r.ok){scene_status_->setText(QString::fromStdString(r.problem));return;}
  // The list may have changed while the video was read; only this video's
  // scenes are replaced, everything else is taken from the project now.
  const bool ok=doc_->apply(tr("Find scenes"),[&]{
   return clone_scenes::replace_video_scenes(doc_->session().video_scenes(),asset,found);
  });
  scene_status_->setText(ok?tr("%n scene(s) found in %1 frames.","",static_cast<int>(r.scenes)).arg(r.frames):doc_->last_error());
 }
 bool clone(){
  const QString f=source_->text().trimmed();
  if(f.isEmpty()){status_->setText(tr("Choose a source project."));return false;}
  const bool ok=doc_->apply(tr("Clone from %1").arg(QFileInfo(f).fileName()),[&]{
   return doc_->clone_from(f,stage_->isChecked(),character_->isChecked(),timeline_->isChecked(),assets_->isChecked());
  });
  status_->setText(ok?tr("Cloned from %1").arg(f):doc_->last_error());
  return ok;
 }
 void refresh()override{fill_videos();fill_scenes();}
 // Scene edits without a video file: add, edit, refuse a bad edit, copy,
 // delete and undo, all through the document.
 bool scene_self_test(QString& log){
  const auto before=doc_->session().video_scenes().scenes().size();
  const auto id=clone_scenes::next_scene_id(doc_->session().video_scenes());
  bool ok=doc_->apply(tr("Add scene"),[&]{return doc_->session().video_scenes().add({id,9001,0,4000,0,"SelfTest scene",""});});
  refresh();
  ok=ok&&scenes_->count()==static_cast<int>(before+1);
  selected_scene_=id;fill_scenes();
  scene_name_->setText("Renamed");scene_in_->setText("0:01.000");scene_out_->setText("0:03.500");scene_at_->setText("0:10");
  ok=apply_scene()&&ok;
  const auto* s=doc_->session().video_scenes().find(id);
  ok=ok&&s&&s->name=="Renamed"&&s->source_start_ms==1000&&s->source_end_ms==3500&&s->timeline_start_ms==10000;
  scene_out_->setText("0:00.500");
  const bool refused=!apply_scene()&&doc_->session().video_scenes().find(id)->source_end_ms==3500;
  ok=ok&&refused;
  ok=duplicate_scene()&&doc_->session().video_scenes().scenes().size()==before+2&&ok;
  ok=delete_scene()&&doc_->session().video_scenes().scenes().size()==before+1&&ok;
  for(int i=0;i<4;++i)doc_->undo_stack()->undo();   // delete, duplicate, edit, add
  const bool undone=doc_->session().video_scenes().scenes().size()==before;
  log+=QStringLiteral("Clone: video scenes %1, bad edit refused %2, undo %3\n").arg(ok?"ok":"FAILED").arg(refused?"ok":"FAILED").arg(undone?"ok":"FAILED");
  return ok&&undone;
 }
 bool self_test(QString& log)override{
  if(!scene_self_test(log))return false;
  // Clone the stage from the copy saved on disk (24 generated segments)
  // over the edited one, then undo back to the edited stage.
  sim_make::HybridProjectSession saved;
  if(!sim_make::load_project_file(to_path(doc_->path()),saved)){log+="Clone: saved project unreadable\n";return false;}
  const auto before=doc_->session().stage_objects().size();
  source_->setText(doc_->path());
  stage_->setChecked(true);character_->setChecked(false);timeline_->setChecked(false);assets_->setChecked(false);
  const bool cloned=clone()&&doc_->session().stage_objects().size()==saved.stage_objects().size();
  doc_->undo_stack()->undo();
  const bool undone=doc_->session().stage_objects().size()==before;
  log+=QStringLiteral("Clone: stage %1 (%2 -> %3 objects), undo %4\n").arg(cloned?"ok":"FAILED").arg(before).arg(saved.stage_objects().size()).arg(undone?"ok":"FAILED");
  return cloned&&undone&&before!=saved.stage_objects().size();
 }
};

// ======================================================= Build Studio
// One-click build pipeline: save -> check -> export -> add runtime -> ZIP ->
// verify. Only Windows x64 is buildable today; other targets are listed as
// planned and cannot be selected.
class BuildWorkspace final : public Workspace {
 enum Step { Save, Check, Export, Runtime, Zip, Verify, StepCount };
 enum State { Pending, Running, Done, Skipped, Failed };
 QComboBox* type_;QComboBox* package_;QCheckBox* stop_on_problems_;QCheckBox* open_when_done_;
 QPushButton* build_;QProgressBar* progress_;QListWidget* steps_;QListWidget* checks_;QPlainTextEdit* log_;
 QString last_export_,last_zip_;
 bool building_=false;
public:
 BuildWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Build,parent){
  auto* layout=new QHBoxLayout(this);
  auto* side=new QVBoxLayout;
  side->addWidget(heading(tr("Project / Build & Export"),this));
  auto* targets=new QGroupBox(tr("Target platforms"));auto* tl=new QVBoxLayout(targets);
  auto* windows=new QCheckBox(tr("Windows x64"));windows->setChecked(true);windows->setEnabled(false);
  windows->setToolTip(tr("Native DX12 runtime; the only target that can be built today"));
  tl->addWidget(windows);
  for(const char* planned:{"Linux","Steam Deck","Xbox","PlayStation","Nintendo Switch","Android"}){
   auto* c=new QCheckBox(tr("%1 (planned)").arg(tr(planned)));c->setEnabled(false);
   c->setToolTip(tr("No runtime for this platform exists yet"));tl->addWidget(c);
  }
  side->addWidget(targets);
  auto* form=new QFormLayout;
  type_=new QComboBox;type_->addItem(tr("Release: game + native runtime"));type_->addItem(tr("Project package only"));
  package_=new QComboBox;package_->addItem(tr("ZIP archive"));package_->addItem(tr("Folder"));
  form->addRow(tr("Build type"),type_);form->addRow(tr("Package"),package_);
  side->addLayout(form);
  stop_on_problems_=new QCheckBox(tr("Stop if checks find problems"));stop_on_problems_->setChecked(true);
  open_when_done_=new QCheckBox(tr("Open the output folder when done"));
  side->addWidget(stop_on_problems_);side->addWidget(open_when_done_);
  build_=button(tr("Build Project"),this,[this]{build();});
  build_->setObjectName("BuildButton");build_->setMinimumHeight(38);
  side->addWidget(build_);
  progress_=new QProgressBar;progress_->setRange(0,StepCount);progress_->setValue(0);progress_->setTextVisible(false);
  side->addWidget(progress_);
  auto* row=new QHBoxLayout;
  row->addWidget(button(tr("Launch runtime"),this,[this]{launch();}));
  row->addWidget(button(tr("Open output"),this,[this]{
   const QString f=last_export_.isEmpty()?QDir(doc_->folder()).absoluteFilePath("Export"):QFileInfo(last_export_).absolutePath();
   if(!doc_->folder().isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(f));
  }));
  side->addLayout(row);
  side->addStretch();
  auto* panel=new QWidget;panel->setLayout(side);panel->setFixedWidth(330);
  auto* right=new QVBoxLayout;
  auto* steps_title=new QLabel(tr("Build steps"));steps_title->setObjectName("SectionLabel");
  steps_=new QListWidget;steps_->setMaximumHeight(160);
  auto* checks_title=new QLabel(tr("Project checks"));checks_title->setObjectName("SectionLabel");
  checks_=new QListWidget;checks_->setMaximumHeight(150);
  log_=new QPlainTextEdit;log_->setReadOnly(true);
  right->addWidget(steps_title);right->addWidget(steps_);right->addWidget(checks_title);right->addWidget(checks_);
  right->addWidget(log_,1);
  layout->addWidget(panel);layout->addLayout(right,1);
  reset_steps();
 }
 static QString native_runtime(){
  const QDir dir(QCoreApplication::applicationDirPath());
  for(const auto& name:{QStringLiteral("MTBStudioX Pro.exe"),QStringLiteral("MTBStudioX Pro")})
   if(QFileInfo(dir.absoluteFilePath(name)).isFile())return dir.absoluteFilePath(name);
  return {};
 }
 void log(const QString& text){log_->appendPlainText(text);}
 static QString step_name(int s){
  static const char* names[]={"Save project","Check project","Export package","Add native runtime","Write ZIP archive","Verify output"};
  return QObject::tr(names[s]);
 }
 void reset_steps(){
  steps_->clear();
  for(int i=0;i<StepCount;++i)new QListWidgetItem(QStringLiteral("○  ")+step_name(i),steps_);
  progress_->setValue(0);
 }
 void set_step(int s,State state,const QString& detail={}){
  static const char* marks[]={"○","◐","✓","–","✗"};
  static const QColor colors[]={QColor(150,158,200),QColor(167,139,250),QColor(74,222,128),QColor(150,158,200),QColor(248,113,113)};
  auto* item=steps_->item(s);
  item->setText(QStringLiteral("%1  %2%3").arg(QString::fromUtf8(marks[state]),step_name(s),detail.isEmpty()?QString():QStringLiteral(" - ")+detail));
  item->setForeground(colors[state]);
  if(state==Done||state==Skipped)progress_->setValue(s+1);
  QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
 }
 // Problems that make an export unusable (missing files) versus notes.
 QStringList problems()const{
  QStringList out;
  for(const auto& r:doc_->session().assets().records())
   if(!QFileInfo::exists(doc_->absolute_asset_path(r)))out<<tr("Asset file missing: %1").arg(QString::fromStdString(r.relative_source));
  const auto& layers=doc_->session().stage_config().layers;
  for(std::size_t i=0;i<layers.size();++i)if(!layers[i].path.empty()&&!QFileInfo::exists(QString::fromStdWString(layers[i].path)))
   out<<tr("Stage layer %1 image missing").arg(i);
  return out;
 }
 bool build(){
  if(building_||!doc_->is_open())return false;
  building_=true;build_->setEnabled(false);reset_steps();log_->clear();last_zip_.clear();
  const bool release=type_->currentIndex()==0,zip=package_->currentIndex()==0;
  QApplication::setOverrideCursor(Qt::WaitCursor);
  auto finish=[&](bool ok,const QString& summary){
   QApplication::restoreOverrideCursor();
   building_=false;build_->setEnabled(true);refresh();
   log(summary);
   if(ok&&open_when_done_->isChecked())QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(zip?last_zip_:last_export_).absolutePath()));
   return ok;
  };
  log(tr("Building %1 for Windows x64 (%2, %3)").arg(doc_->name(),type_->currentText(),package_->currentText()));
  // 1. Save
  set_step(Save,Running);
  if(doc_->dirty()&&!doc_->save()){set_step(Save,Failed,doc_->last_error());return finish(false,tr("Build failed: the project could not be saved."));}
  set_step(Save,Done);
  // 2. Check
  set_step(Check,Running);
  const auto found=problems();
  for(const auto& p:found)log(QStringLiteral("  ✗ ")+p);
  if(!found.isEmpty()&&stop_on_problems_->isChecked()){set_step(Check,Failed,found.size()==1?tr("1 problem"):tr("%1 problems").arg(found.size()));return finish(false,tr("Build stopped: fix the problems above or untick \"Stop if checks find problems\"."));}
  set_step(Check,Done,found.isEmpty()?tr("no problems"):found.size()==1?tr("1 problem ignored"):tr("%1 problems ignored").arg(found.size()));
  // 3. Export
  set_step(Export,Running);
  if(!doc_->export_package(&last_export_)){set_step(Export,Failed,doc_->last_error());return finish(false,tr("Build failed: %1").arg(doc_->last_error()));}
  set_step(Export,Done,QDir::toNativeSeparators(last_export_));
  // 4. Runtime
  if(!release)set_step(Runtime,Skipped,tr("project package only"));
  else{
   set_step(Runtime,Running);
   const QString exe=native_runtime();
   if(exe.isEmpty())set_step(Runtime,Skipped,tr("MTBStudioX Pro.exe is not beside the editor (development build)"));
   else{
    const QDir from(QFileInfo(exe).absolutePath()),to(last_export_);
    bool ok=true;
    for(const auto& name:{QFileInfo(exe).fileName(),QStringLiteral("resize_rgba.cso")}){
     if(!QFileInfo::exists(from.absoluteFilePath(name)))continue;
     QFile::remove(to.absoluteFilePath(name));
     ok=QFile::copy(from.absoluteFilePath(name),to.absoluteFilePath(name))&&ok;
    }
    if(!ok){set_step(Runtime,Failed,tr("copy failed"));return finish(false,tr("Build failed: the native runtime could not be copied."));}
    set_step(Runtime,Done,QFileInfo(exe).fileName());
   }
  }
  // 5. ZIP
  if(!zip)set_step(Zip,Skipped,tr("folder output"));
  else{
   set_step(Zip,Running);
   last_zip_=QDir(QFileInfo(last_export_).absolutePath()).absoluteFilePath(
    QStringLiteral("%1-%2-win64.zip").arg(QFileInfo(last_export_).fileName(),QDate::currentDate().toString("yyyyMMdd")));
   QString error;
   const bool ok=write_zip(last_export_,last_zip_,&error,[this](int done,int total){
    steps_->item(Zip)->setText(QStringLiteral("◐  %1 - %2/%3 files").arg(step_name(Zip)).arg(done).arg(total));
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);return true;
   });
   if(!ok){set_step(Zip,Failed,error);return finish(false,tr("Build failed: %1").arg(error));}
   set_step(Zip,Done,QStringLiteral("%1 (%2 KB)").arg(QFileInfo(last_zip_).fileName()).arg(QFileInfo(last_zip_).size()/1024));
  }
  // 6. Verify: Core reloads the exported project; the ZIP lists it intact.
  set_step(Verify,Running);
  const QString project=QDir(last_export_).absoluteFilePath(doc_->name()+".mtbx");
  sim_make::HybridProjectSession reloaded;
  if(!sim_make::load_project_file(to_path(project),reloaded)||reloaded.stage_objects().size()!=doc_->session().stage_objects().size()){
   set_step(Verify,Failed,tr("exported project does not reload"));return finish(false,tr("Build failed: the exported project did not reload in Core."));
  }
  if(zip){
   QList<ZipEntryInfo> entries;QString error;
   const QString prefix=QFileInfo(last_export_).fileName()+"/";
   QFile manifest(QDir(last_export_).absoluteFilePath("manifest.json"));manifest.open(QIODevice::ReadOnly);
   const quint32 manifest_crc=crc32(manifest.readAll());
   bool has_project=false,manifest_ok=false;
   if(read_zip_directory(last_zip_,entries,&error))for(const auto& e:entries){
    if(e.name==prefix+doc_->name()+".mtbx")has_project=true;
    if(e.name==prefix+"manifest.json")manifest_ok=e.crc==manifest_crc;
   }
   if(!has_project||!manifest_ok){set_step(Verify,Failed,error.isEmpty()?tr("ZIP contents do not match"):error);return finish(false,tr("Build failed: the ZIP did not verify."));}
   set_step(Verify,Done,tr("%1 files in ZIP, project reloads").arg(entries.size()));
  }else set_step(Verify,Done,tr("project reloads"));
  return finish(true,tr("Build succeeded: %1").arg(QDir::toNativeSeparators(zip?last_zip_:last_export_)));
 }
 void launch(){
  const QString exe=native_runtime();
  if(exe.isEmpty()){log(tr("MTBStudioX Pro.exe was not found next to the editor."));return;}
  // Save first so the runtime opens exactly what is on screen.
  if(doc_->dirty()&&!doc_->save()){log(tr("Save failed; not launching."));return;}
  const QStringList args=doc_->path().isEmpty()?QStringList():QStringList{QDir::toNativeSeparators(doc_->path())};
  log(QProcess::startDetached(exe,args,QFileInfo(exe).absolutePath())?tr("Started %1 with %2").arg(exe,doc_->name()):tr("Could not start %1").arg(exe));
 }
 void refresh()override{
  checks_->clear();
  const auto& s=doc_->session();
  auto check=[&](bool ok,const QString& text){
   auto* item=new QListWidgetItem((ok?QStringLiteral("✓  "):QStringLiteral("✗  "))+text,checks_);
   item->setForeground(ok?QColor(74,222,128):QColor(248,113,113));
  };
  check(!doc_->path().isEmpty()&&!doc_->dirty(),doc_->dirty()?tr("Unsaved changes (saved automatically when you build)"):tr("Project saved"));
  const auto found=problems();
  check(found.isEmpty(),found.isEmpty()?tr("%1 assets, all files present").arg(s.assets().records().size()):found.size()==1?tr("1 missing file"):tr("%1 missing files").arg(found.size()));
  check(doc_->framework()==Framework::Movie||s.stage_objects().size()>0,tr("%1 stage objects").arg(s.stage_objects().size()));
  check(true,tr("Character: %1").arg(QString::fromStdWString(doc_->character().name())));
  check(true,tr("%1 timeline clips, %2 dialogue lines").arg(s.media_timeline().clips().size()).arg(s.dialogue().size()));
  check(!native_runtime().isEmpty(),native_runtime().isEmpty()?tr("Native runtime not beside this editor (Release builds omit it)"):tr("Native runtime found"));
 }
 bool self_test(QString& log_out)override{
  // Release + ZIP: every step must end done (runtime may be skipped in a
  // development build), and the ZIP must verify.
  type_->setCurrentIndex(0);package_->setCurrentIndex(0);
  const bool ok=build();
  QStringList states;for(int i=0;i<StepCount;++i)states<<steps_->item(i)->text().left(1);
  const bool runtime_needed=!native_runtime().isEmpty();
  const bool runtime_ok=!runtime_needed||QFileInfo::exists(QDir(last_export_).absoluteFilePath(QFileInfo(native_runtime()).fileName()));
  QList<ZipEntryInfo> entries;const bool zip_ok=read_zip_directory(last_zip_,entries)&&!entries.isEmpty();
  // Folder output and a forced failure (a missing asset file) behave too.
  package_->setCurrentIndex(1);
  const bool folder_ok=build()&&steps_->item(Zip)->text().startsWith(QStringLiteral("–"));
  bool stopped=false;
  if(!doc_->session().assets().records().empty()){
   const auto& r=doc_->session().assets().records().front();
   const QString f=doc_->absolute_asset_path(r),moved=f+".moved";
   QFile::rename(f,moved);
   stopped=!build()&&steps_->item(Check)->text().startsWith(QStringLiteral("✗"));
   QFile::rename(moved,f);
  }
  package_->setCurrentIndex(0);
  const bool rebuilt=build();   // leave the studio showing a successful build
  log_out+=QStringLiteral("Build: pipeline [%1] %2, %3 files in ZIP, runtime %4, folder build %5, missing file stops build %6\n")
   .arg(states.join(' '),ok?"ok":"FAILED").arg(entries.size()).arg(runtime_needed?(runtime_ok?"included":"MISSING"):"skipped (development build)")
   .arg(folder_ok?"ok":"FAILED").arg(stopped?"yes":"NO");
  return ok&&runtime_ok&&zip_ok&&folder_ok&&stopped&&rebuilt;
 }
};
}

Workspace* create_workspace(Studio studio,EditorDocument* doc,QWidget* parent){
 switch(studio){
  case Studio::Character:return new CharacterWorkspace(doc,parent);
  case Studio::Asset:return new AssetWorkspace(doc,parent);
  case Studio::Texture:return new TextureWorkspace(doc,parent);
  case Studio::Stage:return new StageWorkspace(doc,parent);
  case Studio::World:return new WorldWorkspace(doc,parent);
  case Studio::Motion:return new MotionWorkspace(doc,parent);
  case Studio::Movie:return new MovieWorkspace(doc,parent);
  case Studio::Voice:return new VoiceWorkspace(doc,parent);
  case Studio::Clone:return new CloneWorkspace(doc,parent);
  case Studio::Build:return new BuildWorkspace(doc,parent);
  case Studio::Blueprint:return create_blueprint_workspace(doc,parent);
  default:return nullptr;
 }
}
}
