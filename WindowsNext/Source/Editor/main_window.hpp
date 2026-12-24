#pragma once
#include "editor_document.hpp"
#include <QElapsedTimer>
#include <QMainWindow>
#include <QTimer>
#include <array>
#include <vector>

class QAction;class QShortcut;class QButtonGroup;class QStackedWidget;class QDockWidget;class QListWidget;class QPlainTextEdit;class QPushButton;
class QTreeWidget;class QLineEdit;class QComboBox;class QLabel;class QCheckBox;class QToolBar;class QToolButton;class QTableWidget;

namespace mtb::editor {
class ProjectWizard;class Workspace;class Pill;class SystemPanel;

// Studio groups on the top menu row. Each opens one of the ten workspaces
// (second row) or a shared panel; the workspaces keep their required order.
struct StudioGroup { const char* name; char16_t icon; std::vector<int> workspaces; int panel; };

class MainWindow : public QMainWindow {
 Q_OBJECT
public:
 explicit MainWindow(QWidget* parent=nullptr);
 EditorDocument* document(){return &doc_;}
 bool open_project(const QString& file);
 // First run opens maximised like other Windows programs; later runs restore
 // the saved size, position, maximised or full-screen state.
 void show_initial();
 // Headless end-to-end check used by CI: wizard -> project -> every
 // workspace -> shell panels -> save -> reopen -> export -> clone.
 int run_self_test(const QString& folder);
protected:
 void closeEvent(QCloseEvent*)override;
 void changeEvent(QEvent*)override;
 void resizeEvent(QResizeEvent*)override;
 void showEvent(QShowEvent*)override;
private:
 enum Page { HomePage, WizardPage, StudioPage };
 void build_header();
 void build_rows();
 void build_menus();
 void build_home();
 void build_studio();
 void build_docks();
 void build_status();
 void show_page(Page page);
 void select_studio(int index);
 void select_group(int group);
 void mark_group(int group);
 Workspace* workspace(int index);
 bool maybe_save();
 void new_project();
 void open_dialog();
 void update_title();
 void update_status();
 void refresh_recent();
 void add_recent(const QString& file);
 void refresh_asset_dock();
 void refresh_explorer();
 void refresh_diagnostics();
 void refresh_backups();
 void refresh_saved_layouts();
 void load_code_panel();
 void run_prompt();
 void log(const QString& text);
 void save_layout();
 void restore_layout();
 void set_all_panels(bool visible);
 void repair_ui();
 void set_fullscreen(bool on);
 void sync_window_state(int requested=-1);
 // Narrow windows: rows switch to icon-only buttons (names stay as tooltips).
 void fit_header();
 void fit_rows();   // -1: read the window's real state
 std::vector<QDockWidget*> docks()const;
 std::vector<QToolBar*> rows()const;

 EditorDocument doc_;
 QStackedWidget* pages_=nullptr;
 QListWidget* recent_=nullptr;
 QPushButton* continue_=nullptr;
 ProjectWizard* wizard_=nullptr;
 // Shell: header, studio row, workspace row
 QToolBar* header_bar_=nullptr;QToolBar* studio_bar_=nullptr;QToolBar* workspace_bar_=nullptr;
 Pill* lsr_pill_=nullptr;Pill* physics_pill_=nullptr;Pill* engine_pill_=nullptr;Pill* version_pill_=nullptr;
 QLabel* project_label_=nullptr;
 QButtonGroup* group_buttons_=nullptr;
 QButtonGroup* studio_buttons_=nullptr;
 int current_group_=-1;
 QStackedWidget* studio_stack_=nullptr;
 std::array<Workspace*,studio_count> workspaces_{};
 // Docks
 QDockWidget* explorer_dock_=nullptr;QDockWidget* panels_dock_=nullptr;QDockWidget* asset_dock_=nullptr;
 QDockWidget* prompt_dock_=nullptr;QDockWidget* code_dock_=nullptr;QDockWidget* log_dock_=nullptr;
 QDockWidget* diagnostics_dock_=nullptr;QDockWidget* backups_dock_=nullptr;
 QDockWidget* system_dock_=nullptr;SystemPanel* system_panel_=nullptr;QLabel* hardware_label_=nullptr;
 void filter_explorer();
 QLineEdit* explorer_filter_=nullptr;
 QTreeWidget* explorer_=nullptr;
 QTreeWidget* asset_tree_=nullptr;QLineEdit* asset_filter_=nullptr;
 QComboBox* prompt_target_=nullptr;QPlainTextEdit* prompt_=nullptr;QListWidget* prompt_history_=nullptr;
 QPlainTextEdit* code_=nullptr;QPlainTextEdit* log_=nullptr;
 QListWidget* diagnostics_=nullptr;QTableWidget* backups_=nullptr;
 QComboBox* saved_layouts_=nullptr;
 // Status bar
 QLabel* st_project_=nullptr;QLabel* st_engine_=nullptr;QLabel* st_physics_=nullptr;QLabel* st_render_=nullptr;
 QLabel* st_local_=nullptr;QLabel* st_size_=nullptr;QLabel* st_free_=nullptr;
 QString render_status_;
 QAction* fullscreen_action_=nullptr;
 QShortcut* escape_=nullptr;
 QWidget* window_buttons_=nullptr;
 bool fullscreen_requested_=false;   // header min / restore / close, shown in full screen
 QTimer autosave_;
 QByteArray default_state_;
 QByteArray studio_state_;  // dock layout while a studio page is shown
 bool layout_sized_=false;
 bool self_test_=false;
 QElapsedTimer startup_clock_;
 qint64 startup_ms_=-1;
};
}
