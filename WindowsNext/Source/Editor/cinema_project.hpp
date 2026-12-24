#pragma once
#include "cinema_scene.hpp"
#include <QString>
namespace mtb::editor {
class EditorDocument;
namespace cinema {
// One undo action for the recipe, actor, video asset and all shot clips.
QString insert_take(EditorDocument& doc,const Recipe& recipe,const QByteArray& glb,
                    const QString& film={},quint64* model_id=nullptr);
QString import_movie(EditorDocument& doc,const QString& source);
}
}
