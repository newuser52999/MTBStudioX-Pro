#pragma once
#include "character_style.hpp"
#include <QTabWidget>
#include <functional>
#include <vector>

class QFormLayout;
namespace mtb::editor {
class EditorDocument;
class CharacterView;
class CharacterPanel : public QTabWidget {
 using Model=character::CharacterModel;
 using Edit=std::function<void(Model&,QJsonObject&)>;
 using Setter=std::function<void(Model&,QJsonObject&,double)>;
 using Getter=std::function<double(const Model&,const QJsonObject&)>;
 EditorDocument& doc_;
 CharacterView& view_;
 std::vector<std::function<void(const Model&,const QJsonObject&)>> sync_;
 QFormLayout* section(const QString& name);
 void slider(QFormLayout*,QString,QString,Getter,Setter,bool metres=false);
 void choice(QFormLayout*,QString,character::Slot,const QStringList&,character::Material);
 void dye(QFormLayout*,style::Dye);
 void edit(const QString&,const Edit&);
public:
 CharacterPanel(EditorDocument&,CharacterView&);
 void refresh();
 bool smoke(QString& report);
};
}
