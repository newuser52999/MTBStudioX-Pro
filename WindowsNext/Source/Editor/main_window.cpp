#include "main_window.hpp"
#include "cinema_dialog.hpp"
#include "project_wizard.hpp"
#include "shell_widgets.hpp"
#include "system_panel.hpp"
#include "workspaces.hpp"
#include "editor_views.hpp"
#include "glb_mesh.hpp"
#include "model_preview_fixture.hpp"
#include <QWheelEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include "build_stamp.hpp"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QImageReader>
#include <QPixmapCache>
#include <QStyledItemDelegate>
#include <QStyle>
#include <QKeySequence>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QWindow>
#include <QShortcut>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStorageInfo>
#include <QTableWidget>
#include <QTextStream>
#include <QThreadPool>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace mtb::editor {
namespace {
QKeySequence studio_shortcut(int i){
 return i<10?QKeySequence(Qt::CTRL|Qt::Key(Qt::Key_0+(i+1)%10)):QKeySequence(Qt::CTRL|Qt::SHIFT|Qt::Key_1);
}

QIcon studio_icon(char16_t id){
 using namespace glyph;
 QColor tint("#abbcff");
 switch(id){
 case character:case game:case motion:tint=QColor("#ffbb89");break;
 case cube:case assets:case texture:case code:tint=QColor("#72d6fa");break;
 case stage:case world:case build:tint=QColor("#72e1bf");break;
 case audio:case voice:case movie:tint=QColor("#f3a7cf");break;
 case ai:case blueprint:tint=QColor("#c4a7ff");break;
 }
 auto icon=glyph_icon(id,tint);
 const auto active=glyph_icon(id,Qt::white);
 for(int scale:{1,2,3})icon.addPixmap(active.pixmap(QSize(18,18),qreal(scale)),QIcon::Normal,QIcon::On);
 return icon;
}

QLineEdit* search_box(const QString& label){
 auto* box=new QLineEdit;
 box->setPlaceholderText(label);box->setAccessibleName(label);box->setClearButtonEnabled(true);
 box->addAction(glyph_icon(glyph::search,QColor("#98accc"),16),QLineEdit::LeadingPosition);
 return box;
}

// Only decode visible rows. Keep the type icon for missing or oversized images.
QPixmap thumbnail(const QString& path){
 const QFileInfo info(path);
 if(!info.isFile()||info.size()>8*1024*1024)return {};
 const QString key=QStringLiteral("asset:%1:%2:%3").arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size()).arg(path);
 QPixmap result;
 if(QPixmapCache::find(key,&result))return result;
 QImageReader reader(path);
 const auto size=reader.size();
 if(!size.isValid()||size.isEmpty()||qint64(size.width())*size.height()>4096000)return {};
 const QSize target=size.scaled(72,72,Qt::KeepAspectRatio).expandedTo(QSize(1,1));
 reader.setScaledSize(target);
 reader.setAutoTransform(true);
 result=QPixmap::fromImage(reader.read());
 if(!result.isNull())QPixmapCache::insert(key,result);
 return result;
}

class AssetDelegate final:public QStyledItemDelegate {
public:
 using QStyledItemDelegate::QStyledItemDelegate;
 void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index)const override{
  const auto path=index.data(Qt::UserRole).toString();
  if(!path.isEmpty()){
   const auto image=thumbnail(path);
   if(!image.isNull()){
    auto style=option;
    initStyleOption(&style,index);
    style.icon=QIcon(image);
    (option.widget?option.widget->style():QApplication::style())->drawControl(QStyle::CE_ItemViewItem,&style,painter,option.widget);
    return;
   }
  }
  QStyledItemDelegate::paint(painter,option,index);
 }
};

enum Panel { NoPanel, CodePanel, PromptPanel };
const std::vector<StudioGroup>& groups(){
 static const std::vector<StudioGroup> list={
  {"Game Studio",glyph::game,{3,4,0,10,9},NoPanel},
  {"3D Asset Studio",glyph::cube,{1,2,0,10},NoPanel},
  {"Animation Studio",glyph::motion,{5,0,10},NoPanel},
  {"Movie Studio",glyph::movie,{6,7,10},NoPanel},
  {"Audio Studio",glyph::audio,{7},NoPanel},
  {"Clone Mode",glyph::clone,{8},NoPanel},
  {"Code Studio",glyph::code,{},CodePanel},
  {"AI Workspace",glyph::ai,{},PromptPanel},
  {"Build / Export",glyph::build,{9},NoPanel},
 };
 return list;
}
const char16_t studio_icons[studio_count]={glyph::character,glyph::assets,glyph::texture,glyph::stage,glyph::world,
 glyph::motion,glyph::movie,glyph::voice,glyph::clone,glyph::build,glyph::blueprint};
QString human_size(qint64 bytes){
 if(bytes<0)return QStringLiteral("-");
 static const char* units[]={"B","KB","MB","GB","TB"};
 double v=double(bytes);int u=0;while(v>=1024&&u<4){v/=1024;++u;}
 return QStringLiteral("%1 %2").arg(v,0,'f',u?1:0).arg(units[u]);
}
QToolBar* fixed_bar(const QString& title,const QString& name){
 auto* bar=new QToolBar(title);bar->setObjectName(name);
 bar->setMovable(false);bar->setFloatable(false);bar->toggleViewAction()->setVisible(false);
 bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);bar->setIconSize(QSize(18,18));
 return bar;
}
}

MainWindow::MainWindow(QWidget* parent):QMainWindow(parent){
 startup_clock_.start();
 setObjectName("MainWindow");
 setContextMenuPolicy(Qt::NoContextMenu);   // panels are managed in Panel Manager
 setDockOptions(AnimatedDocks|AllowNestedDocks|AllowTabbedDocks);
 setCorner(Qt::BottomLeftCorner,Qt::LeftDockWidgetArea);
 setCorner(Qt::BottomRightCorner,Qt::RightDockWidgetArea);
 pages_=new QStackedWidget;setCentralWidget(pages_);
 build_header();
 build_rows();
 build_home();
 wizard_=new ProjectWizard;
 {
  auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidget(wizard_);scroll->setMinimumSize(200,120);pages_->addWidget(scroll);
 }
 build_studio();
 build_docks();
 build_menus();
 build_status();
 default_state_=saveState(1);
 restore_layout();
 show_page(HomePage);

 connect(&doc_,&EditorDocument::changed,this,[this]{
  update_title();update_status();
  if(asset_dock_->isVisible())refresh_asset_dock();
  if(explorer_dock_->isVisible())refresh_explorer();
  if(diagnostics_dock_->isVisible())refresh_diagnostics();
 });
 connect(&doc_,&EditorDocument::message,this,&MainWindow::log);
 connect(&doc_,&EditorDocument::render_status,this,[this](const QString& s){render_status_=s;update_status();});
 connect(&doc_,&EditorDocument::opened,this,[this]{
  for(auto* w:workspaces_)if(w)w->mark_stale();
  add_recent(doc_.path());load_code_panel();refresh_asset_dock();refresh_explorer();refresh_backups();refresh_diagnostics();
  show_page(StudioPage);
  select_studio(QSettings().value("studio/last",0).toInt());
 });
 connect(&doc_,&EditorDocument::closed,this,[this]{show_page(HomePage);update_title();update_status();});
 connect(wizard_,&ProjectWizard::cancelled,this,[this]{show_page(doc_.is_open()?StudioPage:HomePage);});
 connect(wizard_,&ProjectWizard::create_requested,this,[this](const NewProjectSpec& spec){
  if(!doc_.create(spec))QMessageBox::warning(this,tr("New project"),doc_.last_error());
 });
 autosave_.setInterval(60000);
 connect(&autosave_,&QTimer::timeout,this,[this]{if(doc_.autosave()){statusBar()->showMessage(tr("Autosaved %1").arg(QTime::currentTime().toString()),4000);refresh_backups();}});
 autosave_.start();
 update_title();update_status();
}

// ------------------------------------------------------------ header and menu rows
void MainWindow::build_header(){
 header_bar_=fixed_bar(tr("Header"),"HeaderBar");
 auto* w=new QWidget;w->setObjectName("Header");
 auto* l=new QHBoxLayout(w);l->setContentsMargins(10,4,14,4);l->setSpacing(10);
 l->addWidget(new LogoMark);
 auto* title=new QLabel(QStringLiteral("<span style='font-size:15pt;font-weight:700;color:#ffffff'>MTBStudioX Pro™</span><br>"
  "<span style='color:#aeb8e6'>%1</span>").arg(tr("Advanced Creation Suite")));
 title->setObjectName("HeaderTitle");
 l->addWidget(title);
 version_pill_=new Pill;version_pill_->set(QStringLiteral("v%1").arg(QString::fromLatin1(MTBX_EDITOR_VERSION)),"off",
  tr("Editor build %1").arg(QString::fromLatin1(MTBX_EDITOR_COMMIT)));
 l->addWidget(version_pill_);
 lsr_pill_=new Pill;physics_pill_=new Pill;engine_pill_=new Pill;
 for(auto* p:{lsr_pill_,physics_pill_,engine_pill_})l->addWidget(p);
 l->addStretch(1);
 hardware_label_=new QLabel;hardware_label_->setObjectName("HeaderHardware");hardware_label_->setMinimumWidth(1);
 l->addWidget(hardware_label_);
 project_label_=new QLabel;project_label_->setObjectName("HeaderProject");
 project_label_->setMinimumWidth(1);
 l->addWidget(project_label_);
 // Window buttons for full screen, where Windows hides the title bar.
 window_buttons_=new QWidget;window_buttons_->setObjectName("WindowButtons");
 auto* wb=new QHBoxLayout(window_buttons_);wb->setContentsMargins(8,0,0,0);wb->setSpacing(2);
 auto win_button=[&](const QString& text,const QString& tip,const char* name,auto f){
  auto* b=new QToolButton;b->setText(text);b->setToolTip(tip);b->setObjectName(name);b->setAutoRaise(true);
  connect(b,&QToolButton::clicked,this,f);wb->addWidget(b);return b;
 };
 win_button(QStringLiteral("\u2013"),tr("Minimise"),"WindowButton",[this]{showMinimized();});
 win_button(QStringLiteral("\u2750"),tr("Exit full screen (F11 or Esc)"),"WindowButton",[this]{set_fullscreen(false);});
 win_button(QStringLiteral("\u2715"),tr("Close"),"CloseButton",[this]{close();});
 window_buttons_->hide();
 l->addWidget(window_buttons_);
 header_bar_->addWidget(w);
 addToolBar(Qt::TopToolBarArea,header_bar_);
 addToolBarBreak();
}

void MainWindow::build_rows(){
 // Row 1: studios. Row 2: the ten workspaces in their required order.
 studio_bar_=fixed_bar(tr("Studios"),"StudioBar");
 auto* home=new QToolButton;home->setObjectName("StudioTab");home->setText(tr("Home"));
 home->setToolTip(home->text());home->setIcon(glyph_icon(glyph::home));home->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
 connect(home,&QToolButton::clicked,this,[this]{show_page(HomePage);});
 studio_bar_->addWidget(home);
 group_buttons_=new QButtonGroup(this);group_buttons_->setExclusive(true);
 const auto& list=groups();
 for(int g=0;g<int(list.size());++g){
  auto* b=new QToolButton;b->setObjectName(g==int(list.size())-1?"BuildTab":"StudioTab");
  b->setText(tr(list[g].name));b->setToolTip(b->text());b->setAccessibleName(b->text());b->setIcon(studio_icon(list[g].icon));b->setCheckable(true);
  b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  group_buttons_->addButton(b,g);
  if(g==int(list.size())-1){auto* spacer=new QWidget;spacer->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);studio_bar_->addWidget(spacer);}
  studio_bar_->addWidget(b);
 }
 connect(group_buttons_,&QButtonGroup::idClicked,this,&MainWindow::select_group);
 connect(group_buttons_,&QButtonGroup::idToggled,this,[this](int,bool on){if(on)fit_rows();});
 addToolBar(Qt::TopToolBarArea,studio_bar_);
 addToolBarBreak();

 workspace_bar_=fixed_bar(tr("Workspaces"),"WorkspaceBar");
 studio_buttons_=new QButtonGroup(this);studio_buttons_->setExclusive(true);
 for(int i=0;i<studio_count;++i){
  auto* b=new QToolButton;b->setObjectName("WorkspaceTab");
  b->setText(tr(studio_name(Studio(i))));b->setAccessibleName(b->text());b->setIcon(studio_icon(studio_icons[i]));
  b->setCheckable(true);b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  b->setToolTip(tr("%1 (%2)").arg(b->text(),studio_shortcut(i).toString(QKeySequence::NativeText)));
  studio_buttons_->addButton(b,i);workspace_bar_->addWidget(b);
 }
 connect(studio_buttons_,&QButtonGroup::idClicked,this,&MainWindow::select_studio);
 connect(studio_buttons_,&QButtonGroup::idToggled,this,[this](int,bool on){if(on)fit_rows();});
 addToolBar(Qt::TopToolBarArea,workspace_bar_);
}

void MainWindow::build_home(){
 auto* home=new QWidget;home->setObjectName("HomePage");
 auto* l=new QVBoxLayout(home);
 l->setContentsMargins(56,40,56,32);l->setSpacing(12);
 auto* title=new QLabel(tr("Create. Play. Produce."));title->setObjectName("Title");
 auto* sub=new QLabel(tr("Games, stages, characters, movies and voice. Everything runs on this PC; no account or network needed."));
 sub->setObjectName("Muted");
 l->addWidget(title);l->addWidget(sub);
 auto* row=new QHBoxLayout;
 auto* create=new QPushButton(glyph_icon(glyph::folder),tr("New project"));create->setObjectName("Primary");
 auto* open=new QPushButton(tr("Open project..."));
 continue_=new QPushButton;continue_->setObjectName("Primary");continue_->hide();
 row->addWidget(create);row->addWidget(open);row->addWidget(continue_);row->addStretch();
 l->addLayout(row);
 auto* recent_title=new QLabel(tr("Recent projects"));recent_title->setObjectName("Heading");
 l->addWidget(recent_title);
 recent_=new QListWidget;recent_->setObjectName("RecentList");l->addWidget(recent_,1);
 auto* version=new QLabel(tr("Editor %1 (%2)").arg(QString::fromLatin1(MTBX_EDITOR_VERSION),QString::fromLatin1(MTBX_EDITOR_COMMIT)));
 version->setObjectName("Muted");l->addWidget(version);
 connect(create,&QPushButton::clicked,this,&MainWindow::new_project);
 connect(open,&QPushButton::clicked,this,&MainWindow::open_dialog);
 connect(continue_,&QPushButton::clicked,this,[this]{if(doc_.is_open())show_page(StudioPage);});
 connect(recent_,&QListWidget::itemActivated,this,[this](QListWidgetItem* item){
  if(maybe_save())open_project(item->data(Qt::UserRole).toString());
 });
 auto* home_scroll=new QScrollArea;home_scroll->setWidgetResizable(true);home_scroll->setFrameShape(QFrame::NoFrame);
 home_scroll->setWidget(home);home_scroll->setMinimumSize(200,120);
 pages_->addWidget(home_scroll);
 refresh_recent();
}

void MainWindow::build_studio(){
 studio_stack_=new QStackedWidget;studio_stack_->setObjectName("StudioStack");
 for(int i=0;i<studio_count;++i)studio_stack_->addWidget(new QWidget);  // placeholders until first opened
 pages_->addWidget(studio_stack_);
}

// ------------------------------------------------------------ docks
void MainWindow::build_docks(){
 auto make=[this](const QString& title,const QString& name,QWidget* body,Qt::DockWidgetArea area){
  auto* d=new QDockWidget(title,this);d->setObjectName(name);d->setWidget(body);addDockWidget(area,d);return d;
 };
 // Project Explorer (left)
 explorer_=new QTreeWidget;explorer_->setHeaderHidden(true);explorer_->setObjectName("Explorer");
 connect(explorer_,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem* item){
  const QString kind=item->data(0,Qt::UserRole).toString();
  const QVariant value=item->data(0,Qt::UserRole+1);
  if(kind=="workspace")select_studio(value.toInt());
  else if(kind=="engine"){
   const auto id=sim_make::EngineId(value.toInt());
   if(doc_.is_open()&&doc_.session().setup().engine!=id)doc_.apply(tr("Change engine"),[&]{return doc_.session().select_engine(id);});
  }else if(kind=="assets")select_studio(int(Studio::Asset));
  else if(kind=="backups"){backups_dock_->show();backups_dock_->raise();}
  else if(kind=="folder"&&doc_.is_open())QDesktopServices::openUrl(QUrl::fromLocalFile(doc_.folder()));
 });
 auto* browser=new QWidget;
 auto* layout=new QVBoxLayout(browser);layout->setContentsMargins(6,6,6,6);
 explorer_filter_=search_box(tr("Find in project"));
 layout->addWidget(explorer_filter_);layout->addWidget(explorer_);
 explorer_->setIndentation(14);
 connect(explorer_filter_,&QLineEdit::textChanged,this,&MainWindow::filter_explorer);
 explorer_dock_=make(tr("Project Explorer"),"ExplorerDock",browser,Qt::LeftDockWidgetArea);
 explorer_->setMinimumWidth(190);   // stays readable on 1280-px-wide screens

 // System information (left, below the explorer)
 system_panel_=new SystemPanel;
 {
  auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidget(system_panel_);scroll->setMinimumHeight(80);
  system_dock_=make(tr("System"),"SystemDock",scroll,Qt::LeftDockWidgetArea);
  splitDockWidget(explorer_dock_,system_dock_,Qt::Vertical);
 }
 connect(system_panel_,&SystemPanel::detected,this,[this]{
  hardware_label_->setText(QStringLiteral("<span style='color:#aeb8e6'>%1</span>").arg(system_panel_->summary().toHtmlEscaped()));
  hardware_label_->setToolTip(tr("Detected on this PC. Only detected hardware is used."));
  log(tr("Hardware: %1").arg(system_panel_->summary()));
  update_status();
 });

 // Panel Manager (right)
 auto* pm=new QWidget;auto* pl=new QVBoxLayout(pm);
 auto* show_hide=new QLabel(tr("Show / Hide"));show_hide->setObjectName("SectionLabel");
 pl->addWidget(show_hide);
 auto* list=new QWidget;auto* ll=new QVBoxLayout(list);ll->setContentsMargins(0,0,0,0);ll->setSpacing(2);
 pl->addWidget(list);
 auto* grid=new QGridLayout;
 auto add=[&](int r,int c,const QString& text,char16_t icon,auto f,const char* name=nullptr){
  auto* b=new QPushButton(glyph_icon(icon),text);if(name)b->setObjectName(name);
  connect(b,&QPushButton::clicked,this,f);grid->addWidget(b,r,c);return b;
 };
 add(0,0,tr("Hide All"),glyph::eye,[this]{set_all_panels(false);});
 add(0,1,tr("Show All"),glyph::eye,[this]{set_all_panels(true);});
 add(1,0,tr("Reset Layout"),glyph::layout,[this]{restoreState(default_state_,1);studio_state_=default_state_;});
 add(1,1,tr("Repair UI"),glyph::repair,[this]{repair_ui();},"Accent");
 pl->addLayout(grid);
 auto* layouts=new QLabel(tr("Saved layouts"));layouts->setObjectName("SectionLabel");
 pl->addWidget(layouts);
 saved_layouts_=new QComboBox;pl->addWidget(saved_layouts_);
 auto* lr=new QHBoxLayout;
 auto mk=[&](const QString& t,auto f){auto* b=new QPushButton(t);connect(b,&QPushButton::clicked,this,f);lr->addWidget(b);};
 mk(tr("Save"),[this]{
  const QString name=self_test_?QStringLiteral("Test"):QInputDialog::getText(this,tr("Save layout"),tr("Layout name"),QLineEdit::Normal,saved_layouts_->currentText()).trimmed();
  if(name.isEmpty())return;
  QSettings().setValue("layouts/"+name,saveState(1));refresh_saved_layouts();saved_layouts_->setCurrentText(name);
 });
 mk(tr("Load"),[this]{
  const auto state=QSettings().value("layouts/"+saved_layouts_->currentText()).toByteArray();
  if(!state.isEmpty())restoreState(state,1);
 });
 mk(tr("Delete"),[this]{QSettings().remove("layouts/"+saved_layouts_->currentText());refresh_saved_layouts();});
 pl->addLayout(lr);
 pl->addStretch();
 pm->setMinimumWidth(220);
 auto* pm_scroll=new QScrollArea;pm_scroll->setWidgetResizable(true);pm_scroll->setFrameShape(QFrame::NoFrame);
 pm_scroll->setWidget(pm);pm_scroll->setMinimumHeight(80);
 panels_dock_=make(tr("Panel Manager"),"PanelManagerDock",pm_scroll,Qt::RightDockWidgetArea);

 // Shared Asset Database (right, below Panel Manager)
 auto* assets=new QWidget;auto* al=new QVBoxLayout(assets);
 asset_filter_=search_box(tr("Search assets"));
 asset_tree_=new QTreeWidget;asset_tree_->setHeaderLabels({tr("Asset"),tr("ID")});asset_tree_->header()->setStretchLastSection(false);
 asset_tree_->header()->setSectionResizeMode(0,QHeaderView::Stretch);
 asset_tree_->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
 asset_tree_->setIndentation(12);asset_tree_->setIconSize(QSize(24,24));
 asset_tree_->setItemDelegateForColumn(0,new AssetDelegate(asset_tree_));
 al->addWidget(asset_filter_);al->addWidget(asset_tree_,1);
 connect(asset_filter_,&QLineEdit::textChanged,this,&MainWindow::refresh_asset_dock);
 asset_dock_=make(tr("Shared Assets"),"AssetDatabaseDock",assets,Qt::RightDockWidgetArea);
 splitDockWidget(panels_dock_,asset_dock_,Qt::Vertical);

 // Universal Prompt Workspace
 auto* prompt=new QWidget;auto* prl=new QVBoxLayout(prompt);
 auto* pr=new QHBoxLayout;prompt_target_=new QComboBox;prompt_target_->addItem(tr("Current workspace"),-1);
 for(int i=0;i<studio_count;++i)prompt_target_->addItem(tr(studio_name(Studio(i))),i);
 auto* run=new QPushButton(glyph_icon(glyph::ai),tr("Generate"));run->setObjectName("Primary");run->setShortcut(QKeySequence(Qt::CTRL|Qt::Key_Return));
 pr->addWidget(new QLabel(tr("Send to")));pr->addWidget(prompt_target_,1);pr->addWidget(run);
 prompt_=new QPlainTextEdit;prompt_->setPlaceholderText(tr("Describe what you want, e.g. \"a slim ninja named Kira on a long temple stage\". Runs offline."));
 prompt_history_=new QListWidget;prompt_history_->setMaximumHeight(80);
 prl->addLayout(pr);prl->addWidget(prompt_,1);prl->addWidget(prompt_history_);
 connect(run,&QPushButton::clicked,this,&MainWindow::run_prompt);
 connect(prompt_history_,&QListWidget::itemActivated,this,[this](QListWidgetItem* i){prompt_->setPlainText(i->data(Qt::UserRole).toString());});
 prompt_dock_=make(tr("AI Prompt Workspace"),"PromptDock",prompt,Qt::BottomDockWidgetArea);
 // Editable copy/paste code panel (the Core project text)
 auto* code=new QWidget;auto* cl=new QVBoxLayout(code);
 code_=new QPlainTextEdit;code_->setObjectName("Code");code_->setLineWrapMode(QPlainTextEdit::NoWrap);
 auto* cr=new QHBoxLayout;
 auto addc=[&](const QString& t,auto f){auto* b=new QPushButton(t);connect(b,&QPushButton::clicked,this,f);cr->addWidget(b);};
 addc(tr("Reload"),[this]{load_code_panel();});
 addc(tr("Copy all"),[this]{QApplication::clipboard()->setText(code_->toPlainText());});
 addc(tr("Paste"),[this]{code_->paste();});
 addc(tr("Apply"),[this]{if(doc_.apply_project_text(code_->toPlainText()))log(tr("Project text applied."));});
 cr->addStretch();
 cl->addWidget(code_,1);cl->addLayout(cr);
 code_dock_=make(tr("Code Studio"),"CodeDock",code,Qt::BottomDockWidgetArea);
 // Output log
 log_=new QPlainTextEdit;log_->setReadOnly(true);log_->setMaximumBlockCount(2000);
 log_dock_=make(tr("Output / Build Log"),"OutputDock",log_,Qt::BottomDockWidgetArea);
 // Diagnostics
 auto* dg=new QWidget;auto* dl=new QVBoxLayout(dg);
 diagnostics_=new QListWidget;dl->addWidget(diagnostics_,1);
 auto* refresh=new QPushButton(glyph_icon(glyph::diagnostics),tr("Run checks"));
 connect(refresh,&QPushButton::clicked,this,&MainWindow::refresh_diagnostics);
 dl->addWidget(refresh,0,Qt::AlignLeft);
 diagnostics_dock_=make(tr("Diagnostics"),"DiagnosticsDock",dg,Qt::BottomDockWidgetArea);
 // Backups and recovery
 auto* bk=new QWidget;auto* bl=new QVBoxLayout(bk);
 backups_=new QTableWidget(0,4);backups_->setHorizontalHeaderLabels({tr("File"),tr("Kind"),tr("Saved"),tr("Size")});
 backups_->setSelectionBehavior(QAbstractItemView::SelectRows);backups_->setEditTriggers(QAbstractItemView::NoEditTriggers);
 backups_->verticalHeader()->hide();backups_->horizontalHeader()->setStretchLastSection(true);
 bl->addWidget(backups_,1);
 auto* br=new QHBoxLayout;
 auto addb=[&](const QString& t,auto f){auto* b=new QPushButton(t);connect(b,&QPushButton::clicked,this,f);br->addWidget(b);};
 addb(tr("Restore selected"),[this]{
  const auto rows=backups_->selectionModel()->selectedRows();if(rows.isEmpty())return;
  const QString f=backups_->item(rows.first().row(),0)->data(Qt::UserRole).toString();
  if(doc_.restore_backup(f))log(tr("Restored %1 into the project. Undo reverts it; Save keeps it.").arg(QFileInfo(f).fileName()));
 });
 addb(tr("Refresh"),[this]{refresh_backups();});
 addb(tr("Open folder"),[this]{if(doc_.is_open())QDesktopServices::openUrl(QUrl::fromLocalFile(doc_.folder()));});
 br->addStretch();bl->addLayout(br);
 backups_dock_=make(tr("Backups / Recovery"),"BackupsDock",bk,Qt::BottomDockWidgetArea);

 tabifyDockWidget(prompt_dock_,code_dock_);tabifyDockWidget(code_dock_,log_dock_);
 tabifyDockWidget(log_dock_,diagnostics_dock_);tabifyDockWidget(diagnostics_dock_,backups_dock_);
 prompt_dock_->raise();
 connect(code_dock_,&QDockWidget::visibilityChanged,this,[this](bool v){if(v)load_code_panel();});
 connect(asset_dock_,&QDockWidget::visibilityChanged,this,[this](bool v){if(v)refresh_asset_dock();});
 connect(explorer_dock_,&QDockWidget::visibilityChanged,this,[this](bool v){if(v)refresh_explorer();});
 connect(diagnostics_dock_,&QDockWidget::visibilityChanged,this,[this](bool v){if(v)refresh_diagnostics();});
 connect(backups_dock_,&QDockWidget::visibilityChanged,this,[this](bool v){if(v)refresh_backups();});

 // Panel Manager rows: one checkbox per panel, kept in sync both ways.
 for(auto* d:docks()){
  auto* box=new QCheckBox(d->windowTitle());box->setChecked(true);box->setObjectName("PanelToggle");
  connect(box,&QCheckBox::toggled,this,[d](bool on){d->setVisible(on);if(on)d->raise();});
  connect(d,&QDockWidget::visibilityChanged,box,[box,d]{const QSignalBlocker b(box);box->setChecked(!d->isHidden());});
  ll->addWidget(box);
 }
 refresh_saved_layouts();
}

std::vector<QDockWidget*> MainWindow::docks()const{
 return {explorer_dock_,system_dock_,panels_dock_,asset_dock_,prompt_dock_,code_dock_,log_dock_,diagnostics_dock_,backups_dock_};
}
std::vector<QToolBar*> MainWindow::rows()const{return {studio_bar_,workspace_bar_};}

void MainWindow::build_status(){
 auto field=[this](const QString& tip){auto* l=new QLabel;l->setObjectName("StatusField");l->setToolTip(tip);statusBar()->addPermanentWidget(l);return l;};
 st_project_=field(tr("Open project"));st_engine_=field(tr("Engine of the open project"));
 st_physics_=field(tr("Physics provider of the open project"));st_render_=field(tr("Native renderer state (World Studio viewport)"));
 st_local_=field(tr("Projects, prompts and voices stay on this PC"));
 st_size_=field(tr("Size of the project folder"));st_free_=field(tr("Free space on the project's drive"));
 st_local_->setText(tr("Local-First: <span style='color:#4ade80'>ON</span>"));
}

void MainWindow::build_menus(){
 auto* file=menuBar()->addMenu(tr("&File"));
 file->addAction(glyph_icon(glyph::folder),tr("&New project..."),QKeySequence::New,this,&MainWindow::new_project);
 file->addAction(tr("&Open project..."),QKeySequence::Open,this,&MainWindow::open_dialog);
 file->addAction(glyph_icon(glyph::save),tr("&Save"),QKeySequence::Save,this,[this]{if(doc_.save())refresh_backups();});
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
 for(auto* d:docks())view->addAction(d->toggleViewAction());
 view->addSeparator();
 view->addAction(tr("Hide all panels"),this,[this]{set_all_panels(false);});
 view->addAction(tr("Show all panels"),this,[this]{set_all_panels(true);});
 view->addAction(tr("&Reset layout"),this,[this]{if(pages_->currentIndex()==StudioPage)restoreState(default_state_,1);else studio_state_=default_state_;});
 view->addAction(tr("Repair UI"),this,&MainWindow::repair_ui);
 view->addSeparator();
 fullscreen_action_=view->addAction(tr("&Full screen"));
 fullscreen_action_->setCheckable(true);
 fullscreen_action_->setShortcuts({QKeySequence(Qt::Key_F11),QKeySequence::FullScreen});
 fullscreen_action_->setShortcutContext(Qt::ApplicationShortcut);
 addAction(fullscreen_action_);   // works even when the menu bar is hidden
 connect(fullscreen_action_,&QAction::triggered,this,&MainWindow::set_fullscreen);
 // Esc leaves full screen; enabled only then, so Esc keeps working in fields and dialogs.
 escape_=new QShortcut(QKeySequence(Qt::Key_Escape),this,[this]{set_fullscreen(false);});
 escape_->setEnabled(false);
 auto* studios=menuBar()->addMenu(tr("&Studios"));
 for(int g=0;g<int(groups().size());++g)studios->addAction(glyph_icon(groups()[g].icon),tr(groups()[g].name),this,[this,g]{if(doc_.is_open())select_group(g);});
 auto* ws=menuBar()->addMenu(tr("&Workspace"));
 for(int i=0;i<studio_count;++i){
  auto* a=ws->addAction(glyph_icon(studio_icons[i]),tr(studio_name(Studio(i))),this,[this,i]{if(doc_.is_open())select_studio(i);});
  a->setShortcut(studio_shortcut(i));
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
 // Panels and menu rows belong to the studio: hide them on the home and
 // wizard pages and bring back exactly the layout the user left.
 if(was_studio&&!studio)studio_state_=saveState(1);
 pages_->setCurrentIndex(page);
 if(studio){
  if(!studio_state_.isEmpty())restoreState(studio_state_,1);
  else for(auto* d:docks())d->show();
  for(auto* r:rows())r->show();
 }else{
  if(studio_state_.isEmpty())studio_state_=saveState(1);
  for(auto* d:docks())d->hide();
  for(auto* r:rows())r->hide();
 }
 if(page==HomePage){
  refresh_recent();
  continue_->setVisible(doc_.is_open());
  if(doc_.is_open())continue_->setText(tr("Continue %1").arg(doc_.name()));
 }
}

Workspace* MainWindow::workspace(int index){
 if(index<0||index>=studio_count)return nullptr;
 if(!workspaces_[index]){
  auto* w=create_workspace(Studio(index),&doc_,nullptr);
  // Each workspace scrolls rather than forcing a minimum window size, so the
  // editor fits small and highly scaled screens (and can go full screen there).
  auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidget(w);scroll->setMinimumSize(200,120);
  auto* old=studio_stack_->widget(index);
  studio_stack_->insertWidget(index,scroll);studio_stack_->removeWidget(old);old->deleteLater();
  workspaces_[index]=w;
 }
 return workspaces_[index];
}

void MainWindow::mark_group(int group){
 current_group_=group;
 if(auto* b=group_buttons_->button(group))b->setChecked(true);
 // Workspaces that belong to the current studio are highlighted on row 2.
 const auto members=group>=0&&group<int(groups().size())?groups()[group].workspaces:std::vector<int>{};
 for(int i=0;i<studio_count;++i){
  auto* b=studio_buttons_->button(i);
  const bool member=std::find(members.begin(),members.end(),i)!=members.end();
  if(b->property("member").toBool()!=member){b->setProperty("member",member);b->style()->unpolish(b);b->style()->polish(b);}
 }
}

void MainWindow::select_studio(int index){
 if(index<0||index>=studio_count)index=0;
 if(pages_->currentIndex()!=StudioPage&&doc_.is_open())show_page(StudioPage);
 workspace(index);
 studio_stack_->setCurrentIndex(index);
 studio_buttons_->button(index)->setChecked(true);
 QSettings().setValue("studio/last",index);
 // Keep the current studio if it contains this workspace, else the first that does.
 const auto& list=groups();
 auto contains=[&](int g){const auto& m=list[g].workspaces;return std::find(m.begin(),m.end(),index)!=m.end();};
 // Which studio button to light up for this workspace, in order:
 // 1. a studio that is only this workspace (Build / Export, Audio, Clone Mode);
 // 2. the current studio, if it contains the workspace;
 // 3. the studio whose entry point it is (Stage -> Game Studio);
 // 4. the first studio that contains it.
 for(int g=0;g<int(list.size());++g)if(list[g].workspaces==std::vector<int>{index}){mark_group(g);return;}
 if(current_group_>=0&&contains(current_group_)){mark_group(current_group_);return;}
 for(int g=0;g<int(list.size());++g)if(!list[g].workspaces.empty()&&list[g].workspaces.front()==index){mark_group(g);return;}
 for(int g=0;g<int(list.size());++g)if(contains(g)){mark_group(g);return;}
}

void MainWindow::select_group(int group){
 if(group<0||group>=int(groups().size())||!doc_.is_open())return;
 const auto& g=groups()[group];
 if(g.panel!=NoPanel){
  auto* d=g.panel==CodePanel?code_dock_:prompt_dock_;
  d->show();d->raise();
  if(g.panel==PromptPanel)prompt_->setFocus();
  mark_group(group);
  return;
 }
 current_group_=group;
 select_studio(g.workspaces.front());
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
 project_label_->setText(QStringLiteral("<span style='color:#aeb8e6'>%1</span> <b>%2</b>%3")
  .arg(tr(framework_info(doc_.framework()).label),doc_.name().toHtmlEscaped(),doc_.dirty()?QStringLiteral(" <span style='color:#fbbf24'>●</span>"):QString()));
}

// Header pills and status bar show only real state.
void MainWindow::update_status(){
 static const char* physics_names[]={"None","MTBX","PhysX","External"};
 const int engines=int(std::size(sim_make::engines));
 engine_pill_->set(tr("✓ Hybrid Engine (Core + %1 engines)").arg(engines),"ok",tr("Fighting, Platformer, Survival Horror and SIM MAKE engines from Core"));
 const bool dx_active=render_status_.startsWith(QStringLiteral("DX12:"));
 if(dx_active||!system_panel_||!system_panel_->ready()){
  lsr_pill_->set(dx_active?tr("MTB LSR • DX12 live"):tr("MTB LSR • DX12"),dx_active?"ok":"info",
   render_status_.isEmpty()?tr("Start the native view in World Studio to draw with DX12"):render_status_);
 }else{
  // Say what the detected hardware can actually do.
  const auto& hw=system_panel_->info();
  if(system::to_capabilities(hw).dx12)
   lsr_pill_->set(tr("MTB LSR • DX12"),"info",tr("DX12 graphics card detected. Start the native view in World or Stage Studio."));
  else if(system::software_dx12_only(hw))
   lsr_pill_->set(tr("MTB LSR • DX12 (software)"),"warn",tr("No DX12 graphics card detected; DX12 runs in software (slow). The 2D views are unaffected."));
  else
   lsr_pill_->set(tr("MTB LSR • no DX12"),"off",tr("No DX12 adapter detected; the 2D views are used."));
 }
 if(!doc_.is_open()){
  physics_pill_->set(tr("MTBX Physics"),"off",tr("Open a project to see its physics provider"));
  fit_header();
  st_project_->setText(tr("No project"));st_engine_->clear();st_physics_->clear();st_size_->clear();st_free_->clear();
  st_render_->setText(tr("Renderer: %1").arg(render_status_.isEmpty()?tr("DX12 idle"):render_status_));
  return;
 }
 const auto& setup=doc_.session().setup();
 const QString physics=QString::fromLatin1(physics_names[std::min<unsigned>(unsigned(setup.physics),3)]);
 physics_pill_->set(tr("MTBX Physics • %1").arg(physics),setup.physics==stage::PhysicsProvider::None?"off":"info");
 fit_header();
 const auto* engine=sim_make::EngineRegistry{}.descriptor(setup.engine);
 st_project_->setText(tr("Project: <b>%1</b>").arg(doc_.name().toHtmlEscaped()));
 st_engine_->setText(tr("Engine: %1").arg(engine?QString::fromUtf8(engine->display_name):QStringLiteral("?")));
 st_physics_->setText(tr("Physics: %1").arg(physics));
 st_render_->setText(tr("Renderer: %1").arg(render_status_.isEmpty()?tr("DX12 idle"):render_status_));
 const QStorageInfo storage(doc_.folder());
 st_free_->setText(storage.isValid()?tr("Free: %1").arg(human_size(storage.bytesAvailable())):QString());
 // Folder size is counted off the UI thread, only after saves/opens.
 if(!doc_.dirty()){
  const QString folder=doc_.folder();
  QPointer<QLabel> label(st_size_);
  QThreadPool::globalInstance()->start([folder,label]{
   qint64 total=0;int files=0;
   for(QDirIterator it(folder,QDir::Files|QDir::Hidden,QDirIterator::Subdirectories);it.hasNext()&&files<200000;++files){it.next();total+=it.fileInfo().size();}
   QMetaObject::invokeMethod(qApp,[label,total]{if(label)label->setText(QObject::tr("Project size: %1").arg(human_size(total)));},Qt::QueuedConnection);
  });
 }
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
  const QFileInfo info(f);
  auto* item=new QListWidgetItem(glyph_icon(glyph::folder),QStringLiteral("%1\n%2  •  %3").arg(info.completeBaseName(),info.absolutePath(),
   QLocale().toString(info.lastModified(),QLocale::ShortFormat)),recent_);
  item->setData(Qt::UserRole,f);
 }
}

// ------------------------------------------------------------ dock contents
void MainWindow::refresh_asset_dock(){
 asset_tree_->clear();
 if(!doc_.is_open())return;
 static const char* kinds[]={"Characters","Stages","Backgrounds","Animations","Audio","Effects","Tile sets","Buildings","Roads","Vehicles","User interface","Images","Videos","Frame sequences"};
 static const char16_t icons[]={glyph::character,glyph::stage,glyph::texture,glyph::motion,glyph::audio,glyph::ai,
  glyph::assets,glyph::home,glyph::world,glyph::cube,glyph::layout,glyph::texture,glyph::movie,glyph::motion};
 QIcon type_icons[14];
 QTreeWidgetItem* group_items[14]{};
 const auto root=QDir(doc_.folder()).canonicalPath();
 const QString filter=asset_filter_->text().trimmed();
 for(const auto& r:doc_.session().assets().records()){
  const QString name=QString::fromStdString(r.logical_name);
  if(!filter.isEmpty()&&!name.contains(filter,Qt::CaseInsensitive))continue;
  const auto k=std::min<unsigned>(unsigned(r.kind),13);
  if(!group_items[k]){group_items[k]=new QTreeWidgetItem(asset_tree_,{tr(kinds[k])});group_items[k]->setExpanded(true);group_items[k]->setIcon(0,glyph_icon(glyph::folder,QColor(167,139,250),16));}
  auto* item=new QTreeWidgetItem(group_items[k],{name,QString::number(r.id)});
  item->setToolTip(0,QString::fromStdString(r.relative_source));
  if(type_icons[k].isNull())type_icons[k]=studio_icon(icons[k]);
  item->setIcon(0,type_icons[k]);
  const QFileInfo file(doc_.absolute_asset_path(r));
  const auto ext=file.suffix().toLower();
  if(!root.isEmpty()&&(ext=="png"||ext=="jpg"||ext=="jpeg"||ext=="bmp")){
   const auto path=file.canonicalFilePath();
   if(path.startsWith(root+'/'))item->setData(0,Qt::UserRole,path);
  }
 }
 for(int k=0;k<14;++k)if(group_items[k])group_items[k]->setText(0,QStringLiteral("%1 (%2)").arg(tr(kinds[k])).arg(group_items[k]->childCount()));
}

void MainWindow::filter_explorer(){
 const auto query=explorer_filter_->text().trimmed();
 for(int i=0;i<explorer_->topLevelItemCount();++i){
  auto* group=explorer_->topLevelItem(i);
  const bool all=query.isEmpty()||group->text(0).contains(query,Qt::CaseInsensitive);
  bool visible=all;
  for(int j=0;j<group->childCount();++j){
   auto* child=group->child(j);
   const bool match=all||child->text(0).contains(query,Qt::CaseInsensitive);
   child->setHidden(!match);visible|=match;
  }
  group->setHidden(!visible);
  if(visible&&!query.isEmpty())group->setExpanded(true);
 }
}

void MainWindow::refresh_explorer(){
 explorer_->clear();
 if(!doc_.is_open())return;
 auto node=[](QTreeWidgetItem* parent,const QString& text,char16_t icon,const char* kind=nullptr,const QVariant& value={}){
  auto* i=new QTreeWidgetItem(parent,{text});i->setIcon(0,glyph_icon(icon,QColor(190,200,240),16));
  if(kind){i->setData(0,Qt::UserRole,QString::fromLatin1(kind));i->setData(0,Qt::UserRole+1,value);}
  return i;
 };
 auto top=[&](const QString& text,char16_t icon){
  auto* i=new QTreeWidgetItem(explorer_,{text});i->setIcon(0,glyph_icon(icon,QColor(167,139,250),16));
  QFont f=i->font(0);f.setBold(true);i->setFont(0,f);i->setExpanded(true);return i;
 };
 const auto& s=doc_.session();
 auto* project=top(doc_.name(),glyph::folder);
 node(project,QFileInfo(doc_.path()).fileName(),glyph::save,"folder");
 node(project,tr("Framework: %1").arg(tr(framework_info(doc_.framework()).label)),glyph::game);
 auto* engines=top(tr("Engines (%1)").arg(std::size(sim_make::engines)),glyph::engine);
 for(const auto& e:sim_make::engines){
  const bool active=e.id==s.setup().engine;
  auto* i=node(engines,QString::fromUtf8(e.display_name)+(active?tr("  ✓ Active"):QString()),glyph::engine,"engine",int(e.id));
  i->setToolTip(0,active?tr("Engine of this project"):tr("Double-click to switch this project to %1").arg(QString::fromUtf8(e.display_name)));
  if(active){i->setForeground(0,QColor(74,222,128));}
 }
 auto* ws=top(tr("Workspaces (%1)").arg(studio_count),glyph::layout);
 for(int i=0;i<studio_count;++i)node(ws,tr(studio_name(Studio(i))),studio_icons[i],"workspace",i);
 auto* data=top(tr("Data & Storage"),glyph::backup);
 node(data,tr("AssetDatabase: %1 assets").arg(s.assets().records().size()),glyph::assets,"assets");
 node(data,tr("Stage: %1 objects").arg(s.stage_objects().size()),glyph::stage,"workspace",int(Studio::Stage));
 node(data,tr("Timeline: %1 clips, %2 dialogue lines").arg(s.media_timeline().clips().size()).arg(s.dialogue().size()),glyph::movie,"workspace",int(Studio::Movie));
 node(data,tr("Backups / Recovery: %1 files").arg(doc_.recovery_files().size()),glyph::backup,"backups");
 filter_explorer();
}

void MainWindow::refresh_diagnostics(){
 diagnostics_->clear();
 int errors=0,warnings=0;
 auto add=[&](int level,const QString& text){   // 0 ok, 1 warning, 2 error
  auto* i=new QListWidgetItem((level==2?QStringLiteral("✗  "):level==1?QStringLiteral("⚠  "):QStringLiteral("✓  "))+text,diagnostics_);
  i->setForeground(level==2?QColor(248,113,113):level==1?QColor(251,191,36):QColor(74,222,128));
  if(level==2)++errors;else if(level==1)++warnings;
 };
 if(!doc_.is_open()){add(0,tr("No project open."));diagnostics_dock_->setWindowTitle(tr("Diagnostics"));return;}
 const auto& s=doc_.session();
 add(doc_.dirty()?1:0,doc_.dirty()?tr("Unsaved changes"):tr("Project saved"));
 int missing=0;
 for(const auto& r:s.assets().records())if(!QFileInfo::exists(doc_.absolute_asset_path(r))){
  if(++missing<=20)add(2,tr("Asset file missing: %1 (%2)").arg(QString::fromStdString(r.logical_name),QString::fromStdString(r.relative_source)));
 }
 if(!missing)add(0,tr("All %1 asset files present").arg(s.assets().records().size()));
 const auto& layers=s.stage_config().layers;
 for(std::size_t i=0;i<layers.size();++i)if(!layers[i].path.empty()&&!QFileInfo::exists(QString::fromStdWString(layers[i].path)))
  add(2,tr("Stage layer %1 image missing: %2").arg(i).arg(QString::fromStdWString(layers[i].path)));
 if(doc_.framework()!=Framework::Movie)add(s.stage_objects().size()?0:1,tr("%1 stage objects").arg(s.stage_objects().size()));
 if(doc_.has_newer_autosave(doc_.path()))add(1,tr("An autosave is newer than the saved project"));
 add(0,tr("%1 recovery files on disk").arg(doc_.recovery_files().size()));
 const QStorageInfo storage(doc_.folder());
 if(storage.isValid())add(storage.bytesAvailable()<qint64(1)<<30?1:0,tr("%1 free on the project drive").arg(human_size(storage.bytesAvailable())));
 diagnostics_dock_->setWindowTitle(tr("Diagnostics (%1 errors, %2 warnings)").arg(errors).arg(warnings));
}

void MainWindow::refresh_backups(){
 backups_->setRowCount(0);
 if(!doc_.is_open())return;
 for(const auto& f:doc_.recovery_files()){
  const QFileInfo info(f);
  const QString name=info.fileName();
  const QString kind=f==doc_.path()?tr("Project"):name.contains(".autosave.")?tr("Autosave"):name.contains(".bak")?tr("Backup"):tr("Interrupted write");
  const int row=backups_->rowCount();backups_->insertRow(row);
  auto* item=new QTableWidgetItem(name);item->setData(Qt::UserRole,f);
  backups_->setItem(row,0,item);
  backups_->setItem(row,1,new QTableWidgetItem(kind));
  backups_->setItem(row,2,new QTableWidgetItem(QLocale().toString(info.lastModified(),QLocale::ShortFormat)));
  backups_->setItem(row,3,new QTableWidgetItem(human_size(info.size())));
 }
 backups_->resizeColumnsToContents();
}

void MainWindow::refresh_saved_layouts(){
 const QString keep=saved_layouts_->currentText();
 saved_layouts_->clear();
 QSettings s;s.beginGroup("layouts");saved_layouts_->addItems(s.childKeys());s.endGroup();
 saved_layouts_->setCurrentText(keep);
}

void MainWindow::set_all_panels(bool visible){
 if(pages_->currentIndex()!=StudioPage)return;
 for(auto* d:docks())d->setVisible(visible);
 if(visible)prompt_dock_->raise();
}

// Repair UI: every panel back inside the window, docked and visible, in the
// default arrangement, and the window back on a screen.
void MainWindow::repair_ui(){
 for(auto* d:docks()){d->setFloating(false);d->show();}
 restoreState(default_state_,1);
 for(auto* d:docks())d->show();
 for(auto* r:rows())r->show();
 header_bar_->show();
 const QRect screen=(this->screen()?this->screen():QGuiApplication::primaryScreen())->availableGeometry();
 if(!screen.intersects(frameGeometry())){move(screen.topLeft()+QPoint(40,40));}
 if(isMinimized())showNormal();
 log(tr("UI repaired: all panels docked, visible and on screen."));
}

void MainWindow::set_fullscreen(bool on){
 // Track the requested mode: Windows may apply the change a moment later,
 // and a second F11 before then must still be honoured.
 if(on==fullscreen_requested_&&on==isFullScreen())return;
 fullscreen_requested_=on;
 if(on){
  QSettings().setValue("window/was_maximized",isMaximized());
  showFullScreen();
 }else if(QSettings().value("window/was_maximized",true).toBool())showMaximized();
 else showNormal();
 sync_window_state(on);
}

void MainWindow::sync_window_state(int requested){
 // The platform may apply the state change later; use the requested mode
 // now and the real one when changeEvent reports it.
 const bool full=requested>=0?requested!=0:isFullScreen();
 if(fullscreen_action_){const QSignalBlocker b(fullscreen_action_);fullscreen_action_->setChecked(full);}
 if(escape_)escape_->setEnabled(full);
 if(window_buttons_)window_buttons_->setVisible(full);
 fit_header();
}

void MainWindow::resizeEvent(QResizeEvent* e){
 QMainWindow::resizeEvent(e);
 fit_rows();
}

void MainWindow::fit_header(){
 if(!header_bar_||!window_buttons_)return;
 const auto* title=header_bar_->findChild<QLabel*>("HeaderTitle");
 if(!title)return;
 // Reserve the logo, title, layout margins, window controls and project first.
 int available=width()-title->sizeHint().width()-110;
 if(!window_buttons_->isHidden())available-=window_buttons_->sizeHint().width()+10;
 available-=std::min(project_label_->sizeHint().width(),width()/3);
 project_label_->setToolTip(project_label_->text());
 auto fit=[&](QLabel* label){
  const int needed=label->sizeHint().width()+10;
  const bool show=needed<=available;
  label->setVisible(show);
  if(show)available-=needed;
 };
 fit(lsr_pill_);
 fit(physics_pill_);
 fit(engine_pill_);
 fit(version_pill_);
 fit(hardware_label_);
}

void MainWindow::fit_rows(){
 fit_header();
 if(!studio_bar_||!workspace_bar_)return;
 for(auto* bar:{studio_bar_,workspace_bar_}){
  const auto buttons=bar->findChildren<QToolButton*>(QString(),Qt::FindDirectChildrenOnly);
  auto set=[&](Qt::ToolButtonStyle style){for(auto* b:buttons)if(b->objectName()!="qt_toolbar_ext_button")b->setToolButtonStyle(style);};
  set(Qt::ToolButtonTextBesideIcon);
  bar->layout()->invalidate();
  if(bar->sizeHint().width()>width()){
   // Keep text on the current and Build buttons; everything else icon-only.
   for(auto* b:buttons)if(b->objectName()!="qt_toolbar_ext_button"&&!b->isChecked()&&b->objectName()!="BuildTab")b->setToolButtonStyle(Qt::ToolButtonIconOnly);
   bar->layout()->invalidate();
   if(bar->sizeHint().width()>width())set(Qt::ToolButtonIconOnly);
  }
 }
}

void MainWindow::changeEvent(QEvent* e){
 QMainWindow::changeEvent(e);
 if(e->type()==QEvent::WindowStateChange){fullscreen_requested_=isFullScreen();sync_window_state();}
}

void MainWindow::show_initial(){
 QSettings s;
 if(!s.contains("window/geometry")){showMaximized();return;}   // first run
 if(s.value("window/fullscreen").toBool())showFullScreen();
 else if(isMaximized())showMaximized();
 else show();
 sync_window_state(s.value("window/fullscreen").toBool()?1:-1);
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
 if(text.startsWith(tr("Saved")))refresh_backups();
}

// ------------------------------------------------------------ layout persistence
void MainWindow::save_layout(){
 QSettings s;s.setValue("window/geometry",saveGeometry());
 s.setValue("window/fullscreen",isFullScreen());
 s.setValue("window/state2",pages_->currentIndex()==StudioPage?saveState(1):studio_state_);
}
void MainWindow::restore_layout(){
 QSettings s;
 if(!restoreGeometry(s.value("window/geometry").toByteArray()))resize(1600,940);
 // "state2": the shell gained panels; layouts saved by older builds are ignored.
 studio_state_=s.value("window/state2").toByteArray();
 layout_sized_=!studio_state_.isEmpty()&&restoreState(studio_state_,1);
 if(!layout_sized_)studio_state_.clear();
}
void MainWindow::showEvent(QShowEvent* e){
 QMainWindow::showEvent(e);
 if(layout_sized_){if(startup_ms_<0)startup_ms_=startup_clock_.elapsed();QTimer::singleShot(200,system_panel_,&SystemPanel::start_detection);return;}
 layout_sized_=true;
 // First run: workspace first, panels compact. Saved layouts override this.
 // Docks only take sizes once laid out, so size them while visible.
 for(auto* d:docks())d->show();
 for(auto* r:rows())r->show();
 layout()->activate();
 resizeDocks({explorer_dock_,panels_dock_},{230,250},Qt::Horizontal);
 resizeDocks({panels_dock_,asset_dock_},{300,300},Qt::Vertical);
 resizeDocks({explorer_dock_,system_dock_},{320,360},Qt::Vertical);
 resizeDocks({prompt_dock_},{180},Qt::Vertical);
 layout()->activate();
 default_state_=saveState(1);
 studio_state_=default_state_;
 if(pages_->currentIndex()!=StudioPage){
  for(auto* d:docks())d->hide();
  for(auto* r:rows())r->hide();
 }
 if(startup_ms_<0)startup_ms_=startup_clock_.elapsed();
 QTimer::singleShot(200,system_panel_,&SystemPanel::start_detection);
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
 QDir().mkpath(root.absoluteFilePath("screens"));
 auto shot=[&](const QString& name){QApplication::processEvents();grab().save(root.absoluteFilePath(QStringLiteral("screens/%1.png").arg(name)));};
 connect(&doc_,&EditorDocument::message,this,[&report](const QString& m){report+="  log: "+m+"\n";});

 bool symbols=true;
 for(auto id:{glyph::home,glyph::game,glyph::cube,glyph::motion,glyph::movie,glyph::audio,
              glyph::code,glyph::ai,glyph::build,glyph::character,glyph::assets,glyph::texture,
              glyph::stage,glyph::world,glyph::voice,glyph::clone,glyph::folder,glyph::save,
              glyph::eye,glyph::repair,glyph::layout,glyph::diagnostics,glyph::backup,
              glyph::engine,glyph::check,glyph::settings,glyph::blueprint,glyph::search}){
  const auto icon=glyph_icon(id);
  for(int scale:{1,2,3}){
   const QImage pixels=icon.pixmap(QSize(18,18),qreal(scale)).toImage();
   bool ink=false;
   for(int y=0;y<pixels.height()&&!ink;++y)for(int x=0;x<pixels.width();++x)
    if(qAlpha(pixels.pixel(x,y))>64){ink=true;break;}
   symbols=symbols&&ink;
  }
 }
 step("28 editor icons render at 1x, 2x and 3x",symbols);

 // 1. Wizard -> project
 resize(1600,940);
 shot(QStringLiteral("00 Home"));
 show_page(WizardPage);
 NewProjectSpec spec;
 spec.name=QString::fromUtf8("SelfTest \xC3\x9Cn\xC3\xAF" "code");spec.parent_folder=folder;
 spec.framework=Framework::Platformer;spec.mode=CreationMode::AiAssisted;spec.input=InputSource::Prompt;
 spec.input_text=QStringLiteral("A muscular brawler named Rex crossing rolling hills");
 wizard_->set_spec(spec);
 shot(QStringLiteral("00 Project wizard"));
 Q_EMIT wizard_->create_requested(wizard_->spec());
 step("wizard creates project",doc_.is_open()&&pages_->currentIndex()==StudioPage&&QFileInfo::exists(doc_.path()));
 if(!doc_.is_open()){report+=doc_.last_error()+"\n";goto done;}
 step("prompt generated character and stage",doc_.character().name()==L"Rex"&&doc_.session().stage_objects().size()==24);

 {
  explorer_filter_->setText("bLuEpRiNt");refresh_explorer();
  auto* group=explorer_->topLevelItem(2);
  const bool found=!group->isHidden()&&group->child(0)->isHidden()&&!group->child(10)->isHidden();
  explorer_filter_->clear();
  step("project filter survives refresh and clears",found&&!group->child(0)->isHidden());
  bool unique=true;
  for(int i=0;i<studio_count;++i)for(int j=0;j<i;++j)unique&=studio_shortcut(i)!=studio_shortcut(j);
  step("distinct workspace shortcuts",unique);
  QImage fixture(160,80,QImage::Format_RGB32);fixture.fill(Qt::cyan);
  const auto file=root.absoluteFilePath("preview.png");
  step("asset thumbnail preserves aspect ratio",fixture.save(file)&&thumbnail(file).size()==QSize(72,36));
 }
 {
  GlbMesh mesh;
  const model::Surface bronze{.78f,.26f,.08f,.65f,.35f};
  const bool loaded=read_glb_mesh(make_box_glb(1,1,1,&bronze),mesh);
  step("GLB material factors",loaded&&mesh.materials.size()==1&&mesh.materials.front().end_index==36
       &&mesh.materials.front().surface.r==bronze.r&&mesh.materials.front().surface.g==bronze.g
       &&mesh.materials.front().surface.b==bronze.b&&mesh.materials.front().surface.metal==bronze.metal
       &&mesh.materials.front().surface.roughness==bronze.roughness);
  ModelView preview;preview.resize(420,400);
  preview.set_mesh(&mesh,tr("Preview"));
  const auto original=preview.grab().toImage();
  report+="Model renderer: "+preview.backend()+"\n";
#ifdef _WIN32
  step("native DX12 GLB preview",preview.backend().startsWith("DX12"));
#endif
  original.save(root.absoluteFilePath("screens/Model bronze.png"));
  for(auto key:{Qt::Key_L,Qt::Key_S}){
   QKeyEvent toggle(QEvent::KeyPress,key,Qt::NoModifier);
   QApplication::sendEvent(&preview,&toggle);
   const bool changed=preview.grab().toImage()!=original;
   QApplication::sendEvent(&preview,&toggle);
   step(key==Qt::Key_L?"model light direction":"model shadow toggle",changed&&preview.grab().toImage()==original);
  }
  QKeyEvent finish(QEvent::KeyPress,Qt::Key_M,Qt::NoModifier);
  QApplication::sendEvent(&preview,&finish);
  const QRect middle=QRect(original.rect().center()-QPoint(50,50),QSize(100,100));
  const auto metal=preview.grab().toImage();
  metal.save(root.absoluteFilePath("screens/Model metal.png"));
  step("model and metal shade geometry differently",loaded&&original.copy(middle)!=metal.copy(middle));
  QApplication::sendEvent(&preview,&finish);
  auto mouse=[&](QEvent::Type type,QPointF point,Qt::MouseButton button){
   QMouseEvent e(type,point,point,button,Qt::LeftButton,Qt::ShiftModifier);
   QApplication::sendEvent(&preview,&e);
  };
  mouse(QEvent::MouseButtonPress,{80,80},Qt::LeftButton);
  mouse(QEvent::MouseMove,{120,120},Qt::NoButton);
  const bool panned=preview.grab().toImage()!=original;
  mouse(QEvent::MouseButtonDblClick,{120,120},Qt::LeftButton);
  step("shift drag and reset model camera",panned&&preview.grab().toImage()==original);
  const model::Surface enamel{1,1,1,.15f,.38f};
  const auto mapped=make_box_glb(1,1,1,&enamel,true);
  GlbMesh textured;
  const bool maps=read_glb_mesh(mapped,textured)&&textured.uv.size()==8&&textured.uv[5].x()==2
    &&textured.textures.size()==3&&textured.textures[0].rgba.size()==128*128*4
    &&textured.materials.size()==1&&textured.materials[0].surface.colorMap==1
    &&textured.materials[0].surface.mrMap==3&&textured.materials[0].surface.aoMap==3
    &&textured.materials[0].surface.aoStrength==.75f
    &&textured.materials[0].surface.normalMap==2&&textured.materials[0].surface.normalScale==.85f;
  step("embedded GLB color, normal, UV and shared ORM mapping",maps);
  auto broken=mapped;
  broken.replace(R"("bufferView":3)",R"("bufferView":9)");
  GlbMesh partial;
  step("bad image view preserves remaining maps",read_glb_mesh(broken,partial)&&partial.materials.size()==1
       &&partial.materials[0].surface.colorMap==0&&partial.materials[0].surface.normalMap==1);
#ifdef _WIN32
  if(maps){
   preview.set_mesh(&textured,tr("Mapped enamel"));
   const auto shaded=preview.grab().toImage();
   shaded.save(root.absoluteFilePath("screens/Model mapped.png"));
   textured.materials[0].surface.aoMap=0;
   textured.materials[0].surface.mrMap=0;
   preview.set_mesh(&textured,tr("Mapped enamel"));
   const auto noORM=preview.grab().toImage();
   step("packed material channels affect the DX12 preview",shaded.copy(middle)!=noORM.copy(middle));
   textured.materials[0].surface.normalMap=0;
   preview.set_mesh(&textured,tr("Mapped enamel"));
   const auto flat=preview.grab().toImage();
   textured.materials[0].surface.colorMap=0;
   preview.set_mesh(&textured,tr("Mapped enamel"));
   const auto plain=preview.grab().toImage();
   step("DX12 UV and normal maps change shaded pixels",preview.backend().startsWith("DX12")
       &&noORM.copy(middle)!=flat.copy(middle)&&plain.copy(middle)!=flat.copy(middle));
  }
#endif
 }
 {
  // Exercise the preview upload preparation without drawing overlapping faces.
  GlbMesh dense;
  dense.positions={{0,0,0},{1,0,0},{0,1,0}};
  dense.max={1,1,0};
  dense.indices.resize(3*120001);
  for(unsigned i=0;i<dense.indices.size();++i)dense.indices[i]=i%3;
  dense.materials={{3,{}},{dense.indices.size(),{}}};
  ModelView probe;
  probe.set_mesh(&dense,"Dense");
  step("indexed preview retains 120001 faces and splits material seams",
       probe.preview_triangles()==120001&&probe.preview_vertices()==6);
  dense.indices.back()=3;
  probe.set_mesh(&dense,"Invalid");
  step("bad final index clears the preview",!probe.preview_vertices()&&!probe.preview_triangles());
 }
 {
  GlbMesh study;
  const bool loaded=read_glb_mesh(fixture::material_study(),study);
  step("GLB material names track primitive IDs",loaded&&study.materialNames.value(2)=="Glaze"
       &&study.materials.size()==4&&study.materials[1].surface.material==2);
  const auto sample=std::size_t(33*64+8*64);
  step("smooth normals follow non-uniform node scale",loaded&&study.normals.size()==4*33*64
       &&std::abs(study.normals[sample].x()/study.normals[sample].y()-1.16f)<.001f);
#ifdef _WIN32
  if(loaded){
   ModelView view;view.resize(800,580);view.set_mesh(&study,tr("Material study"));
   QWheelEvent zoom({400,290},{400,290},{},{0,7*120},Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
   QApplication::sendEvent(&view,&zoom);
   auto capture=[&](const QString& name){
    const auto image=view.grab().toImage();
    if(!name.isEmpty())image.save(root.absoluteFilePath("screens/"+name+".png"));
    const auto dpr=image.devicePixelRatio();
    return image.copy(0,int(50*dpr),image.width(),image.height()-int(100*dpr));
   };
   const auto studio=capture("Studio");
   const auto frames=view.rendered_frames();
   step("unchanged model uses cached DX12 frame",frames>0&&capture("")==studio&&view.rendered_frames()==frames);
   auto press=[&](int key){
    QKeyEvent event(QEvent::KeyPress,key,Qt::NoModifier);
    QApplication::sendEvent(&view,&event);
   };
   for(auto key:{Qt::Key_A,Qt::Key_O,Qt::Key_K,Qt::Key_BracketRight}){
    press(key);
    const auto changed=capture(key==Qt::Key_K?"Skin":"");
    press(key==Qt::Key_BracketRight?Qt::Key_0:key);
    step(QString("DX12 preview control %1").arg(QKeySequence(key).toString()),
         changed!=studio&&capture("")==studio);
   }
   press(Qt::Key_C);
   const auto noContact=capture("Without contacts");
   press(Qt::Key_C);
   step("contact shading changes the material study",noContact!=studio&&capture("")==studio);
   press(Qt::Key_D);
   const auto portrait=capture("Lens");
   press(Qt::Key_Comma);
   const auto closer=capture("Near focus");
   press(Qt::Key_Period);
   press(Qt::Key_D);
   step("lens focus and reset",portrait!=studio&&closer!=portrait&&capture("")==studio);
   press(Qt::Key_T);
   const auto timed=capture("Render timings");
   press(Qt::Key_T);
   step("timing overlay toggles without changing the model",timed!=studio&&capture("")==studio);
   const bool targeted=view.set_skin_target(2)&&!view.set_skin_target(999);
   const auto selectedSkin=capture("Skin material");
   press(Qt::Key_B);
   const auto wrapped=capture("Fast skin");
   press(Qt::Key_B);
   step("subsurface transport changes skin",wrapped!=selectedSkin&&capture("")==selectedSkin);
   press(Qt::Key_D);
   capture("Portrait");
   press(Qt::Key_D);
   press(Qt::Key_K);
   step("skin preview can target one material",targeted&&selectedSkin!=studio&&capture("")==studio);
   QFile hdr(root.absoluteFilePath("Loft.hdr"));
   const auto bytes=fixture::loft();
   const bool written=hdr.open(QIODevice::WriteOnly)&&hdr.write(bytes)==bytes.size();
   hdr.close();
   const bool light=written&&view.load_environment(hdr.fileName());
   const auto loft=capture("Loft");
   press(Qt::Key_R);
   const auto rotated=capture("");
   step("HDR panorama rotation",rotated!=loft);
   step("HDR panorama changes lighting and survives a failed load",
        light&&loft!=studio&&!view.load_environment(root.absoluteFilePath("missing.hdr"))
        &&capture("")==rotated&&view.load_environment({})&&capture("")==studio);
   // Turn the row of spheres into a depth study and pull focus across it.
   auto orbit=[&](QEvent::Type type,qreal x,Qt::MouseButton button,Qt::MouseButtons buttons){
    const QPointF point(x,290);
    QMouseEvent e(type,point,point,button,buttons,Qt::NoModifier);
    QApplication::sendEvent(&view,&e);
   };
   orbit(QEvent::MouseButtonPress,400,Qt::LeftButton,Qt::LeftButton);
   orbit(QEvent::MouseMove,318,Qt::NoButton,Qt::LeftButton);
   orbit(QEvent::MouseButtonRelease,318,Qt::LeftButton,Qt::NoButton);
   view.load_environment(hdr.fileName());
   view.set_skin_target(2);
   const auto row=capture("All sharp");
   press(Qt::Key_D);
   for(int i=0;i<3;++i)press(Qt::Key_Comma);
   const auto front=capture("Front focus");
   for(int i=0;i<6;++i)press(Qt::Key_Period);
   const auto rear=capture("Rear focus");
   step("portrait focus across depth layers",row!=front&&front!=rear&&rear!=row&&view.backend().startsWith("DX12"));
  }
#endif
 }
 step("native cinema model and timeline",cinema::smoke(report));
 // 2. Every workspace in the required order, each running its own action
 for(int i=0;i<studio_count;++i){
  select_studio(i);
  QApplication::processEvents();
  QString detail;
  const bool passed=workspaces_[i]&&studio_stack_->currentIndex()==i&&workspaces_[i]->self_test(detail);
  report+=detail;
  step(QStringLiteral("workspace %1 %2").arg(i+1).arg(studio_name(Studio(i))),passed);
  shot(QStringLiteral("%1 %2").arg(i+1,2,10,QChar('0')).arg(studio_name(Studio(i))));
 }
 {
  // 3. Shell: studio row, explorer, panel manager, diagnostics, status
  select_group(3);   // Movie Studio
  step("studio row opens Movie Studio",studio_stack_->currentIndex()==int(Studio::Movie)&&group_buttons_->checkedId()==3
   &&studio_buttons_->button(int(Studio::Voice))->property("member").toBool());
  select_group(0);select_studio(int(Studio::Build));
  step("Build Studio selects the Build / Export studio button",group_buttons_->checkedId()==int(groups().size())-1);
  select_studio(int(Studio::Stage));
  step("Stage Studio selects Game Studio",group_buttons_->checkedId()==0);
  select_group(6);   // Code Studio panel
  step("studio row shows Code Studio panel",code_dock_->isVisible());
  refresh_explorer();
  int engines=0,workspaces=0;
  for(int t=0;t<explorer_->topLevelItemCount();++t){
   const auto* item=explorer_->topLevelItem(t);
   for(int c=0;c<item->childCount();++c){const auto k=item->child(c)->data(0,Qt::UserRole).toString();engines+=k=="engine";workspaces+=k=="workspace"&&t==2;}
  }
  step(QStringLiteral("project explorer lists %1 engines and %2 workspaces").arg(engines).arg(workspaces),engines==4&&workspaces==studio_count);
  set_all_panels(false);
  bool hidden=true;for(auto* d:docks())hidden=hidden&&d->isHidden();
  set_all_panels(true);
  bool shown=true;for(auto* d:docks())shown=shown&&!d->isHidden();
  step("panel manager hide all / show all",hidden&&shown);
  asset_dock_->setFloating(true);explorer_dock_->hide();
  repair_ui();
  step("repair UI docks and shows every panel",!asset_dock_->isFloating()&&!explorer_dock_->isHidden());
  QSettings().setValue("layouts/Test",saveState(1));refresh_saved_layouts();
  backups_dock_->hide();
  saved_layouts_->setCurrentText("Test");
  restoreState(QSettings().value("layouts/Test").toByteArray(),1);
  step("saved layout restores panels",!backups_dock_->isHidden());
  refresh_diagnostics();
  bool no_errors=true;for(int r=0;r<diagnostics_->count();++r)no_errors=no_errors&&!diagnostics_->item(r)->text().startsWith(QStringLiteral("✗"));
  step(QStringLiteral("diagnostics: %1").arg(diagnostics_dock_->windowTitle()),no_errors&&diagnostics_->count()>=4);
  update_status();
  step("status bar shows the project engine",st_engine_->text().contains(QStringLiteral("Platformer")));
  {
   // Hardware: detected off the UI thread; only detected capabilities shown.
   system_panel_->start_detection();
   QElapsedTimer t;t.start();
   while(!system_panel_->ready()&&t.elapsed()<20000)QApplication::processEvents(QEventLoop::AllEvents,50);
   const auto& hw=system_panel_->info();
   const auto caps=system::to_capabilities(hw);
   report+=QStringLiteral("  hardware: %1\n").arg(system_panel_->summary());
   for(const auto& g:hw.gpus)report+=QStringLiteral("  adapter: %1%2, DX12 %3 %4, VRAM %5\n").arg(QString::fromStdString(g.name),g.software?QStringLiteral(" (software)"):QString())
    .arg(g.dx12?"yes":"no").arg(QString::fromStdString(g.feature_level),QString::fromStdString(system::format_bytes(g.dedicated_vram)));
   report+=QStringLiteral("  NPU: %1 %2\n").arg(QString::fromLatin1(system::detection_name(hw.npu)),QString::fromStdString(hw.npu_note));
   bool gpus_ok=true;
#ifdef _WIN32
   gpus_ok=!hw.gpus.empty();
#endif
   step(QStringLiteral("system panel detects hardware in %1 ms").arg(t.elapsed()),
    system_panel_->ready()&&hw.logical_cores>=1&&hw.total_ram>0&&gpus_ok&&caps.npu==(hw.npu==system::Detection::Detected)
    &&!hardware_label_->text().isEmpty());
   update_status();
   const QString pill=lsr_pill_->text();
   const bool pill_ok=caps.dx12?!pill.contains(QStringLiteral("software"))&&!pill.contains(QStringLiteral("no DX12"))
    :system::software_dx12_only(hw)?pill.contains(QStringLiteral("software")):pill.contains(QStringLiteral("no DX12"));
   report+=QStringLiteral("  renderer pill: %1\n").arg(pill);
   step("renderer pill matches detected DX12 hardware",pill_ok);
  }
  // Must fit a 1024x768 screen (taskbar included) so it can maximise and
  // go full screen on small or highly scaled displays.
  const QSize min_size=layout()->totalMinimumSize();
  {
   QStringList parts;
   for(auto* d:docks())if(d->isVisible())parts<<QStringLiteral("%1 %2x%3").arg(d->objectName()).arg(d->minimumSizeHint().width()).arg(d->minimumSizeHint().height());
   for(auto* b:{header_bar_,studio_bar_,workspace_bar_})parts<<QStringLiteral("%1 %2x%3").arg(b->objectName()).arg(b->minimumSizeHint().width()).arg(b->minimumSizeHint().height());
   parts<<QStringLiteral("central %1x%2").arg(centralWidget()->minimumSizeHint().width()).arg(centralWidget()->minimumSizeHint().height());
   report+=QStringLiteral("  minimum sizes: %1\n").arg(parts.join(QStringLiteral(", ")));
  }
  step(QStringLiteral("window fits small screens (minimum %1x%2)").arg(min_size.width()).arg(min_size.height()),
   min_size.width()<=1000&&min_size.height()<=700);
  {
   // At 1024 px wide every studio button, Build / Export included, stays on the row.
   showNormal();resize(1024,700);QApplication::processEvents();
   auto* build=group_buttons_->button(int(groups().size())-1);
   bool all_visible=true;for(auto* b:group_buttons_->buttons())all_visible=all_visible&&b->isVisible()&&b->geometry().right()<=studio_bar_->width();
   step(QStringLiteral("1024-px window keeps Build / Export on the studio row"),
    all_visible&&build->isVisible());
   bool readable=true;
   for(auto* label:{lsr_pill_,physics_pill_,engine_pill_,version_pill_})
    if(label->isVisible()&&label->width()<label->sizeHint().width())readable=false;
   step("narrow header keeps visible status labels readable",readable);
   shot(QStringLiteral("12 Narrow window"));
   resize(1600,940);QApplication::processEvents();
  }
  auto wait_for=[&](bool full){
   QElapsedTimer t;t.start();
   while(windowState().testFlag(Qt::WindowFullScreen)!=full&&t.elapsed()<3000)QApplication::processEvents(QEventLoop::AllEvents,50);
   QApplication::processEvents();
  };
  fullscreen_action_->trigger();wait_for(true);
  {
   const QRect sg=screen()?screen()->geometry():QRect();
   report+=QStringLiteral("  full screen detail: state 0x%1, handle visibility %2, window %3x%4+%5+%6, screen %7x%8, native %9\n")
    .arg(int(windowState()),0,16).arg(windowHandle()?int(windowHandle()->visibility()):-1)
    .arg(geometry().width()).arg(geometry().height()).arg(geometry().x()).arg(geometry().y())
    .arg(sg.width()).arg(sg.height()).arg(QGuiApplication::platformName());
  }
  const QString on=QStringLiteral("%1%2%3%4").arg(windowState().testFlag(Qt::WindowFullScreen)).arg(fullscreen_action_->isChecked())
   .arg(escape_->isEnabled()).arg(!window_buttons_->isHidden());
  set_fullscreen(false);wait_for(false);
  const QString off=QStringLiteral("%1%2%3%4").arg(!windowState().testFlag(Qt::WindowFullScreen)).arg(!fullscreen_action_->isChecked())
   .arg(!escape_->isEnabled()).arg(window_buttons_->isHidden());
  step(QStringLiteral("full screen on (F11) shows header window buttons, and off again [state/action/esc/buttons on %1 off %2]").arg(on,off),
   on==QStringLiteral("1111")&&off==QStringLiteral("1111"));
  showNormal();resize(1600,940);QApplication::processEvents();
  diagnostics_dock_->raise();
  select_studio(int(Studio::Stage));
  shot(QStringLiteral("11 Shell"));

  // 4. Universal prompt and code panel round trip
  prompt_target_->setCurrentIndex(prompt_target_->findData(int(Studio::Stage)));
  prompt_->setPlainText(QStringLiteral("a short temple arena"));
  run_prompt();
  step("prompt workspace drives Stage Studio",doc_.session().stage_objects().size()==8);
  load_code_panel();
  const QString text=code_->toPlainText();
  step("code panel apply round trip",!text.isEmpty()&&doc_.apply_project_text(text)&&doc_.project_text()==text);
  step("invalid code rejected",!doc_.apply_project_text(QStringLiteral("not a project")));
  // 5. Undo/redo across the whole document
  const QString before=doc_.project_text();
  doc_.undo_stack()->undo();const bool undone=doc_.project_text()!=before;
  doc_.undo_stack()->redo();
  step("undo/redo stack",undone&&doc_.project_text()==before&&doc_.undo_stack()->count()>5);
  step(QStringLiteral("compact default panels (prompt %1 px)").arg(prompt_dock_->height()),prompt_dock_->height()<=280);
  code_dock_->hide();
  const QByteArray hidden_state=saveState(1);
  code_dock_->show();restoreState(hidden_state,1);
  step("dock hide restored from saved layout",code_dock_->isHidden());
  code_dock_->show();

  // 6. Save -> autosave recovery -> reopen -> backups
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
  doc_.apply(QStringLiteral("second save"),[&]{return doc_.character().set_name(L"Second");});
  doc_.save();
  refresh_backups();
  const int backup_rows=backups_->rowCount();
  QString bak;for(int r=0;r<backup_rows;++r)if(backups_->item(r,1)->text()==tr("Backup")){bak=backups_->item(r,0)->data(Qt::UserRole).toString();break;}
  const auto objects_now=doc_.session().stage_objects().size();
  const bool restored=!bak.isEmpty()&&doc_.restore_backup(bak)&&doc_.dirty();
  doc_.undo_stack()->undo();
  step(QStringLiteral("backups panel lists %1 files and restores a backup (undoable)").arg(backup_rows),
   backup_rows>=2&&restored&&doc_.session().stage_objects().size()==objects_now);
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
