#include "editor_document.hpp"
#include "prompt_interpreter.hpp"
#include "project_clone.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUndoCommand>
#include <locale>
#include <sstream>

namespace mtb::editor {

std::filesystem::path to_path(const QString& s){
#ifdef _WIN32
 return std::filesystem::path(s.toStdWString());
#else
 return std::filesystem::path(s.toStdString());
#endif
}
QString from_path(const std::filesystem::path& p){
#ifdef _WIN32
 return QString::fromStdWString(p.wstring());
#else
 return QString::fromStdString(p.string());
#endif
}

namespace {
const FrameworkInfo frameworks[]={
 {Framework::Fighting,"Fighting",true,sim_make::EngineId::Fighting,"Combat, teams, moves and finishers"},
 {Framework::Platformer,"Platformer",true,sim_make::EngineId::Platformer,"Traversal, abilities and connected worlds"},
 {Framework::SurvivalHorror,"Survival Horror",true,sim_make::EngineId::SurvivalHorror,"Exploration, cameras, inventory and puzzles"},
 {Framework::Racing,"Racing",false,sim_make::EngineId::Platformer,"Planned: no racing engine in Core yet"},
 {Framework::SimMake,"SIM MAKE",true,sim_make::EngineId::TransportTycoon,"City building, transport and urban simulation"},
 {Framework::Movie,"Movie",true,sim_make::EngineId::Platformer,"Timeline, cameras, voice and export; no gameplay physics"},
 {Framework::Simulation,"Simulation",false,sim_make::EngineId::TransportTycoon,"Planned: general simulation engine not in Core yet"},
};
const char* studios[]={"Character Studio","Asset Studio","Texture Studio","Stage Studio","World Studio",
 "Motion Studio","Movie Studio","Voice Studio","Clone Mode","Build Studio","Blueprint Studio"};
const char* kind_folder(sim_make::AssetKind k){
 static const char* names[]={"Characters","Stages","Backgrounds","Animations","Audio","Effects","TileSets","Buildings","Roads","Vehicles","UserInterface","Images","Videos","FrameSequences"};
 const auto i=static_cast<unsigned>(k);return i<14?names[i]:"Other";
}
std::string character_text(const character::CharacterModel& model){
 std::ostringstream out;out.imbue(std::locale::classic());
 out.precision(17);
 if(!model.save(out))return {};
 return out.str();
}

class SnapshotCommand : public QUndoCommand {
 EditorDocument* doc_;QByteArray before_,after_;bool first_=true;
public:
 SnapshotCommand(EditorDocument* doc,const QString& label,QByteArray before,QByteArray after)
  :QUndoCommand(label),doc_(doc),before_(std::move(before)),after_(std::move(after)){}
 void undo()override{doc_->restore(before_);}
 void redo()override{if(first_){first_=false;return;}doc_->restore(after_);}
};
}

const FrameworkInfo& framework_info(Framework f){
 const auto i=static_cast<unsigned>(f);
 return frameworks[i<static_cast<unsigned>(Framework::Count)?i:1];
}
const char* creation_mode_name(CreationMode m){
 switch(m){case CreationMode::Manual:return "Manual";case CreationMode::AiAssisted:return "AI Assisted";case CreationMode::Hybrid:return "Hybrid";default:return "Manual";}
}
const char* input_source_name(InputSource s){
 switch(s){case InputSource::Prompt:return "Prompt";case InputSource::Text:return "TXT";case InputSource::Image:return "Image";
  case InputSource::Model:return "Model";case InputSource::Clone:return "Clone";default:return "Prompt";}
}
const char* studio_name(Studio s){const auto i=static_cast<unsigned>(s);return i<unsigned(studio_count)?studios[i]:"";}

EditorDocument::EditorDocument(QObject* parent):QObject(parent){
 undo_.setUndoLimit(200);
 connect(&undo_,&QUndoStack::cleanChanged,this,[this](bool clean){if(clean&&dirty_){dirty_=false;Q_EMIT changed();}});
}

QString EditorDocument::folder()const{return path_.isEmpty()?QString():QFileInfo(path_).absolutePath();}
QString EditorDocument::name()const{return is_open()?QString::fromStdString(session_.setup().project_name):QString();}
Framework EditorDocument::framework()const{
 const int f=state_.value("framework").toInt(static_cast<int>(Framework::Platformer));
 return f>=0&&f<static_cast<int>(Framework::Count)?static_cast<Framework>(f):Framework::Platformer;
}

void EditorDocument::touch(){
 if(restoring_)return;
 dirty_=true;Q_EMIT changed();
}

bool EditorDocument::apply(const QString& label,const std::function<bool()>& change){
 if(!is_open()||!change)return false;
 const QByteArray before=snapshot();
 bool ok=false;
 try{ok=change();}catch(...){ok=false;}
 if(!ok){restore(before);return fail(tr("%1 was not applied: the values were rejected.").arg(label));}
 const QByteArray after=snapshot();
 if(after==before)return true;
 undo_.push(new SnapshotCommand(this,label,before,after));
 touch();return true;
}

QJsonObject EditorDocument::state_with_character()const{
 QJsonObject out=state_;
 out.insert("character",QString::fromStdString(character_text(character_)));
 out.insert("format",1);
 return out;
}

bool EditorDocument::load_state(const QJsonObject& object){
 character::CharacterModel model;
 const auto text=object.value("character").toString().toStdString();
 if(!text.empty()&&!character::load_character_document(text,model))return false;
 character_=std::move(model);
 state_=object;state_.remove("character");
 return true;
}

QString EditorDocument::project_text()const{
 if(!is_open())return {};
 std::ostringstream out;out.imbue(std::locale::classic());
 if(!sim_make::save_project(out,session_))return {};
 return QString::fromStdString(out.str());
}

bool EditorDocument::apply_project_text(const QString& text){
 return apply(tr("Edit project text"),[&]{
  std::istringstream in(text.toStdString());in.imbue(std::locale::classic());
  sim_make::HybridProjectSession next;
  if(!sim_make::load_project(in,next))return false;
  session_=std::move(next);return true;
 });
}

QByteArray EditorDocument::snapshot()const{
 QJsonObject root;
 root.insert("project",project_text());
 root.insert("state",state_with_character());
 return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

bool EditorDocument::restore(const QByteArray& data){
 const auto root=QJsonDocument::fromJson(data).object();
 std::istringstream in(root.value("project").toString().toStdString());in.imbue(std::locale::classic());
 sim_make::HybridProjectSession next;
 if(!sim_make::load_project(in,next))return false;
 const auto saved_state=state_;const auto saved_character=character_;
 if(!load_state(root.value("state").toObject())){state_=saved_state;character_=saved_character;return false;}
 session_=std::move(next);
 if(!path_.isEmpty())session_.media_timeline().bind_audio_root(to_path(folder()));
 if(!restoring_){dirty_=true;}
 Q_EMIT changed();return true;
}

std::vector<MotionKey> EditorDocument::motion_keys()const{
 std::vector<MotionKey> out;
 for(const auto& v:state_.value("motion").toArray()){
  const auto o=v.toObject();
  out.push_back({o.value("p").toInt(),o.value("t").toDouble(),o.value("v").toDouble()});
 }
 return out;
}
void EditorDocument::set_motion_keys(const std::vector<MotionKey>& keys){
 QJsonArray array;
 for(const auto& k:keys)array.append(QJsonObject{{"p",k.param},{"t",k.time_s},{"v",k.value}});
 state_.insert("motion",array);
}

QString EditorDocument::editor_state_path(const QString& project_file)const{return project_file+".editor.json";}

bool EditorDocument::write_editor_state(const QString& project_file){
 QSaveFile file(editor_state_path(project_file));
 if(!file.open(QIODevice::WriteOnly))return false;
 const auto data=QJsonDocument(state_with_character()).toJson();
 if(file.write(data)!=data.size())return false;
 return file.commit();
}

bool EditorDocument::read_editor_state(const QString& project_file){
 QFile file(editor_state_path(project_file));
 if(!file.exists()){state_=QJsonObject{};character_=character::CharacterModel{};return true;}
 if(!file.open(QIODevice::ReadOnly)||file.size()>16*1024*1024)return false;
 QJsonParseError error{};
 const auto doc=QJsonDocument::fromJson(file.readAll(),&error);
 return error.error==QJsonParseError::NoError&&doc.isObject()&&load_state(doc.object());
}

std::uint64_t EditorDocument::next_asset_id()const{
 std::uint64_t id=0;
 for(const auto& r:session_.assets().records())id=(std::max)(id,r.id);
 return id+1;
}

QString EditorDocument::absolute_asset_path(const sim_make::AssetRecord& record)const{
 return QDir(folder()).absoluteFilePath(QString::fromStdString(record.relative_source));
}

bool EditorDocument::import_asset(const QString& source,sim_make::AssetKind kind,std::uint64_t* id_out){
 if(!is_open()||path_.isEmpty())return fail(tr("Save the project before importing assets."));
 QFileInfo info(source);
 if(!info.isFile())return fail(tr("%1 is not a file.").arg(source));
 const QString relative_dir=QStringLiteral("Assets/%1").arg(kind_folder(kind));
 QDir root(folder());
 if(!root.mkpath(relative_dir))return fail(tr("Could not create %1.").arg(relative_dir));
 QString base=info.fileName().left(96);
 for(auto& c:base)if(QStringLiteral("<>:\"|?*\\/").contains(c)||c.unicode()<32)c='_';
 QString relative=relative_dir+"/"+base;
 for(int n=2;QFileInfo::exists(root.absoluteFilePath(relative));++n)
  relative=relative_dir+QStringLiteral("/%1_%2").arg(n).arg(base);
 QFile in(source);
 if(!in.open(QIODevice::ReadOnly))return fail(tr("Could not read %1.").arg(source));
 const QByteArray bytes=in.readAll();
 QSaveFile out(root.absoluteFilePath(relative));
 if(!out.open(QIODevice::WriteOnly)||out.write(bytes)!=bytes.size()||!out.commit())return fail(tr("Could not copy %1 into the project.").arg(source));
 sim_make::AssetRecord record;
 record.id=next_asset_id();
 record.engine=session_.setup().engine;
 record.kind=kind;
 record.logical_name=info.completeBaseName().left(120).toStdString();
 if(record.logical_name.empty())record.logical_name="asset";
 record.relative_source=relative.toStdString();
 record.content_hash=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex().toStdString();
 record.state=sim_make::AssetState::Imported;
 // Character models go through Core's GLB 2.0 validation (CharacterModelImport).
 const bool glb=kind==sim_make::AssetKind::Character&&info.suffix().compare("glb",Qt::CaseInsensitive)==0;
 if(glb&&!relative.endsWith(".glb")){QFile::remove(root.absoluteFilePath(relative));return fail(tr("Rename %1 so it ends in .glb.").arg(info.fileName()));}
 const std::vector<unsigned char> glb_bytes=glb?std::vector<unsigned char>(bytes.begin(),bytes.end()):std::vector<unsigned char>{};
 const bool ok=apply(tr("Import %1").arg(info.fileName()),[&]{return glb?session_.register_character_glb(glb_bytes,record):session_.add_asset(record);});
 if(!ok){QFile::remove(root.absoluteFilePath(relative));return false;}
 if(id_out)*id_out=record.id;
 return true;
}

bool EditorDocument::create(const NewProjectSpec& spec){
 const auto& fw=framework_info(spec.framework);
 if(!fw.available)return fail(tr("%1 projects are not available yet: %2.").arg(fw.label,fw.note));
 const QString name=spec.name.trimmed();
 if(name.isEmpty()||name.size()>96)return fail(tr("Enter a project name of 1 to 96 characters."));
 for(const auto c:name)if(QStringLiteral("<>:\"|?*\\/").contains(c)||c.unicode()<32)
  return fail(tr("The project name cannot contain %1.").arg(c));
 QDir parent(spec.parent_folder);
 if(spec.parent_folder.isEmpty()||!parent.mkpath(name))return fail(tr("Could not create the project folder in %1.").arg(spec.parent_folder));
 const QString file=QDir(parent.absoluteFilePath(name)).absoluteFilePath(name+".mtbx");
 if(QFileInfo::exists(file))return fail(tr("A project already exists at %1.").arg(file));

 sim_make::ProjectSetup setup;
 setup.project_name=name.toStdString();
 setup.engine=fw.engine;
 setup.dimension=spec.dimension;
 setup.local_players=spec.players?spec.players:1;
 const auto* engine=sim_make::EngineRegistry{}.descriptor(setup.engine);
 if(engine&&setup.local_players>engine->max_local_players)setup.local_players=engine->max_local_players;
 setup.physics=(spec.framework==Framework::Movie||!engine||!engine->supports_physics_provider)
  ?stage::PhysicsProvider::None:stage::PhysicsProvider::MTBX;
 sim_make::HybridProjectSession next;
 if(!next.create(setup))return fail(tr("Core rejected the project setup."));

 const QJsonObject initial{{"framework",static_cast<int>(spec.framework)},{"mode",static_cast<int>(spec.mode)},
  {"input",static_cast<int>(spec.input)},{"prompt",spec.input_text},
  {"created",QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
 if(spec.input==InputSource::Clone){
  if(spec.input_path.isEmpty())return fail(tr("Choose a source project."));
  EditorDocument candidate;
  candidate.session_=std::move(next);
  candidate.state_=initial;
  candidate.path_=file;
  ProjectClone copy(QFileInfo(spec.input_path).absolutePath(),candidate.folder());
  if(!candidate.prepare_clone(copy,spec.input_path,true,true,true,true))return fail(candidate.last_error());
  return publish_copy(copy,candidate);
 }

 close();
 session_=std::move(next);
 character_=character::CharacterModel{};
 state_=initial;
 path_=file;
 restoring_=true;  // creation steps below are the baseline, not undo entries

 bool ok=true;
 QString detail;
 const bool generate=spec.mode!=CreationMode::Manual;
 if(generate&&(spec.input==InputSource::Prompt||spec.input==InputSource::Text)){
  const auto plan=interpret_prompt(spec.input_text,spec.framework);
  character::CharacterModel model;
  ok=character::generate_character(plan.character,model);
  if(ok)character_=std::move(model);
  if(ok&&spec.framework!=Framework::Movie)ok=stage::generate_project_stage(session_,plan.stage,true);
  detail=plan.summary;
 }
 if(ok&&!save()){ok=false;}
 if(ok&&(spec.input==InputSource::Image||spec.input==InputSource::Model)&&!spec.input_path.isEmpty()){
  const auto kind=spec.input==InputSource::Image?sim_make::AssetKind::Background:sim_make::AssetKind::Character;
  std::uint64_t id=0;
  ok=import_asset(spec.input_path,kind,&id);
  if(ok&&kind==sim_make::AssetKind::Background){
   auto config=session_.stage_config();
   const auto* rec=session_.assets().find(id);
   config.layers[0]={to_path(absolute_asset_path(*rec)).wstring(),0.0,0,0,true};
   ok=session_.update_stage_config(config);
  }
  if(ok)ok=save();
 }
 restoring_=false;
 if(!ok){
  const QString reason=error_;
  close();
  return fail(tr("The project could not be created: %1").arg(reason));
 }
 undo_.clear();undo_.setClean();dirty_=false;
 session_.media_timeline().bind_audio_root(to_path(folder()));
 Q_EMIT opened();Q_EMIT changed();
 Q_EMIT message(detail.isEmpty()?tr("Created %1").arg(file):tr("Created %1 (%2)").arg(file,detail));
 return true;
}

// Prepare on a detached document. Validation and file errors never enter apply(),
// which would otherwise replace the specific error and dirty the live document.
bool EditorDocument::prepare_clone(ProjectClone& copy,const QString& source_file,bool stage,bool character,bool timeline,bool assets){
 sim_make::HybridProjectSession source;
 if(!sim_make::load_project_file(to_path(source_file),source))return fail(tr("%1 is not a readable MTBStudioX project.").arg(source_file));
 if(character&&QFileInfo::exists(editor_state_path(source_file))){
  const auto previous=state_;
  if(!read_editor_state(source_file))return fail(tr("Cannot read character and motion from %1.").arg(editor_state_path(source_file)));
  const auto motion=state_.value("motion");
  state_=previous;
  if(!motion.isUndefined())state_.insert("motion",motion);
 }
 if(!copy.merge(source,session_,stage,timeline,assets))return fail(copy.error());
 return true;
}

bool EditorDocument::clone_from(const QString& source_file,bool stage,bool character,bool timeline,bool assets){
 if(!is_open()||path_.isEmpty())return fail(tr("Open a project first."));
 if(!stage&&!character&&!timeline&&!assets)return fail(tr("Select something to clone."));
 EditorDocument candidate;
 candidate.session_=session_;
 candidate.character_=character_;
 candidate.state_=state_;
 candidate.path_=path_;
 ProjectClone copy(QFileInfo(source_file).absolutePath(),folder());
 if(!candidate.prepare_clone(copy,source_file,stage,character,timeline,assets))return fail(candidate.last_error());
 if(candidate.project_text().isEmpty())return fail(tr("The combined project cannot be saved."));
 const bool ok=apply(tr("Clone from %1").arg(QFileInfo(source_file).fileName()),[&]{
  session_=std::move(candidate.session_);
  character_=std::move(candidate.character_);
  state_=std::move(candidate.state_);
  return true;
 });
 if(ok)copy.commit();
 return ok;
}

bool EditorDocument::duplicate_to(const QString& file){
 if(!is_open()||path_.isEmpty()||file.isEmpty())return fail(tr("Choose a new project file."));
 EditorDocument candidate;
 candidate.path_=QFileInfo(file).absoluteFilePath();
 candidate.character_=character_;
 candidate.state_=state_;
 candidate.session_=session_;
 // Preserve setup, bindings and editor changes, but rebuild the file-backed
 // collections so timeline audio snapshots also use the new filenames.
 auto& next=candidate.session_;
 next.assets()={};
 next.restore_stage_config({});
 next.media_timeline()={};
 next.dialogue().clear();
 next.video_scenes().clear();
 ProjectClone copy(folder(),candidate.folder());
 if(!copy.merge(session_,next,true,true,true))return fail(copy.error());
 return publish_copy(copy,candidate);
}

bool EditorDocument::publish_copy(ProjectClone& copy,EditorDocument& candidate){
 const auto file=candidate.path_;
 const auto state=editor_state_path(file);
 for(const auto& path:{file,state,file+".autosave.mtbx"}){
  const QFileInfo info(path);
  if(info.exists()||info.isSymbolicLink())return fail(tr("Choose a new project name. %1 already exists.").arg(path));
 }
 // Stage both files privately. Publish the project last, with no replacement
 // of existing files or interference with another project's backup chain.
 QTemporaryDir staging(QDir(candidate.folder()).filePath(".clone-XXXXXX"));
 if(!staging.isValid())return fail(tr("Cannot create temporary files in %1.").arg(candidate.folder()));
 const auto temp=staging.filePath("project.mtbx");
 if(!sim_make::save_project_file(to_path(temp),candidate.session_,0)||
    !candidate.write_editor_state(temp))return fail(tr("Cannot save the copied project at %1.").arg(file));
 if(!QFile::rename(editor_state_path(temp),state))return fail(tr("Cannot write %1.").arg(state));
 if(!QFile::rename(temp,file)){
  QFile::remove(state);
  return fail(tr("Cannot write %1.").arg(file));
 }
 candidate.session_.media_timeline().bind_audio_root(to_path(candidate.folder()));
 copy.commit();
 close();
 session_=std::move(candidate.session_);
 character_=std::move(candidate.character_);
 state_=std::move(candidate.state_);
 path_=file;
 Q_EMIT opened();Q_EMIT changed();Q_EMIT message(tr("Created %1").arg(file));
 return true;
}

bool EditorDocument::restore_backup(const QString& file){
 return apply(tr("Restore %1").arg(QFileInfo(file).fileName()),[&]{
  sim_make::HybridProjectSession next;
  if(!sim_make::load_project_file(to_path(file),next))return false;
  session_=std::move(next);
  if(!path_.isEmpty())session_.media_timeline().bind_audio_root(to_path(folder()));
  return true;
 });
}

QStringList EditorDocument::recovery_files()const{
 QStringList out;
 if(path_.isEmpty())return out;
 if(QFileInfo::exists(path_))out<<path_;
 for(const auto& p:sim_make::collect_project_recovery_candidates(to_path(path_),3,true)){
  const QString f=from_path(p);
  if(!out.contains(f)&&QFileInfo::exists(f))out<<f;
 }
 return out;
}

bool EditorDocument::save(){
 if(!is_open()||path_.isEmpty())return fail(tr("There is no project to save."));
 if(!sim_make::save_project_file(to_path(path_),session_,3))return fail(tr("Saving %1 failed. The previous version and its backups are unchanged.").arg(path_));
 if(!write_editor_state(path_))return fail(tr("The project was saved but the editor state (%1) could not be written.").arg(editor_state_path(path_)));
 const auto autosave_file=path_+".autosave.mtbx";
 QFile::remove(autosave_file);QFile::remove(editor_state_path(autosave_file));
 undo_.setClean();dirty_=false;
 Q_EMIT changed();Q_EMIT message(tr("Saved %1").arg(path_));
 return true;
}

bool EditorDocument::save_as(const QString& file){
 const QString previous=path_;
 path_=QFileInfo(file).absoluteFilePath();
 if(save()){session_.media_timeline().bind_audio_root(to_path(folder()));return true;}
 path_=previous;return false;
}

bool EditorDocument::autosave(){
 if(!is_open()||path_.isEmpty()||!dirty_)return false;
 const auto file=path_+".autosave.mtbx";
 return sim_make::save_project_file(to_path(file),session_,1)&&write_editor_state(file);
}

bool EditorDocument::has_newer_autosave(const QString& file)const{
 const QFileInfo autosave(file+".autosave.mtbx"),primary(file);
 return autosave.isFile()&&(!primary.isFile()||autosave.lastModified()>primary.lastModified());
}

bool EditorDocument::open(const QString& file,bool prefer_newer_autosave){
 const QString absolute=QFileInfo(file).absoluteFilePath();
 sim_make::HybridProjectSession next;
 QString loaded_from=absolute;
 const bool use_autosave=prefer_newer_autosave&&has_newer_autosave(absolute);
 bool ok=false;
 if(use_autosave&&sim_make::load_project_file(to_path(absolute+".autosave.mtbx"),next))
  {ok=true;loaded_from=absolute+".autosave.mtbx";}
 if(!ok)ok=sim_make::load_project_file(to_path(absolute),next);
 if(!ok){
  // Primary unreadable: fall back to Core's backup chain (.bak1..3, interrupted writes).
  std::filesystem::path recovered;
  if(sim_make::load_first_valid_project_file(sim_make::collect_project_recovery_candidates(to_path(absolute),3,true),next,&recovered)){
   ok=true;loaded_from=from_path(recovered);
  }
 }
 if(!ok)return fail(tr("%1 could not be opened and no readable backup was found.").arg(absolute));
 close();
 session_=std::move(next);
 path_=absolute;
 if(!read_editor_state(loaded_from)&&!read_editor_state(absolute)){
  state_=QJsonObject{};character_=character::CharacterModel{};
  Q_EMIT message(tr("The editor state for %1 was unreadable; character and layout were reset.").arg(QFileInfo(absolute).fileName()));
 }
 undo_.clear();
 dirty_=loaded_from!=absolute;  // recovered content still needs a manual save
 session_.media_timeline().bind_audio_root(to_path(folder()));
 Q_EMIT opened();Q_EMIT changed();
 Q_EMIT message(loaded_from==absolute?tr("Opened %1").arg(absolute):tr("Recovered %1 from %2. Save to keep it.").arg(QFileInfo(absolute).fileName(),QFileInfo(loaded_from).fileName()));
 return true;
}

void EditorDocument::close(){
 const bool was_open=is_open();
 session_=sim_make::HybridProjectSession{};
 character_=character::CharacterModel{};
 state_=QJsonObject{};
 path_.clear();undo_.clear();dirty_=false;
 if(was_open)Q_EMIT closed();
}

bool EditorDocument::export_package(QString* out_folder){
 if(!is_open()||path_.isEmpty())return fail(tr("There is no project to export."));
 if(dirty_&&!save())return false;
 QDir root(folder());
 const QString relative=QStringLiteral("Export/%1").arg(name());
 QDir target(root.absoluteFilePath(relative));
 // Only ever remove a folder this editor wrote (it holds our manifest).
 if(target.exists()){
  if(!QFileInfo::exists(target.absoluteFilePath("manifest.json")))return fail(tr("%1 exists and was not written by the editor; move it first.").arg(target.absolutePath()));
  if(!target.removeRecursively())return fail(tr("Could not clear %1.").arg(target.absolutePath()));
 }
 if(!root.mkpath(relative))return fail(tr("Could not create %1.").arg(target.absolutePath()));
 const QString project=target.absoluteFilePath(name()+".mtbx");
 if(!sim_make::save_project_file(to_path(project),session_,0))return fail(tr("Exporting the project file failed."));
 QFile::copy(editor_state_path(path_),editor_state_path(project));
 {
  QSaveFile f(target.absoluteFilePath(name()+".mtbchar"));
  const auto text=character_text(character_);
  if(text.empty()||!f.open(QIODevice::WriteOnly)||f.write(text.data(),qint64(text.size()))!=qint64(text.size())||!f.commit())
   return fail(tr("Exporting the character failed."));
 }
 int copied=0;
 for(const auto& record:session_.assets().records()){
  const QString from=absolute_asset_path(record);
  const QString to=target.absoluteFilePath(QString::fromStdString(record.relative_source));
  if(!QFileInfo::exists(from))continue;
  QDir().mkpath(QFileInfo(to).absolutePath());
  if(QFile::copy(from,to))++copied;
 }
 bool has_layers=false;
 for(const auto& l:session_.stage_config().layers)if(!l.path.empty())has_layers=true;
 if(has_layers){
  stage::StageConfig packaged;
  if(!stage::package_assets(session_.stage_config(),to_path(target.absoluteFilePath("Stage")),packaged))
   return fail(tr("Packaging the stage layers failed (a layer image is missing)."));
 }
 QJsonObject manifest{
  {"format","MTBStudioX export 1"},{"name",name()},
  {"framework",framework_info(framework()).label},
  {"engine",sim_make::EngineRegistry{}.descriptor(session_.setup().engine)->display_name},
  {"assets",int(session_.assets().records().size())},{"asset_files_copied",copied},
  {"stage_objects",int(session_.stage_objects().size())},
  {"timeline_clips",int(session_.media_timeline().clips().size())},
  {"dialogue_lines",int(session_.dialogue().size())},
  {"exported",QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
 QSaveFile m(target.absoluteFilePath("manifest.json"));
 if(!m.open(QIODevice::WriteOnly)||m.write(QJsonDocument(manifest).toJson())<0||!m.commit())return fail(tr("Writing the export manifest failed."));
 if(out_folder)*out_folder=target.absolutePath();
 Q_EMIT message(tr("Exported to %1").arg(target.absolutePath()));
 return true;
}

}
