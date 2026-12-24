#pragma once
#include <QString>
class QWidget;
namespace mtb::editor {
enum class LocalMesh { Hunyuan, Trellis };
// Writes only inside the caller's private temporary directory.
bool preview_local_mesh(QWidget* parent,const QString& output,LocalMesh provider);
}
