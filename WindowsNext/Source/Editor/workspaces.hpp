#pragma once
#include "editor_document.hpp"
#include <QWidget>

namespace mtb::editor {

// Base for the ten studio workspaces. Workspaces are created the first time
// they are shown (lazy) and only refresh while visible; a hidden workspace
// is marked stale and refreshes when it is shown again.
class Workspace : public QWidget {
 Q_OBJECT
public:
 Workspace(EditorDocument* doc,Studio studio,QWidget* parent=nullptr);
 Studio studio()const{return studio_;}
 // Rebuild the widgets from the document.
 virtual void refresh()=0;
 // Universal Prompt Workspace routes text here. Return a short summary of
 // what was done, or an empty string if this workspace has no prompt action.
 virtual QString handle_prompt(const QString&){return {};}
 // Self-test hook: perform this workspace's main action headlessly.
 virtual bool self_test(QString& log){log+=QStringLiteral("%1: opened\n").arg(studio_name(studio_));return true;}
 void mark_stale(){stale_=true;}
protected:
 void showEvent(QShowEvent*)override;
 EditorDocument* doc_;
private:
 Studio studio_;
 bool stale_=true;
};

Workspace* create_workspace(Studio studio,EditorDocument* doc,QWidget* parent);
}
