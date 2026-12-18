#pragma once
// The Qt editor's project document. It owns one Core HybridProjectSession and
// the editor-only state (framework, creation mode, prompt, code panel,
// character, motion keys) and is the single place that saves, reopens,
// recovers and exports a project. Every change goes through apply() so it is
// undoable and marks the project dirty.
#include "../Core/hybrid_project_files.hpp"
#include "../Core/hybrid_project_persistence.hpp"
#include "../Core/character_generation_document.hpp"
#include "../Core/stage_generation_session.hpp"
#include "../Core/stage_package.hpp"

#include <QObject>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUndoStack>
#include <functional>

namespace mtb::editor {

// Project frameworks offered by the wizard. Racing and Simulation have no Core
// engine yet, so the wizard shows them disabled rather than faking them.
// Saved as numbers in editor state: append new frameworks just before Count.
enum class Framework { Fighting, Platformer, SurvivalHorror, Racing, SimMake, Movie, Simulation, Fps, Count };
// Movie and FPS projects have no 2D stage to generate or to check.
inline bool framework_uses_stage(Framework f){return f!=Framework::Movie&&f!=Framework::Fps;}
enum class CreationMode { Manual, AiAssisted, Hybrid, Count };
enum class InputSource { Prompt, Text, Image, Model, Clone, Count };

struct FrameworkInfo {
 Framework id;
 const char* label;
 bool available;
 sim_make::EngineId engine;
 const char* note;
};
const FrameworkInfo& framework_info(Framework f);
const char* creation_mode_name(CreationMode m);
const char* input_source_name(InputSource s);

// Workspaces in the owner's required order. Index = position in the dashboard.
enum class Studio { Character, Asset, Texture, Stage, World, Motion, Movie, Voice, Clone, Build, Blueprint, Count };
inline constexpr int studio_count=static_cast<int>(Studio::Count);
const char* studio_name(Studio s);

struct NewProjectSpec {
 QString name;
 QString parent_folder;        // project goes in <parent>/<name>/<name>.mtbx
 Framework framework=Framework::Platformer;
 CreationMode mode=CreationMode::Manual;
 InputSource input=InputSource::Prompt;
 QString input_text;           // prompt or TXT contents
 QString input_path;           // image, model or project to clone
 sim_make::WorldDimension dimension=sim_make::WorldDimension::TwoD;
 unsigned players=1;
};

// One motion key: time and a value for one character body/face parameter.
struct MotionKey { int param=0; double time_s=0; double value=0; };

class EditorDocument : public QObject {
 Q_OBJECT
public:
 explicit EditorDocument(QObject* parent=nullptr);

 bool is_open()const{return session_.open();}
 bool dirty()const{return dirty_;}
 QString path()const{return path_;}
 QString folder()const;
 QString name()const;
 QString last_error()const{return error_;}

 bool create(const NewProjectSpec& spec);
 bool open(const QString& file,bool prefer_newer_autosave=true);
 bool save();
 bool save_as(const QString& file);
 bool autosave();
 bool has_newer_autosave(const QString& file)const;
 // Writes <folder>/Export/<name>/ : project, editor state, character,
 // packaged stage layers and a manifest. Returns the export folder.
 bool export_package(QString* out_folder);
 void close();

 // Undoable edit. change() returns false to reject; nothing is recorded then.
 bool apply(const QString& label,const std::function<bool()>& change);
 QUndoStack* undo_stack(){return &undo_;}

 sim_make::HybridProjectSession& session(){return session_;}
 const sim_make::HybridProjectSession& session()const{return session_;}
 character::CharacterModel& character(){return character_;}
 const character::CharacterModel& character()const{return character_;}
 QJsonObject& state(){return state_;}
 const QJsonObject& state()const{return state_;}
 Framework framework()const;
 std::vector<MotionKey> motion_keys()const;
 void set_motion_keys(const std::vector<MotionKey>& keys);

 // Text form of the Core project, for the code panel.
 QString project_text()const;
 bool apply_project_text(const QString& text);

 // Copies a file into <project>/Assets/<kind>/ and registers it in the catalog.
 bool import_asset(const QString& file,sim_make::AssetKind kind,std::uint64_t* id_out=nullptr);
 std::uint64_t next_asset_id()const;
 // Copies parts of another project into this one (Clone input and Clone Mode).
 bool clone_from(const QString& source_file,bool stage,bool character,bool timeline,bool assets,bool blueprints=true);
 QString absolute_asset_path(const sim_make::AssetRecord& record)const;

 // Replaces the project content with a backup or autosave copy (undoable).
 bool restore_backup(const QString& file);
 // Project file, its Core backups (.bak1..3) and autosave that exist on disk.
 QStringList recovery_files()const;

 // Whole-document snapshot used by undo/redo.
 QByteArray snapshot()const;
 bool restore(const QByteArray& data);

Q_SIGNALS:
 // Before the project is saved, exported or closed: write anything that is
 // still waiting to be written to the project folder.
 void flush_requested();
 void changed();
 void opened();
 void closed();
 void message(const QString& text);
 void render_status(const QString& text);   // native viewport state, for the shell

private:
 void touch();
 QString editor_state_path(const QString& project_file)const;
 bool write_editor_state(const QString& project_file);
 bool read_editor_state(const QString& project_file);
 QJsonObject state_with_character()const;
 bool load_state(const QJsonObject& object);
 bool fail(const QString& text){error_=text;Q_EMIT message(text);return false;}

 sim_make::HybridProjectSession session_;
 character::CharacterModel character_;
 QJsonObject state_;
 QString path_;
 QString error_;
 QUndoStack undo_;
 bool dirty_=false;
 bool restoring_=false;
};

std::filesystem::path to_path(const QString& s);
QString from_path(const std::filesystem::path& p);
}
