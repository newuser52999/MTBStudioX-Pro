#pragma once
#include <QByteArray>
#include <QString>
class QWidget;
namespace mtb::editor {
enum class LocalMesh { Hunyuan, Trellis };
// Returns the exact bytes reviewed by the user. Failure or cancellation clears them.
bool preview_local_mesh(QWidget* parent,const QString& output,LocalMesh provider,QByteArray& approvedBytes);
}
