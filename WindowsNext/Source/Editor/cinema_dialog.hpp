#pragma once
#include <QString>
class QWidget;
namespace mtb::editor {
class EditorDocument;
namespace cinema {
quint64 edit(EditorDocument& doc,QWidget* parent);
bool smoke(QString& report);
int test(const QString& output,bool full_hd);
}
}
