#pragma once
// Stage Studio player from Character Studio: bakes the project's Studio
// character (with its outfit texture) into the same 7 x 3 sheet of 256-px
// cells that the built-in Explorer sprite uses, with the cinema renderer.
// Baking needs desktop OpenGL 3.3 and runs on the GUI thread when the user
// selects or refreshes the player, never during play.
#include "../Core/character_model.hpp"
#include <QImage>
#include <QJsonObject>
#include <QString>
#include "fight_view.hpp"
#include <vector>

namespace mtb::editor {
class EditorDocument;
namespace player {
constexpr int cell=256,columns=7,rows=3;
// Cell 0 idle; cells 1-20 one running stride (cells 9 and 19 double as the
// rising and falling poses, as in the Explorer sheet).
QImage bake_sheet(const character::CharacterModel& model,const QJsonObject& appearance,QString& error);
// Selection stored in the project state under "stagePlayer".
struct Selection {
 bool character=false;   // false: built-in Explorer
 QString name,signature,sheet,sha256;
 int revision=0;
};
Selection selection(const EditorDocument& doc);
// Bakes, stores Assets/Player/<name>-<signature>.png and records the
// selection as one undoable edit. Returns an error text on failure, with
// the document unchanged.
QString select_character(EditorDocument& doc);
QString select_explorer(EditorDocument& doc);
// Sheet to play with. Falls back to an empty image (Explorer) when the file
// is missing, unreadable or altered; `note` then says why. The selection
// itself is never changed here. `stale` is set when the outfit changed
// after baking.
QImage load_sheet(const EditorDocument& doc,QString& note,bool* stale=nullptr);
// Fighters for the fight view: the Character Studio fighter (when its sheet
// loads) and the built-in Explorer. IDs are replay-safe.
std::vector<FighterEntry> fight_roster(const EditorDocument& doc);
// Project fighters: Assets/Fighters/<id>/fighter.json ("MTB fighter 1": id,
// name, portrait, credit, body). Real folders and files only; portraits up to
// 16 MiB and 8192 px, loaded at most 1024 px tall.
std::vector<FighterEntry> project_fighters(const EditorDocument& doc,QStringList* problems=nullptr);
// Adds a fighter with a portrait image (copied into the project, never
// overwriting: a taken id gets -2, -3 ...). Returns an error or empty; `id`
// receives the id used.
QString add_fighter(const EditorDocument& doc,const QString& image,const QString& name,const QString& credit,QString& id);
}
}
