#include "project_wizard.hpp"
#include <QButtonGroup>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QVBoxLayout>

namespace mtb::editor {

ProjectWizard::ProjectWizard(QWidget* parent):QWidget(parent){
 QSettings settings;
 auto* outer=new QVBoxLayout(this);
 auto* title=new QLabel(tr("New project"));title->setObjectName("Title");
 outer->addWidget(title);
 auto* grid=new QGridLayout;outer->addLayout(grid,1);

 auto* basics=new QGroupBox(tr("Project"));auto* bf=new QFormLayout(basics);
 name_=new QLineEdit;name_->setMaxLength(96);
 folder_=new QLineEdit(settings.value("wizard/folder",QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).absoluteFilePath("MTBStudioX Projects")).toString());
 auto* browse=new QPushButton(tr("Browse..."));
 auto* folder_row=new QHBoxLayout;folder_row->addWidget(folder_,1);folder_row->addWidget(browse);
 dimension_=new QComboBox;dimension_->addItems({tr("2D"),tr("2.5D"),tr("3D")});
 dimension_->setCurrentIndex(settings.value("wizard/dimension",0).toInt());
 players_=new QSpinBox;players_->setRange(1,4);players_->setValue(settings.value("wizard/players",1).toInt());
 bf->addRow(tr("Name"),name_);bf->addRow(tr("Location"),folder_row);bf->addRow(tr("World"),dimension_);bf->addRow(tr("Local players"),players_);
 grid->addWidget(basics,0,0);

 auto group=[&](const QString& title,QButtonGroup*& g,int count,auto label,auto enabled,auto tip,int initial){
  auto* box=new QGroupBox(title);auto* l=new QVBoxLayout(box);
  g=new QButtonGroup(this);g->setExclusive(true);
  for(int i=0;i<count;++i){
   auto* r=new QRadioButton(label(i));r->setEnabled(enabled(i));r->setToolTip(tip(i));
   g->addButton(r,i);l->addWidget(r);
  }
  if(auto* b=g->button(initial);b&&b->isEnabled())b->setChecked(true);else g->button(1<count?1:0)->setChecked(true);
  l->addStretch();return box;
 };
 const int fw_count=static_cast<int>(Framework::Count);
 grid->addWidget(group(tr("Framework"),framework_,fw_count,
  [](int i){const auto& f=framework_info(Framework(i));return QString::fromUtf8(f.label)+(f.available?QString():tr(" (planned)"));},
  [](int i){return framework_info(Framework(i)).available;},
  [](int i){return QString::fromUtf8(framework_info(Framework(i)).note);},
  settings.value("wizard/framework",int(Framework::Platformer)).toInt()),1,0);
 grid->addWidget(group(tr("Creation mode"),mode_,static_cast<int>(CreationMode::Count),
  [](int i){return QString::fromUtf8(creation_mode_name(CreationMode(i)));},[](int){return true;},
  [](int i){return i==0?tr("Start empty and build by hand"):i==1?tr("Generate a character and stage from your prompt (offline)"):tr("Generate a starting point, then edit by hand");},
  settings.value("wizard/mode",0).toInt()),0,1);
 grid->addWidget(group(tr("Input"),input_,static_cast<int>(InputSource::Count),
  [](int i){return QString::fromUtf8(input_source_name(InputSource(i)));},[](int){return true;},
  [](int i){static const char* t[]={"Describe the project in words","Read the description from a .txt file","Start with an image as the stage background","Import a .glb character model","Copy an existing .mtbx project"};return tr(t[i]);},
  settings.value("wizard/input",0).toInt()),1,1);

 auto* input_box=new QGroupBox(tr("Input details"));auto* il=new QVBoxLayout(input_box);
 input_page_=new QStackedWidget;
 prompt_=new QPlainTextEdit;prompt_->setPlaceholderText(tr("e.g. A muscular brawler named Rex fighting across rolling hills"));
 auto* file_page=new QWidget;auto* fl=new QVBoxLayout(file_page);
 file_=new QLineEdit;file_hint_=new QLabel;file_hint_->setWordWrap(true);
 auto* pick=new QPushButton(tr("Choose file..."));
 auto* fr=new QHBoxLayout;fr->addWidget(file_,1);fr->addWidget(pick);
 fl->addWidget(file_hint_);fl->addLayout(fr);fl->addStretch();
 input_page_->addWidget(prompt_);input_page_->addWidget(file_page);
 il->addWidget(input_page_);
 grid->addWidget(input_box,0,2,2,1);
 grid->setColumnStretch(2,1);grid->setColumnMinimumWidth(1,180);grid->setColumnMinimumWidth(0,300);

 summary_=new QLabel;summary_->setWordWrap(true);
 outer->addWidget(summary_);
 auto* buttons=new QHBoxLayout;
 auto* back=new QPushButton(tr("Back"));
 auto* create=new QPushButton(tr("Create Project"));create->setDefault(true);create->setObjectName("Primary");
 buttons->addWidget(back);buttons->addStretch();buttons->addWidget(create);
 outer->addLayout(buttons);

 connect(browse,&QPushButton::clicked,this,[this]{
  const QString d=QFileDialog::getExistingDirectory(this,tr("Project location"),folder_->text());
  if(!d.isEmpty())folder_->setText(d);
 });
 connect(pick,&QPushButton::clicked,this,[this]{
  static const char* filters[]={"","Text (*.txt)","Images (*.png *.jpg *.jpeg *.bmp)","glTF binary (*.glb)","MTBStudioX projects (*.mtbx)"};
  const QString f=QFileDialog::getOpenFileName(this,tr("Input file"),{},tr(filters[input_->checkedId()]));
  if(!f.isEmpty())file_->setText(f);
 });
 connect(input_,&QButtonGroup::idClicked,this,[this]{update_input_page();});
 connect(framework_,&QButtonGroup::idClicked,this,[this]{
  const auto& f=framework_info(Framework(framework_->checkedId()));
  const auto* e=sim_make::EngineRegistry{}.descriptor(f.engine);
  players_->setMaximum(e?int(e->max_local_players):1);
  summary_->setText(QString::fromUtf8(f.note));
 });
 connect(back,&QPushButton::clicked,this,&ProjectWizard::cancelled);
 connect(file_,&QLineEdit::textChanged,this,[this]{update_input_page();});
 connect(create,&QPushButton::clicked,this,[this]{
  NewProjectSpec s;
  const QString error=read_spec(s);
  if(!error.isEmpty()){file_hint_->setText(error);file_->setFocus();return;}
  remember();Q_EMIT create_requested(s);
 });
 Q_EMIT framework_->idClicked(framework_->checkedId());
 update_input_page();
}

void ProjectWizard::update_input_page(){
 const auto input=InputSource(input_->checkedId());
 const bool text=input==InputSource::Prompt;
 input_page_->setCurrentIndex(text?0:1);
 static const char* hints[]={"","Choose a .txt file with the project description.","Choose an image. It is copied into the project as stage layer 0.",
  "Choose a .glb character model. It is copied into the project's assets.","Choose an existing .mtbx project to copy its stage, character, timeline and assets."};
 file_hint_->setText(tr(hints[int(input)]));
}

void ProjectWizard::remember()const{
 QSettings s;
 s.setValue("wizard/folder",folder_->text());s.setValue("wizard/framework",framework_->checkedId());
 s.setValue("wizard/mode",mode_->checkedId());s.setValue("wizard/input",input_->checkedId());
 s.setValue("wizard/dimension",dimension_->currentIndex());s.setValue("wizard/players",players_->value());
}

void ProjectWizard::reset_name(){name_->clear();name_->setFocus();}

NewProjectSpec ProjectWizard::spec()const{
 NewProjectSpec s;
 read_spec(s);
 return s;
}

// A single Create click validates and submits the same snapshot of the file.
QString ProjectWizard::read_spec(NewProjectSpec& s)const{
 s={};
 s.name=name_->text().trimmed();s.parent_folder=folder_->text().trimmed();
 s.framework=Framework(framework_->checkedId());s.mode=CreationMode(mode_->checkedId());s.input=InputSource(input_->checkedId());
 s.dimension=sim_make::WorldDimension(dimension_->currentIndex());s.players=unsigned(players_->value());
 if(s.input==InputSource::Prompt){s.input_text=prompt_->toPlainText();return {};}

 s.input_path=file_->text().trimmed();
 if(s.input_path.isEmpty())return tr("Choose an input file first.");
 QFile f(s.input_path);
 if(!QFileInfo(s.input_path).isFile()||!f.open(QIODevice::ReadOnly))
  return tr("That file cannot be read. Choose an existing, readable file.");
 if(s.input!=InputSource::Text)return {};
 constexpr qint64 limit=1024*1024;
 const QByteArray bytes=f.read(limit);
 if(f.error()!=QFileDevice::NoError)return tr("The text file could not be read. Try again or choose another file.");
 if(bytes.size()>=limit)return tr("The text file must be smaller than 1 MiB.");
 QStringDecoder decoder(QStringDecoder::Utf8,QStringConverter::Flag::Stateless);
 const QString text=decoder.decode(bytes);
 if(decoder.hasError())return tr("The text file is not valid UTF-8. Save it as UTF-8 and choose it again.");
 if(text.trimmed().isEmpty())return tr("The text file is empty. Add a description or choose another file.");
 s.input_text=text;
 return {};
}

void ProjectWizard::set_spec(const NewProjectSpec& s){
 name_->setText(s.name);folder_->setText(s.parent_folder);
 framework_->button(int(s.framework))->setChecked(true);mode_->button(int(s.mode))->setChecked(true);input_->button(int(s.input))->setChecked(true);
 dimension_->setCurrentIndex(int(s.dimension));players_->setValue(int(s.players));
 prompt_->setPlainText(s.input_text);file_->setText(s.input_path);
 update_input_page();
}
}
