#pragma once
#include <QString>
class QWidget;
namespace mtb::editor {
class EditorDocument;
namespace cinema {
struct RenderInfo;
quint64 edit(EditorDocument& doc,QWidget* parent,RenderInfo* report=nullptr);
bool smoke(QString& report);
int test(const QString& output,int quality,bool require_gpu=false);
int creator_test(const QString& output);
}
}
