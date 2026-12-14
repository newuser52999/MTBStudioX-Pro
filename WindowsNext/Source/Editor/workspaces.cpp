#include "workspaces.hpp"
#include "editor_views.hpp"
#include "prompt_interpreter.hpp"
#include "glb_mesh.hpp"
#include <QTabWidget>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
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
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <map>

#ifdef _WIN32
#include "../AppShell/windows_speech_provider.hpp"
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
 static const char* names[]={"Character","Stage","Background","Animation","Audio","Effect","Tile set","Building","Road","Vehicle","User interface"};
 const auto i=static_cast<unsigned>(k);return i<11?names[i]:"?";
}
constexpr int asset_kind_count=11;
bool is_image_file(const QString& path){
 static const QStringList ext={"png","jpg","jpeg","bmp","gif","tga","webp","tif","tiff"};
 return ext.contains(QFileInfo(path).suffix().toLower());
}
QString tmp_dir(){return QDir::temp().absoluteFilePath("MTBStudioX-editor-selftest");}

// ======================================================= Character Studio
class CharacterWorkspace final : public Workspace {
 QLineEdit* name_;QComboBox* type_;QSpinBox* seed_;QSlider* variation_;CharacterView* view_;
 QTabWidget* views_;ModelView* model_;QComboBox* models_;GlbMesh mesh_;QString shown_model_;
 std::vector<QSlider*> body_,face_;
 bool updating_=false;
 static int to_slider(double v,character::Range r){return int(std::lround((v-r.low)/(r.high-r.low)*1000));}
 static double from_slider(int v,character::Range r){return r.low+v/1000.0*(r.high-r.low);}
public:
 CharacterWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Character,parent){
  auto* split=new QSplitter(this);
  auto* left=new QWidget;left->setMinimumWidth(330);auto* form=new QVBoxLayout(left);
  form->addWidget(heading(tr("Character"),left));
  auto* top=new QFormLayout;
  name_=new QLineEdit;type_=new QComboBox;
  for(const char* t:{"Slim","Athletic","Curvy","Muscular","Large"})type_->addItem(tr(t));
  seed_=new QSpinBox;seed_->setRange(1,999999);seed_->setValue(1);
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
  auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);
  auto* sliders=new QWidget;auto* sl=new QVBoxLayout(sliders);
  auto add_group=[&](const QString& title,unsigned count,bool body){
   auto* box=new QGroupBox(title);auto* f=new QFormLayout(box);
   for(unsigned i=0;i<count;++i){
    auto* s=new QSlider(Qt::Horizontal);s->setRange(0,1000);
    const QString label=QString::fromWCharArray(body?character::body_name(character::Body(i)):character::face_name(character::Face(i)));
    f->addRow(label,s);
    (body?body_:face_).push_back(s);
    connect(s,&QSlider::valueChanged,this,[this,s,i,body,label](int v){
     if(updating_)return;
     auto preview=doc_->character();
     if(body)preview.set_body(character::Body(i),from_slider(v,character::body_range(character::Body(i))));
     else preview.set_face(character::Face(i),v/1000.0);
     view_->set_model(preview);
     if(!s->isSliderDown())commit(i,body,v,label);
    });
    connect(s,&QSlider::sliderReleased,this,[this,s,i,body,label]{commit(i,body,s->value(),label);});
   }
   sl->addWidget(box);
  };
  add_group(tr("Body"),character::body_count,true);
  add_group(tr("Face"),character::face_count,false);
  sl->addStretch();
  scroll->setWidget(sliders);
  form->addWidget(scroll,1);
  connect(name_,&QLineEdit::editingFinished,this,[this]{
   const auto text=name_->text().trimmed();
   if(text.isEmpty()||text.toStdWString()==doc_->character().name())return;
   doc_->apply(tr("Rename character"),[&]{return doc_->character().set_name(text.toStdWString());});
  });
  view_=new CharacterView;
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
  views_=new QTabWidget;views_->addTab(view_,tr("Body preview"));views_->addTab(model_page,tr("3D model"));
  split->addWidget(left);split->addWidget(views_);split->setStretchFactor(1,1);
  auto* layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->addWidget(split);
 }
 void commit(unsigned i,bool body,int v,const QString& label){
  doc_->apply(tr("Set %1").arg(label),[&]{
   return body?doc_->character().set_body(character::Body(i),from_slider(v,character::body_range(character::Body(i))))
              :doc_->character().set_face(character::Face(i),v/1000.0);
  });
 }
 bool generate(){
  character::GenerationRequest request;
  request.name=name_->text().trimmed().isEmpty()?std::wstring(L"Generated character"):name_->text().trimmed().toStdWString();
  request.type=static_cast<character::BodyType>(type_->currentIndex());
  request.seed=std::uint32_t(seed_->value());
  request.variation=variation_->value()/100.0;
  character::CharacterModel next;
  if(!character::generate_character(request,next))return false;
  return doc_->apply(tr("Generate character"),[&]{doc_->character()=next;return true;});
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
  updating_=true;
  const auto& m=doc_->character();
  if(!name_->hasFocus())name_->setText(QString::fromStdWString(m.name()));
  for(unsigned i=0;i<body_.size();++i)body_[i]->setValue(to_slider(m.body(character::Body(i)),character::body_range(character::Body(i))));
  for(unsigned i=0;i<face_.size();++i)face_[i]->setValue(int(std::lround(m.face(character::Face(i))*1000)));
  view_->set_model(m);
  updating_=false;
 }
 QString handle_prompt(const QString& text)override{
  const auto plan=interpret_prompt(text,doc_->framework());
  character::CharacterModel next;
  if(!character::generate_character(plan.character,next))return {};
  if(!doc_->apply(tr("Character from prompt"),[&]{doc_->character()=next;return true;}))return {};
  return plan.summary;
 }
 bool self_test(QString& log)override{
  type_->setCurrentIndex(int(character::BodyType::Muscular));seed_->setValue(7);
  if(!generate()){log+="Character: generate failed\n";return false;}
  const double h=doc_->character().body(character::Body::Height);
  body_[0]->setValue(to_slider(2.0,character::body_range(character::Body::Height)));
  const bool set=std::abs(doc_->character().body(character::Body::Height)-2.0)<0.01;
  doc_->undo_stack()->undo();
  const bool undone=std::abs(doc_->character().body(character::Body::Height)-h)<1e-9;
  doc_->undo_stack()->redo();
  const bool redone=std::abs(doc_->character().body(character::Body::Height)-2.0)<0.01;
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
  auto* edit=new QHBoxLayout;
  edit->addWidget(button(tr("Enable/disable"),this,[this]{
   const auto id=view_selected();if(!id)return;
   const auto* o=doc_->session().stage_objects().find(id);if(!o)return;
   const bool enabled=!o->enabled;
   doc_->apply(tr("Toggle object"),[&]{return doc_->session().stage_objects().set_enabled(id,enabled);});
  }));
  edit->addWidget(button(tr("Remove"),this,[this]{
   const auto id=view_selected();if(!id)return;
   doc_->apply(tr("Remove object"),[&]{return doc_->session().stage_objects().remove(id);});
  }));
  side->addLayout(edit);
  table_=new QTableWidget(0,5);
  table_->setHorizontalHeaderLabels({tr("ID"),tr("Kind"),tr("X"),tr("Y"),tr("Size")});
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->verticalHeader()->hide();table_->horizontalHeader()->setStretchLastSection(true);
  side->addWidget(table_,1);
  view_=new StageView;
  auto* panel=new QWidget;panel->setLayout(side);panel->setFixedWidth(340);
  layout->addWidget(panel);layout->addWidget(view_,1);
  connect(view_,&StageView::object_clicked,this,[this](std::uint64_t id){
   for(int r=0;r<table_->rowCount();++r)if(table_->item(r,0)->text().toULongLong()==id){table_->selectRow(r);return;}
   table_->clearSelection();
  });
  connect(table_,&QTableWidget::itemSelectionChanged,this,[this]{view_->set_selected(view_selected());});
 }
 std::uint64_t view_selected()const{
  const auto rows=table_->selectionModel()->selectedRows();
  return rows.isEmpty()?0:table_->item(rows.first().row(),0)->text().toULongLong();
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
  return doc_->apply(tr("Generate stage"),[&]{return doc_->session().restore_stage_state(next,stage::StageCheckpointSystem{});});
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
 void add_object(stage::ObjectKind kind){
  const auto& objects=doc_->session().stage_objects().objects();
  std::uint64_t id=1;double right=0,ground=ground_->value();
  for(const auto& o:objects){id=std::max(id,o.visual.id+1);right=std::max(right,o.visual.bounds.x+o.visual.bounds.width);ground=std::min(ground,o.visual.bounds.y);}
  stage::InteractiveObject o;
  o.visual.id=id;o.kind=kind;
  const double x=objects.empty()?64:right*0.5,w=kind==stage::ObjectKind::Platform?128:32;
  o.visual.bounds={x,ground-(kind==stage::ObjectKind::Platform?120:32),w,kind==stage::ObjectKind::Platform?16.0:32.0};
  doc_->apply(tr("Add object"),[&]{return doc_->session().stage_objects().add(o);});
 }
 void refresh()override{
  const auto& s=doc_->session();
  view_->set_stage(s.stage_objects(),s.stage_config());
  const auto keep=view_selected();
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
  table_->resizeColumnsToContents();
 }
 QString handle_prompt(const QString& text)override{
  const auto plan=interpret_prompt(text,doc_->framework());
  preset_->setCurrentIndex(int(plan.stage.preset));seed_->setValue(int(plan.stage.seed%999999)+1);segments_->setValue(int(plan.stage.segments));
  return generate(false,&plan.stage)?plan.summary:QString();
 }
 bool self_test(QString& log)override{
  preset_->setCurrentIndex(1);seed_->setValue(42);segments_->setValue(32);
  const bool generated=generate(false);
  const auto count=doc_->session().stage_objects().size();
  add_object(stage::ObjectKind::Platform);
  const bool added=doc_->session().stage_objects().size()==count+1;
  log+=QStringLiteral("Stage: generate %1 (%2 objects), add platform %3\n").arg(generated?"ok":"FAILED").arg(count).arg(added?"ok":"FAILED");
  return generated&&count==32&&added;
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
 QComboBox* param_;QDoubleSpinBox* length_;TimelineView* timeline_;CharacterView* view_;QPushButton* play_;QTimer timer_;
 std::vector<MotionKey> keys_;
 static int param_count(){return int(character::body_count+character::face_count);}
 static QString param_name(int p){
  return p<int(character::body_count)?QString::fromWCharArray(character::body_name(character::Body(p)))
                                    :QString::fromWCharArray(character::face_name(character::Face(p-int(character::body_count))));
 }
 double value_of(const character::CharacterModel& m,int p)const{
  return p<int(character::body_count)?m.body(character::Body(p)):m.face(character::Face(p-int(character::body_count)));
 }
public:
 MotionWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Motion,parent){
  auto* layout=new QVBoxLayout(this);
  layout->addWidget(heading(tr("Motion Studio"),this));
  auto* bar=new QHBoxLayout;
  param_=new QComboBox;for(int p=0;p<param_count();++p)param_->addItem(param_name(p),p);
  length_=new QDoubleSpinBox;length_->setRange(0.5,600);length_->setValue(5);length_->setSuffix(" s");
  play_=button(tr("Play"),this,[this]{if(timer_.isActive()){timer_.stop();play_->setText(tr("Play"));}else{timer_.start();play_->setText(tr("Stop"));}});
  bar->addWidget(new QLabel(tr("Parameter")));bar->addWidget(param_);
  bar->addWidget(button(tr("Key current value at playhead"),this,[this]{
   add_key(param_->currentData().toInt(),timeline_->playhead(),value_of(doc_->character(),param_->currentData().toInt()));
  }));
  bar->addWidget(button(tr("Delete key"),this,[this]{
   const auto id=timeline_->selected();if(!id||id>keys_.size())return;
   auto next=keys_;next.erase(next.begin()+long(id-1));
   doc_->apply(tr("Delete key"),[&]{doc_->set_motion_keys(next);return true;});
  }));
  bar->addStretch();bar->addWidget(new QLabel(tr("Length")));bar->addWidget(length_);bar->addWidget(play_);
  layout->addLayout(bar);
  auto* split=new QSplitter(Qt::Vertical);
  view_=new CharacterView;timeline_=new TimelineView;
  split->addWidget(view_);split->addWidget(timeline_);split->setStretchFactor(0,2);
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
 // Linear interpolation between keys; parameters without keys keep the model value.
 character::CharacterModel evaluate(double t)const{
  auto m=doc_->character();
  std::map<int,std::vector<MotionKey>> by_param;
  for(const auto& k:keys_)by_param[k.param].push_back(k);
  for(auto& [p,list]:by_param){
   std::sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.time_s<b.time_s;});
   double v=list.front().value;
   if(t>=list.back().time_s)v=list.back().value;
   else for(std::size_t i=1;i<list.size();++i)if(t<list[i].time_s){
    const auto& a=list[i-1];const auto& b=list[i];
    v=t<=a.time_s?a.value:a.value+(b.value-a.value)*(t-a.time_s)/(b.time_s-a.time_s);break;
   }
   if(p<int(character::body_count))m.set_body(character::Body(p),v);else m.set_face(character::Face(p-int(character::body_count)),v);
  }
  return m;
 }
 void preview(double t){view_->set_model(evaluate(t));}
 void refresh()override{
  keys_=doc_->motion_keys();
  QStringList tracks;std::map<int,int> row;
  for(const auto& k:keys_)if(!row.count(k.param)){row[k.param]=int(tracks.size());tracks<<param_name(k.param);}
  if(tracks.isEmpty())tracks<<tr("(no keys yet)");
  std::vector<TimelineItem> items;double end=length_->value();
  for(std::size_t i=0;i<keys_.size();++i){
   items.push_back({i+1,row[keys_[i].param],keys_[i].time_s,0,QString::number(keys_[i].value,'f',2),QColor(240,180,60)});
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
  log+=QStringLiteral("Motion: keys %1, height at 0.5 s = %2\n").arg(keyed?"ok":"FAILED").arg(mid,0,'f',3);
  return keyed&&std::abs(mid-1.8)<1e-6;
 }
};

// ======================================================= Movie Studio
class MovieWorkspace final : public Workspace {
 TimelineView* timeline_;QLineEdit* text_;QDoubleSpinBox* duration_;QComboBox* asset_;QLabel* subtitle_;QPushButton* play_;QTimer timer_;
 static QStringList tracks(){return {QObject::tr("Video"),QObject::tr("Audio"),QObject::tr("Image"),QObject::tr("Subtitles")};}
 std::uint64_t next_clip_id()const{std::uint64_t id=0;for(const auto& c:doc_->session().media_timeline().clips())id=std::max(id,c.id);return id+1;}
public:
 MovieWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Movie,parent){
  auto* layout=new QVBoxLayout(this);
  layout->addWidget(heading(tr("Movie Studio"),this));
  subtitle_=new QLabel;subtitle_->setObjectName("SubtitlePreview");subtitle_->setAlignment(Qt::AlignCenter);subtitle_->setMinimumHeight(140);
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
  play_=button(tr("Play"),this,[this]{if(timer_.isActive()){timer_.stop();play_->setText(tr("Play"));}else{timer_.start();play_->setText(tr("Stop"));}});
  bar->addWidget(play_);
  layout->addLayout(bar);
  timeline_=new TimelineView;layout->addWidget(timeline_,1);
  timer_.setInterval(40);
  connect(&timer_,&QTimer::timeout,this,[this]{timeline_->set_playhead(timeline_->playhead()+0.04);show_subtitle();});
  connect(timeline_,&TimelineView::playhead_moved,this,[this]{show_subtitle();});
  connect(timeline_,&TimelineView::item_moved,this,[this](std::uint64_t id,double start){
   doc_->apply(tr("Move clip"),[&]{return doc_->session().move_media_clip(id,std::uint64_t(std::llround(start*1000)));});
  });
 }
 void hideEvent(QHideEvent* e)override{timer_.stop();play_->setText(tr("Play"));Workspace::hideEvent(e);}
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
  c.kind=r->kind==AssetKind::Audio?sim_make::MediaClipKind::Audio:r->kind==AssetKind::Animation?sim_make::MediaClipKind::Video:sim_make::MediaClipKind::Image;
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
 void show_subtitle(){
  const auto t=std::uint64_t(std::llround(timeline_->playhead()*1000));
  QStringList lines;
  for(const auto& c:doc_->session().media_timeline().clips())
   if(c.kind==sim_make::MediaClipKind::Subtitle&&t>=c.start_ms&&t<c.end_ms())lines<<QString::fromStdString(c.text);
  subtitle_->setText(lines.join('\n'));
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
  show_subtitle();
 }
 bool self_test(QString& log)override{
  const bool added=add_subtitle(tr("Hello from MTBStudioX"),0,2);
  refresh();
  timeline_->set_selected(next_clip_id()-1);timeline_->set_playhead(1);
  const bool split_ok=split();
  const auto clips=doc_->session().media_timeline().clips().size();
  log+=QStringLiteral("Movie: subtitle %1, split %2, %3 clips\n").arg(added?"ok":"FAILED").arg(split_ok?"ok":"FAILED").arg(clips);
  return added&&split_ok&&clips>=2;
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
   for(int i=0;voiced&&i<300;++i){
    QApplication::processEvents(QEventLoop::AllEvents,50);
    const auto* c=cue(id);
    if(c&&c->voice_asset_id)break;
    QThread::msleep(20);
   }
   const auto* c=cue(id);
   const auto* asset=c?doc_->session().assets().find(c->voice_asset_id):nullptr;
   voiced=asset&&asset->kind==AssetKind::Audio&&QFileInfo(doc_->absolute_asset_path(*asset)).size()>44;
   spoken=voiced?QStringLiteral("WAV %1 bytes").arg(QFileInfo(doc_->absolute_asset_path(*asset)).size()):QStringLiteral("FAILED: %1").arg(status_->text());
  }
#endif
  log+=QStringLiteral("Voice: line %1, %2 local voices, speech %3\n").arg(ok?"ok":"FAILED").arg(voices).arg(spoken);
  return ok&&voiced;
 }
};

// ======================================================= Clone Mode
class CloneWorkspace final : public Workspace {
 QLineEdit* source_;QCheckBox* stage_;QCheckBox* character_;QCheckBox* timeline_;QCheckBox* assets_;QLabel* status_;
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
  layout->addStretch();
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
 void refresh()override{}
 bool self_test(QString& log)override{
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
class BuildWorkspace final : public Workspace {
 QListWidget* checks_;QPlainTextEdit* log_;QString last_export_;
public:
 BuildWorkspace(EditorDocument* doc,QWidget* parent):Workspace(doc,Studio::Build,parent){
  auto* layout=new QVBoxLayout(this);
  layout->addWidget(heading(tr("Build Studio"),this));
  checks_=new QListWidget;checks_->setMaximumHeight(170);
  layout->addWidget(checks_);
  auto* row=new QHBoxLayout;
  row->addWidget(button(tr("Save"),this,[this]{doc_->save();refresh();}));
  row->addWidget(button(tr("Export package"),this,[this]{export_package();}));
  row->addWidget(button(tr("Build portable runtime"),this,[this]{build_portable();}));
  row->addWidget(button(tr("Launch native runtime"),this,[this]{
   const QString exe=native_runtime();
   if(exe.isEmpty()){log(tr("MTBStudioX Pro.exe was not found next to the editor."));return;}
   // Save first so the runtime opens exactly what is on screen.
   if(doc_->dirty()&&!doc_->save()){log(tr("Save failed; not launching."));return;}
   const QStringList args=doc_->path().isEmpty()?QStringList():QStringList{QDir::toNativeSeparators(doc_->path())};
   log(QProcess::startDetached(exe,args,QFileInfo(exe).absolutePath())?tr("Started %1 with %2").arg(exe,doc_->name()):tr("Could not start %1").arg(exe));
  }));
  row->addWidget(button(tr("Open export folder"),this,[this]{if(!last_export_.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(last_export_));}));
  row->addStretch();
  layout->addLayout(row);
  log_=new QPlainTextEdit;log_->setReadOnly(true);layout->addWidget(log_,1);
 }
 static QString native_runtime(){
  const QDir dir(QCoreApplication::applicationDirPath());
  for(const auto& name:{QStringLiteral("MTBStudioX Pro.exe"),QStringLiteral("MTBStudioX Pro")})
   if(QFileInfo(dir.absoluteFilePath(name)).isFile())return dir.absoluteFilePath(name);
  return {};
 }
 void log(const QString& text){log_->appendPlainText(text);}
 bool export_package(){
  QApplication::setOverrideCursor(Qt::WaitCursor);
  const bool ok=doc_->export_package(&last_export_);
  QApplication::restoreOverrideCursor();
  log(ok?tr("Exported: %1").arg(last_export_):tr("Export failed: %1").arg(doc_->last_error()));
  refresh();return ok;
 }
 bool build_portable(){
  if(!export_package())return false;
  const QString exe=native_runtime();
  if(exe.isEmpty()){log(tr("Portable runtime: MTBStudioX Pro.exe is not next to the editor, so only the project package was written."));return true;}
  const QDir from(QFileInfo(exe).absolutePath());const QDir to(last_export_);
  bool ok=true;
  for(const auto& name:{QFileInfo(exe).fileName(),QStringLiteral("resize_rgba.cso")}){
   if(!QFileInfo::exists(from.absoluteFilePath(name)))continue;
   QFile::remove(to.absoluteFilePath(name));
   ok=QFile::copy(from.absoluteFilePath(name),to.absoluteFilePath(name))&&ok;
  }
  log(ok?tr("Portable runtime written to %1").arg(last_export_):tr("Copying the native runtime failed."));
  return ok;
 }
 void refresh()override{
  checks_->clear();
  const auto& s=doc_->session();
  auto check=[&](bool ok,const QString& text){
   auto* item=new QListWidgetItem((ok?QStringLiteral("✓  "):QStringLiteral("✗  "))+text,checks_);
   item->setForeground(ok?QColor(120,210,140):QColor(235,120,110));
  };
  check(!doc_->path().isEmpty()&&!doc_->dirty(),doc_->dirty()?tr("Project has unsaved changes"):tr("Project saved"));
  int missing=0;for(const auto& r:s.assets().records())if(!QFileInfo::exists(doc_->absolute_asset_path(r)))++missing;
  check(missing==0,tr("%1 assets, %2 missing on disk").arg(s.assets().records().size()).arg(missing));
  const auto fw=doc_->framework();
  check(fw==Framework::Movie||s.stage_objects().size()>0,tr("%1 stage objects").arg(s.stage_objects().size()));
  check(true,tr("Character: %1").arg(QString::fromStdWString(doc_->character().name())));
  check(true,tr("%1 timeline clips, %2 dialogue lines").arg(s.media_timeline().clips().size()).arg(s.dialogue().size()));
  check(!native_runtime().isEmpty(),native_runtime().isEmpty()?tr("Native runtime not bundled with this editor"):tr("Native runtime found"));
 }
 bool self_test(QString& log_out)override{
  const bool ok=export_package()&&QFileInfo::exists(QDir(last_export_).absoluteFilePath("manifest.json"));
  // With the native runtime beside the editor (the packaged build), the
  // portable runtime folder must contain it next to the project.
  QString portable=QStringLiteral("skipped (no native runtime beside the editor)");
  bool portable_ok=true;
  if(!native_runtime().isEmpty()){
   portable_ok=build_portable()&&QFileInfo::exists(QDir(last_export_).absoluteFilePath(QFileInfo(native_runtime()).fileName()));
   portable=portable_ok?QStringLiteral("ok"):QStringLiteral("FAILED");
  }
  log_out+=QStringLiteral("Build: export %1 (%2), portable runtime %3\n").arg(ok?"ok":"FAILED",last_export_,portable);
  return ok&&portable_ok;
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
  default:return nullptr;
 }
}
}
