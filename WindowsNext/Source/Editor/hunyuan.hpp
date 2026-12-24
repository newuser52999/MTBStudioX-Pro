#pragma once
#include <QString>
class QWidget;
namespace mtb::editor {
// Writes only inside the caller's private temporary directory.
bool preview_hunyuan(QWidget* parent,const QString& directory);
}
