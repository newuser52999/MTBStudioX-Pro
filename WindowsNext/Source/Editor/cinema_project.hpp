#pragma once
#include "cinema_scene.hpp"
#include <QString>
#include <vector>
namespace mtb::editor {
class EditorDocument;
namespace cinema {
// One undo action for the recipe, actor, video asset and all shot clips.
QString insert_take(EditorDocument& doc,const Recipe& recipe,const QByteArray& glb,
                    const QString& film={},quint64* model_id=nullptr);
QString import_movie(EditorDocument& doc,const QString& source);
// Outfit revision recorded in a character GLB (0 if none or unreadable).
int glb_outfit_revision(const QByteArray& glb);
// Studio character takes whose stored GLB carries a different outfit
// signature from the document's current outfit (see outfit_signature).
// Suit takes are skipped. Missing, truncated or corrupt files are listed in
// `missing` instead. Stored takes are never rewritten.
std::vector<quint64> takes_needing_render(const EditorDocument& doc,std::vector<quint64>* missing=nullptr);
}
}
