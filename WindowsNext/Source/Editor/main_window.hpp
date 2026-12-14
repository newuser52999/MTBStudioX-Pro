#pragma once
#include "editor_document.hpp"
#include <QMainWindow>
#include <QElapsedTimer>
#include <QTimer>
#include <array>

class QButtonGroup;class QStackedWidget;class QDockWidget;class QListWidget;class QPlainTextEdit;
class QTreeWidget;class QLineEdit;class QComboBox;class QLabel;class QCheckBox;class QToolBar;

namespace mtb::editor {
class ProjectWizard;class Workspace;

class MainWindow : public QMainWindow {
 Q_OBJECT
public:
 explicit MainWindow(QWidget* parent=nullptr);
 EditorDocument* document(){return &doc_;}
 bool open_project(const QString& file);
 // Headless end-to-end check used by CI: wizard -> project -> every
 // workspace -> save -> reopen -> export -> clone. Returns the exit code.
 int run_self_test(const QString& folder);
protected:
 void closeEvent(QCloseEvent*)override;
 void showEvent(QShowEvent*)override;
private:
 enum Page { HomePage, WizardPage, StudioPage };
 void build_menus();
 void build_home();
 void build_studio();
 void build_docks();
 void show_page(Page page);
 void select_studio(int index);
 Workspace* workspace(int index);
 bool maybe_save();
 void new_project();
 void open_dialog();
 void update_title();
 void refresh_recent();
 void add_recent(const QString& file);
 void refresh_asset_dock();
 void load_code_panel();
 void run_prompt();
 void log(const QString& text);
 void save_layout();
 void restore_layout();

 EditorDocument doc_;
 QStackedWidget* pages_=nullptr;
 QListWidget* recent_=nullptr;
 ProjectWizard* wizard_=nullptr;
 QButtonGroup* studio_buttons_=nullptr;
 QStackedWidget* studio_stack_=nullptr;
 QLabel* project_label_=nullptr;
 std::array<Workspace*,studio_count> workspaces_{};
 QDockWidget* asset_dock_=nullptr;QDockWidget* prompt_dock_=nullptr;QDockWidget* code_dock_=nullptr;QDockWidget* log_dock_=nullptr;
 QTreeWidget* asset_tree_=nullptr;QLineEdit* asset_filter_=nullptr;
 QComboBox* prompt_target_=nullptr;QPlainTextEdit* prompt_=nullptr;QListWidget* prompt_history_=nullptr;
 QPlainTextEdit* code_=nullptr;QPlainTextEdit* log_=nullptr;
 QToolBar* panels_bar_=nullptr;
 QTimer autosave_;
 QByteArray default_state_;
 QByteArray studio_state_;  // dock layout while a studio page is shown
 bool layout_sized_=false;
 bool self_test_=false;
 QElapsedTimer startup_clock_;
 qint64 startup_ms_=-1;
};
}
