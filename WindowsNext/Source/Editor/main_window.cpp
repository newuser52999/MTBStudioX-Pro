#include "main_window.hpp"
#include "project_wizard.hpp"
#include "workspaces.hpp"
#include "build_stamp.hpp"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QLayout>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace mtb::editor {

MainWindow::MainWindow(QWidget* parent):QMainWindow(parent){
 startup_clock_.start();
 setObjectName("MainWindow");
 setDockOptions(AnimatedDocks|AllowNestedDocks|AllowTabbedDocks);
 pages_=new QStackedWidget;setCentralWidget(pages_);
 build_home();
 wizard_=new ProjectWizard;pages_->addWidget(wizard_);
 build_studio();
 build_docks();
 build_menus();
 default_state_=saveState(1);
 restore_layout();
 show_page(HomePage);
 statusBar()->showMessage(tr("Offline-first. No account or network needed."));

 connect(&doc_,&EditorDocument::changed,this,[this]{update_title();if(asset_dock_->isVisible())refresh_asset_dock();});
 connect(&doc_,&EditorDocument::message,this,&MainWindow::log);
 connect(&doc_,&EditorDocument::opened,this,[this]{
  for(auto* w:workspaces_)if(w)w->mark_stale();
  add_recent(doc_.path());load_code_panel();refresh_asset_dock();show_page(StudioPage);
  QSettings s;select_studio(s.value("studio/last",0).toInt());
 });
 connect(&doc_,&EditorDocument::closed,this,[this]{show_page(HomePage);update_title();});
 connect(wizard_,&ProjectWizard::cancelled,this,[this]{show_page(doc_.is_open()?StudioPage:HomePage);});
 connect(wizard_,&ProjectWizard::create_requested,this,[this](const NewProjectSpec& spec){
  if(!doc_.create(spec))QMessageBox::warning(this,tr("New project"),doc_.last_error());
 });
 autosave_.setInterval(60000);
 connect(&autosave_,&QTimer::timeout,this,[this]{if(doc_.autosave())statusBar()->showMessage(tr("Autosaved %1").arg(QTime::currentTime().toString()),4000);});
 autosave_.start();
 update_title();
}

// ------------------------------------------------------------ construction
void MainWindow::build_home(){
 auto* home=new QWidget;auto* l=new QVBoxLayout(home);
 l->setContentsMargins(48,40,48,40);
 auto* title=new QLabel(tr("MTBStudioX Pro"));title->setObjectName("Title");
 auto* sub=new QLabel(tr("Create games, stages, characters and movies. Everything runs on this PC."));
 l->addWidget(title);l->addWidget(sub);
 auto* row=new QHBoxLayout;
 auto* create=new QPushButton(tr("New project"));create->setObjectName("Primary");
 auto* open=new QPushButton(tr("Open project..."));
 row->addWidget(create);row->addWidget(open);row->addStretch();
 l->addLayout(row);
 l->addWidget(new QLabel(tr("Recent projects")));
 recent_=new QListWidget;l->addWidget(recent_,1);
 auto* version=new QLabel(tr("Editor %1 (%2)").arg(QString::fromLatin1(MTBX_EDITOR_VERSION),QString::fromLatin1(MTBX_EDITOR_COMMIT)));
 version->setObjectName("Muted");l->addWidget(version);
 connect(create,&QPushButton::clicked,this,&MainWindow::new_project);
 connect(open,&QPushButton::clicked,this,&MainWindow::open_dialog);
 connect(recent_,&QListWidget::itemActivated,this,[this](QListWidgetItem* item){
  if(maybe_save())open_project(item->data(Qt::UserRole).toString());
 });
 pages_->addWidget(home);
 refresh_recent();
}

void MainWindow::build_studio(){
 auto* page=new QWidget;auto* l=new QHBoxLayout(page);l->setContentsMargins(0,0,0,0);l->setSpacing(0);
 auto* nav=new QWidget;nav->setObjectName("StudioNav");auto* nl=new QVBoxLayout(nav);
 project_label_=new QLabel;project_label_->setObjectName("ProjectLabel");project_label_->setWordWrap(true);
 nl->addWidget(project_label_);
 studio_buttons_=new QButtonGroup(this);studio_buttons_->setExclusive(true);
 studio_stack_=new QStackedWidget;
 for(int i=0;i<studio_count;++i){
  auto* b=new QToolButton;b->setText(tr(studio_name(Studio(i))));b->setCheckable(true);
  b->setToolButtonStyle(Qt::ToolButtonTextOnly);b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
  b->setToolTip(tr("%1 (Ctrl+%2)").arg(tr(studio_name(Studio(i)))).arg((i+1)%10));
  studio_buttons_->addButton(b,i);nl->addWidget(b);
  studio_stack_->addWidget(new QWidget);  // placeholder until first opened
 }
 nl->addStretch();
 connect(studio_buttons_,&QButtonGroup::idClicked,this,&MainWindow::select_studio);
 l->addWidget(nav);l->addWidget(studio_stack_,1);
 pages_->addWidget(page);
}

void MainWindow::build_docks(){
 auto make=[this](const QString& title,const QString& name,QWidget* body,Qt::DockWidgetArea area){
  auto* d=new QDockWidget(title,this);d->setObjectName(name);d->setWidget(body);addDockWidget(area,d);return d;
 };
 // Shared Asset Database
 auto* assets=new QWidget;auto* al=new QVBoxLayout(assets);
 asset_filter_=new QLineEdit;asset_filter_->setPlaceholderText(tr("Filter assets"));asset_filter_->setClearButtonEnabled(true);
 asset_tree_=new QTreeWidget;asset_tree_->setHeaderLabels({tr("Asset"),tr("ID")});asset_tree_->header()->setStretchLastSection(false);
 asset_tree_->header()->setSectionResizeMode(0,QHeaderView::Stretch);
 al->addWidget(asset_filter_);al->addWidget(asset_tree_,1);
 connect(asset_filter_,&QLineEdit::textChanged,this,&MainWindow::refresh_asset_dock);
 asset_dock_=make(tr("Asset Database"),"AssetDatabaseDock",assets,Qt::RightDockWidgetArea);
 // Universal Prompt Workspace
 auto* prompt=new QWidget;auto* pl=new QVBoxLayout(prompt);
 auto* pr=new QHBoxLayout;prompt_target_=new QComboBox;prompt_target_->addItem(tr("Current workspace"),-1);
 for(int i=0;i<studio_count;++i)prompt_target_->addItem(tr(studio_name(Studio(i))),i);
 auto* run=new QPushButton(tr("Run prompt"));run->setShortcut(QKeySequence(Qt::CTRL|Qt::Key_Return));
 pr->addWidget(new QLabel(tr("Send to")));pr->addWidget(prompt_target_,1);pr->addWidget(run);
 prompt_=new QPlainTextEdit;prompt_->setPlaceholderText(tr("Describe what you want, e.g. \"a slim ninja named Kira on a long temple stage\". Runs offline."));
 prompt_history_=new QListWidget;prompt_history_->setMaximumHeight(90);
 pl->addLayout(pr);pl->addWidget(prompt_,1);pl->addWidget(prompt_history_);
 connect(run,&QPushButton::clicked,this,&MainWindow::run_prompt);
 connect(prompt_history_,&QListWidget::itemActivated,this,[this](QListWidgetItem* i){prompt_->setPlainText(i->data(Qt::UserRole).toString());});
 prompt_dock_=make(tr("Prompt Workspace"),"PromptDock",prompt,Qt::BottomDockWidgetArea);
 // Editable copy/paste code panel (the Core project text)
 auto* code=new QWidget;auto* cl=new QVBoxLayout(code);
 code_=new QPlainTextEdit;code_->setObjectName("Code");code_->setLineWrapMode(QPlainTextEdit::NoWrap);
 auto* cr=new QHBoxLayout;
 auto add=[&](const QString& t,auto f){auto* b=new QPushButton(t);connect(b,&QPushButton::clicked,this,f);cr->addWidget(b);};
 add(tr("Reload"),[this]{load_code_panel();});
 add(tr("Copy all"),[this]{QApplication::clipboard()->setText(code_->toPlainText());});
 add(tr("Paste"),[this]{code_->paste();});
 add(tr("Apply"),[this]{if(doc_.apply_project_text(code_->toPlainText()))log(tr("Project text applied."));});
 cr->addStretch();
 cl->addWidget(code_,1);cl->addLayout(cr);
 code_dock_=make(tr("Code"),"CodeDock",code,Qt::BottomDockWidgetArea);
 // Output log
 log_=new QPlainTextEdit;log_->setReadOnly(true);log_->setMaximumBlockCount(2000);
 log_dock_=make(tr("Output"),"OutputDock",log_,Qt::BottomDockWidgetArea);
 tabifyDockWidget(prompt_dock_,code_dock_);tabifyDockWidget(code_dock_,log_dock_);prompt_dock_->raise();
 connect(code_dock_,&QDockWidget::visibilityChanged,this,[this](bool v){if(v)load_code_panel();});
 connect(asset_dock_,&QDockWidget::visibilityChanged,this,[this](bool v){if(v)refresh_asset_dock();});

 // Hide/restore panels with checkboxes.
 panels_bar_=new QToolBar(tr("Panels"));panels_bar_->setObjectName("PanelsBar");
 panels_bar_->addWidget(new QLabel(tr(" Panels: ")));
 for(auto* d:{asset_dock_,prompt_dock_,code_dock_,log_dock_}){
  auto* box=new QCheckBox(d->windowTitle());box->setChecked(true);
  connect(box,&QCheckBox::toggled,d,&QDockWidget::setVisible);
  connect(d,&QDockWidget::visibilityChanged,box,[box,d]{box->setChecked(!d->isHidden());});
  panels_bar_->addWidget(box);
 }
 addToolBar(Qt::TopToolBarArea,panels_bar_);
}

void MainWindow::build_menus(){
 auto* file=menuBar()->addMenu(tr("&File"));
 file->addAction(tr("&New project..."),QKeySequence::New,this,&MainWindow::new_project);
 file->addAction(tr("&Open project..."),QKeySequence::Open,this,&MainWindow::open_dialog);
 file->addAction(tr("&Save"),QKeySequence::Save,this,[this]{doc_.save();});
 file->addAction(tr("Save &as..."),QKeySequence::SaveAs,this,[this]{
  const QString f=QFileDialog::getSaveFileName(this,tr("Save project as"),doc_.path(),tr("MTBStudioX projects (*.mtbx)"));
  if(!f.isEmpty())doc_.save_as(f);
 });
 file->addAction(tr("&Export package"),this,[this]{QString out;if(doc_.export_package(&out))statusBar()->showMessage(tr("Exported to %1").arg(out),8000);});
 file->addSeparator();
 file->addAction(tr("&Close project"),this,[this]{if(maybe_save())doc_.close();});
 file->addAction(tr("&Quit"),QKeySequence::Quit,this,&QWidget::close);
 auto* edit=menuBar()->addMenu(tr("&Edit"));
 auto* undo=doc_.undo_stack()->createUndoAction(this,tr("&Undo"));undo->setShortcut(QKeySequence::Undo);
 auto* redo=doc_.undo_stack()->createRedoAction(this,tr("&Redo"));redo->setShortcut(QKeySequence::Redo);
 edit->addAction(undo);edit->addAction(redo);
 auto* view=menuBar()->addMenu(tr("&View"));
 for(auto* d:{asset_dock_,prompt_dock_,code_dock_,log_dock_})view->addAction(d->toggleViewAction());
 view->addAction(panels_bar_->toggleViewAction());
 view->addSeparator();
 view->addAction(tr("&Reset layout"),this,[this]{if(pages_->currentIndex()==StudioPage)restoreState(default_state_,1);else studio_state_=default_state_;});
 auto* ws=menuBar()->addMenu(tr("&Workspace"));
 for(int i=0;i<studio_count;++i){
  auto* a=ws->addAction(tr(studio_name(Studio(i))),this,[this,i]{if(doc_.is_open())select_studio(i);});
  a->setShortcut(QKeySequence(Qt::CTRL|Qt::Key(Qt::Key_0+(i+1)%10)));
 }
 auto* help=menuBar()->addMenu(tr("&Help"));
 help->addAction(tr("&About and licences"),this,[this]{
  QMessageBox::about(this,tr("About MTBStudioX Pro Editor"),
   tr("<p><b>MTBStudioX Pro Editor</b> %1 (%2)</p>"
      "<p>Built with Qt %3, used under the GNU LGPL v3 and dynamically linked: you may replace the Qt DLLs "
      "shipped with this program. Qt source: <a href='https://download.qt.io/archive/qt/'>download.qt.io</a>. "
      "See THIRD_PARTY_NOTICES.txt next to the program.</p>"
      "<p>Everything runs offline; no paid or online service is used.</p>")
   .arg(QString::fromLatin1(MTBX_EDITOR_VERSION),QString::fromLatin1(MTBX_EDITOR_COMMIT),QString::fromLatin1(qVersion())));
 });
 help->addAction(tr("About &Qt"),qApp,&QApplication::aboutQt);
}

// ------------------------------------------------------------ navigation
void MainWindow::show_page(Page page){
 const bool was_studio=pages_->currentIndex()==StudioPage;
 const bool studio=page==StudioPage;
 // Panels belong to the studio: hide them on the home and wizard pages and
 // bring back exactly the layout the user left.
 if(was_studio&&!studio)studio_state_=saveState(1);
 pages_->setCurrentIndex(page);
 if(studio){
  if(!studio_state_.isEmpty())restoreState(studio_state_,1);
  else{for(auto* d:{asset_dock_,prompt_dock_,code_dock_,log_dock_})d->show();panels_bar_->show();}
 }else{
  if(studio_state_.isEmpty())studio_state_=saveState(1);
  for(auto* d:{asset_dock_,prompt_dock_,code_dock_,log_dock_})d->hide();
  panels_bar_->hide();
 }
 if(page==HomePage)refresh_recent();
}

Workspace* MainWindow::workspace(int index){
 if(index<0||index>=studio_count)return nullptr;
 if(!workspaces_[index]){
  auto* w=create_workspace(Studio(index),&doc_,nullptr);
  auto* old=studio_stack_->widget(index);
  studio_stack_->insertWidget(index,w);studio_stack_->removeWidget(old);old->deleteLater();
  workspaces_[index]=w;
 }
 return workspaces_[index];
}

void MainWindow::select_studio(int index){
 if(index<0||index>=studio_count)index=0;
 auto* w=workspace(index);
 studio_stack_->setCurrentWidget(w);
 studio_buttons_->button(index)->setChecked(true);
 QSettings().setValue("studio/last",index);
}

// ------------------------------------------------------------ projects
void MainWindow::new_project(){
 if(!maybe_save())return;
 wizard_->reset_name();show_page(WizardPage);
}
void MainWindow::open_dialog(){
 if(!maybe_save())return;
 const QString f=QFileDialog::getOpenFileName(this,tr("Open project"),QSettings().value("wizard/folder").toString(),tr("MTBStudioX projects (*.mtbx)"));
 if(!f.isEmpty())open_project(f);
}

bool MainWindow::open_project(const QString& file){
 bool prefer_autosave=false;
 if(doc_.has_newer_autosave(file)){
  prefer_autosave=self_test_||QMessageBox::question(this,tr("Recover project"),
   tr("%1 has newer autosaved changes, probably from a session that did not close normally.\n\nRecover them?").arg(QFileInfo(file).fileName()))==QMessageBox::Yes;
 }
 if(doc_.open(file,prefer_autosave))return true;
 if(!self_test_)QMessageBox::warning(this,tr("Open project"),doc_.last_error());
 return false;
}

bool MainWindow::maybe_save(){
 if(!doc_.is_open()||!doc_.dirty())return true;
 const auto r=QMessageBox::question(this,tr("Unsaved changes"),tr("Save changes to %1?").arg(doc_.name()),
  QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);
 if(r==QMessageBox::Cancel)return false;
 return r==QMessageBox::Discard||doc_.save();
}

void MainWindow::update_title(){
 if(!doc_.is_open()){setWindowTitle(tr("MTBStudioX Pro Editor"));project_label_->clear();return;}
 setWindowTitle(QStringLiteral("%1%2 - MTBStudioX Pro Editor").arg(doc_.name(),doc_.dirty()?QStringLiteral(" *"):QString()));
 project_label_->setText(QStringLiteral("<b>%1</b><br>%2").arg(doc_.name().toHtmlEscaped(),tr(framework_info(doc_.framework()).label)));
}

void MainWindow::add_recent(const QString& file){
 if(file.isEmpty())return;
 QSettings s;auto list=s.value("recent").toStringList();
 list.removeAll(file);list.prepend(file);
 while(list.size()>12)list.removeLast();
 s.setValue("recent",list);refresh_recent();
}
void MainWindow::refresh_recent(){
 recent_->clear();
 for(const auto& f:QSettings().value("recent").toStringList()){
  if(!QFileInfo::exists(f))continue;
  auto* item=new QListWidgetItem(QStringLiteral("%1  -  %2").arg(QFileInfo(f).completeBaseName(),QFileInfo(f).absolutePath()),recent_);
  item->setData(Qt::UserRole,f);
 }
}

// ------------------------------------------------------------ docks
void MainWindow::refresh_asset_dock(){
 asset_tree_->clear();
 if(!doc_.is_open())return;
 static const char* kinds[]={"Characters","Stages","Backgrounds","Animations","Audio","Effects","Tile sets","Buildings","Roads","Vehicles","User interface"};
 QTreeWidgetItem* groups[11]{};
 const QString filter=asset_filter_->text().trimmed();
 for(const auto& r:doc_.session().assets().records()){
  const QString name=QString::fromStdString(r.logical_name);
  if(!filter.isEmpty()&&!name.contains(filter,Qt::CaseInsensitive))continue;
  const auto k=std::min<unsigned>(unsigned(r.kind),10);
  if(!groups[k]){groups[k]=new QTreeWidgetItem(asset_tree_,{tr(kinds[k])});groups[k]->setExpanded(true);}
  auto* item=new QTreeWidgetItem(groups[k],{name,QString::number(r.id)});
  item->setToolTip(0,QString::fromStdString(r.relative_source));
 }
}

void MainWindow::load_code_panel(){
 if(code_dock_->isVisible()||self_test_)code_->setPlainText(doc_.project_text());
}

void MainWindow::run_prompt(){
 const QString text=prompt_->toPlainText().trimmed();
 if(text.isEmpty()||!doc_.is_open())return;
 int target=prompt_target_->currentData().toInt();
 if(target<0)target=studio_buttons_->checkedId();
 auto* w=workspace(target);
 const QString result=w?w->handle_prompt(text):QString();
 if(result.isEmpty()){log(tr("%1 has no prompt action; try Character Studio or Stage Studio.").arg(tr(studio_name(Studio(target)))));return;}
 select_studio(target);
 auto* item=new QListWidgetItem(QStringLiteral("%1 -> %2").arg(text.left(60),result));
 item->setData(Qt::UserRole,text);prompt_history_->insertItem(0,item);
 log(tr("Prompt applied to %1: %2").arg(tr(studio_name(Studio(target))),result));
}

void MainWindow::log(const QString& text){
 log_->appendPlainText(QStringLiteral("[%1] %2").arg(QTime::currentTime().toString("HH:mm:ss"),text));
 statusBar()->showMessage(text,6000);
}

// ------------------------------------------------------------ layout persistence
void MainWindow::save_layout(){
 QSettings s;s.setValue("window/geometry",saveGeometry());
 s.setValue("window/state",pages_->currentIndex()==StudioPage?saveState(1):studio_state_);
}
void MainWindow::restore_layout(){
 QSettings s;
 if(!restoreGeometry(s.value("window/geometry").toByteArray()))resize(1400,880);
 studio_state_=s.value("window/state").toByteArray();
 layout_sized_=!studio_state_.isEmpty()&&restoreState(studio_state_,1);
 if(!layout_sized_)studio_state_.clear();
}
void MainWindow::showEvent(QShowEvent* e){
 QMainWindow::showEvent(e);
 if(layout_sized_){if(startup_ms_<0)startup_ms_=startup_clock_.elapsed();return;}
 layout_sized_=true;
 // First run: workspace first, panels compact. Saved layouts override this.
 // Docks only take sizes once laid out, so size them while visible.
 for(auto* d:{asset_dock_,prompt_dock_,code_dock_,log_dock_})d->show();
 panels_bar_->show();
 layout()->activate();
 resizeDocks({asset_dock_},{260},Qt::Horizontal);
 resizeDocks({prompt_dock_},{170},Qt::Vertical);
 layout()->activate();
 default_state_=saveState(1);
 studio_state_=default_state_;
 if(pages_->currentIndex()!=StudioPage){
  for(auto* d:{asset_dock_,prompt_dock_,code_dock_,log_dock_})d->hide();
  panels_bar_->hide();
 }
 if(startup_ms_<0)startup_ms_=startup_clock_.elapsed();
}
void MainWindow::closeEvent(QCloseEvent* e){
 if(!self_test_&&!maybe_save()){e->ignore();return;}
 save_layout();e->accept();
}

// ------------------------------------------------------------ self-test
int MainWindow::run_self_test(const QString& folder){
 self_test_=true;
 QString report;bool ok=true;
 auto step=[&](const QString& name,bool passed){report+=QStringLiteral("%1 %2\n").arg(passed?"PASS":"FAIL",name);ok=ok&&passed;};
 QDir root(folder);root.removeRecursively();QDir().mkpath(folder);
 connect(&doc_,&EditorDocument::message,this,[&report](const QString& m){report+="  log: "+m+"\n";});

 // 1. Wizard -> project
 show_page(WizardPage);
 NewProjectSpec spec;
 spec.name=QString::fromUtf8("SelfTest \xC3\x9Cn\xC3\xAF" "code");spec.parent_folder=folder;
 spec.framework=Framework::Platformer;spec.mode=CreationMode::AiAssisted;spec.input=InputSource::Prompt;
 spec.input_text=QStringLiteral("A muscular brawler named Rex crossing rolling hills");
 wizard_->set_spec(spec);
 resize(1400,880);QApplication::processEvents();
 QDir().mkpath(root.absoluteFilePath("screens"));
 grab().save(root.absoluteFilePath("screens/00 Project wizard.png"));
 Q_EMIT wizard_->create_requested(wizard_->spec());
 step("wizard creates project",doc_.is_open()&&pages_->currentIndex()==StudioPage&&QFileInfo::exists(doc_.path()));
 if(!doc_.is_open()){report+=doc_.last_error()+"\n";goto done;}
 step("prompt generated character and stage",doc_.character().name()==L"Rex"&&doc_.session().stage_objects().size()==24);

 // 2. Every workspace in the required order, each running its own action
 for(int i=0;i<studio_count;++i){
  select_studio(i);
  QApplication::processEvents();
  QString detail;
  const bool passed=workspaces_[i]&&studio_stack_->currentWidget()==workspaces_[i]&&workspaces_[i]->self_test(detail);
  report+=detail;
  step(QStringLiteral("workspace %1 %2").arg(i+1).arg(studio_name(Studio(i))),passed);
  QApplication::processEvents();
  QDir().mkpath(root.absoluteFilePath("screens"));
  grab().save(root.absoluteFilePath(QStringLiteral("screens/%1 %2.png").arg(i+1,2,10,QChar('0')).arg(studio_name(Studio(i)))));
 }
 {
  // 3. Universal prompt and code panel round trip
  prompt_target_->setCurrentIndex(prompt_target_->findData(int(Studio::Stage)));
  prompt_->setPlainText(QStringLiteral("a short temple arena"));
  run_prompt();
  step("prompt workspace drives Stage Studio",doc_.session().stage_objects().size()==8);
  load_code_panel();
  const QString text=code_->toPlainText();
  step("code panel apply round trip",!text.isEmpty()&&doc_.apply_project_text(text)&&doc_.project_text()==text);
  step("invalid code rejected",!doc_.apply_project_text(QStringLiteral("not a project")));
  // 4. Undo/redo across the whole document
  const QString before=doc_.project_text();
  doc_.undo_stack()->undo();const bool undone=doc_.project_text()!=before;
  doc_.undo_stack()->redo();
  step("undo/redo stack",undone&&doc_.project_text()==before&&doc_.undo_stack()->count()>5);

  step(QStringLiteral("compact default panels (prompt %1 px)").arg(prompt_dock_->height()),prompt_dock_->height()<=260);
  // 5. Panels hide/restore and layout persistence
  code_dock_->hide();
  const QByteArray hidden=saveState(1);
  code_dock_->show();restoreState(hidden,1);
  step("dock hide restored from saved layout",code_dock_->isHidden());
  code_dock_->show();

  // 6. Save -> autosave recovery -> reopen
  const QString file=doc_.path();
  const QString saved_text=doc_.project_text();
  const auto saved_character=doc_.character().name();
  const auto keys=doc_.motion_keys().size();
  step("save",doc_.save()&&!doc_.dirty());
  doc_.apply(QStringLiteral("unsaved edit"),[&]{return doc_.character().set_name(L"Recovered");});
  step("autosave writes recovery file",doc_.autosave()&&QFileInfo::exists(file+".autosave.mtbx"));
  doc_.close();
  step("reopen recovers autosave",open_project(file)&&doc_.character().name()==L"Recovered"&&doc_.dirty());
  doc_.undo_stack()->clear();
  QFile::remove(file+".autosave.mtbx");QFile::remove(file+".autosave.mtbx.editor.json");
  doc_.close();
  step("reopen saved project",open_project(file)&&doc_.project_text()==saved_text&&doc_.character().name()==saved_character&&doc_.motion_keys().size()==keys);
  // Corrupt primary -> Core backup chain
  doc_.apply(QStringLiteral("second save"),[&]{return doc_.character().set_name(L"Second");});
  doc_.save();doc_.close();
  {QFile f(file);f.open(QIODevice::WriteOnly|QIODevice::Truncate);f.write("garbage");}
  step("corrupt project recovered from backup",open_project(file)&&doc_.session().stage_objects().size()>0);
  doc_.save();

  // 7. Export
  QString out;
  step("export package",doc_.export_package(&out)&&QFileInfo::exists(QDir(out).absoluteFilePath("manifest.json"))&&
   QFileInfo::exists(QDir(out).absoluteFilePath(doc_.name()+".mtbx")));
  sim_make::HybridProjectSession exported;
  step("exported project loads in Core",sim_make::load_project_file(to_path(QDir(out).absoluteFilePath(doc_.name()+".mtbx")),exported)&&
   exported.stage_objects().size()==doc_.session().stage_objects().size());

  // 8. Clone input creates a second project from the first
  const auto objects=doc_.session().stage_objects().size();
  doc_.close();
  NewProjectSpec clone=spec;clone.name="SelfTest Clone";clone.mode=CreationMode::Manual;clone.input=InputSource::Clone;clone.input_path=file;
  step("clone project",doc_.create(clone)&&doc_.session().stage_objects().size()==objects&&doc_.session().assets().records().size()>0);
  // 9. Planned frameworks are refused, not faked
  NewProjectSpec racing=spec;racing.name="Racing";racing.framework=Framework::Racing;
  step("planned framework refused",!doc_.create(racing));
 }
done:
 report=QStringLiteral("MTBStudioX Pro Editor self-test %1 (%2) Qt %3\n").arg(MTBX_EDITOR_VERSION,MTBX_EDITOR_COMMIT,qVersion())+report
  +QStringLiteral("Startup: main window shown %1 ms after it was created\n").arg(startup_ms_)
  +QStringLiteral("RESULT %1\n").arg(ok?"PASS":"FAIL");
 QFile f(QDir(folder).absoluteFilePath("editor-self-test.txt"));
 if(f.open(QIODevice::WriteOnly|QIODevice::Text))f.write(report.toUtf8());
 QTextStream(stdout)<<report;
 return ok?0:1;
}
}
