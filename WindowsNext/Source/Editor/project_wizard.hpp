#pragma once
#include "editor_document.hpp"
#include <QWidget>

class QButtonGroup;class QLineEdit;class QPlainTextEdit;class QComboBox;class QSpinBox;class QLabel;class QStackedWidget;

namespace mtb::editor {

// New-project page: name, location, framework, world, creation mode and
// input. Choices are remembered between runs (QSettings).
class ProjectWizard : public QWidget {
 Q_OBJECT
public:
 explicit ProjectWizard(QWidget* parent=nullptr);
 NewProjectSpec spec()const;
 void set_spec(const NewProjectSpec& spec);  // used by the self-test
 void reset_name();
Q_SIGNALS:
 void create_requested(const NewProjectSpec& spec);
 void cancelled();
private:
 void update_input_page();
 void remember()const;
 QString read_spec(NewProjectSpec& s)const;
 QLineEdit* name_;QLineEdit* folder_;
 QButtonGroup* framework_;QButtonGroup* mode_;QButtonGroup* input_;
 QComboBox* dimension_;QSpinBox* players_;
 QStackedWidget* input_page_;QPlainTextEdit* prompt_;QLineEdit* file_;QLabel* file_hint_;QLabel* summary_;
};
}
