#pragma once
// Blueprint Studio (Stage 1): graph canvas, node palette and run/debug
// controls over Core blueprint_executor.hpp, with the node library the native
// runtime uses (AppShell/blueprint_node_library.hpp). Graphs are saved in the
// project's Blueprints folder with Core's graph serialization; node values and
// canvas positions live in side files (see blueprint_files.hpp) because the
// Core GraphDocument has no node properties yet.
#include "workspaces.hpp"
#include "../Core/blueprint_executor.hpp"
#include "../Core/blueprint_profiler_heat.hpp"
#include "../AppShell/blueprint_node_library.hpp"
#include "../Core/blueprint_edit_history.hpp"
#include "../Core/blueprint_clipboard.hpp"
#include "../Core/blueprint_node_search.hpp"
#include "../Core/blueprint_selection.hpp"
#include "../Core/blueprint_pin_watch.hpp"
#include <QPointF>
#include <QWidget>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace mtb::editor {

struct BlueprintLayout {
 std::map<blueprint::NodeId,QPointF> positions;
 std::map<blueprint::NodeId,qint64> values;      // Integer node constants
 std::set<blueprint::NodeId> breakpoints;
};

// The part of the layout that undo and redo restore. Breakpoints are debug
// settings, not edits, so they stay as they are (and are dropped only for
// nodes an undo removes).
struct BlueprintLayoutEdit {
 std::map<blueprint::NodeId,QPointF> positions;
 std::map<blueprint::NodeId,qint64> values;
 bool operator==(const BlueprintLayoutEdit& o)const{return positions==o.positions&&values==o.values;}
};

// Node types offered by the editor palette: the library shared with the runtime.
namespace bp_types = app::blueprint_nodes;

class BlueprintCanvas : public QWidget {
 Q_OBJECT
public:
 BlueprintCanvas(blueprint::GraphDocument& doc,BlueprintLayout& layout,QWidget* parent=nullptr);
 blueprint::NodeId add_node(std::uint32_t type,QPointF at);
 bool connect_pins(blueprint::NodeId from,blueprint::PinId out,blueprint::NodeId to,blueprint::PinId in);
 void remove_node(blueprint::NodeId id);
 // Chooses the node alone and duplicates it (Ctrl+D); the new node's id, or 0.
 blueprint::NodeId duplicate_node(blueprint::NodeId id);
 void set_run_marks(blueprint::NodeId paused,blueprint::NodeId failed);
 // Profiler heat per node (0..1); empty hides the heat map.
 void set_heat(const std::vector<blueprint::NodeHeat>& heat);
 const std::map<blueprint::NodeId,float>& heat()const{return heat_;}
 QPointF view_centre()const;
 // Canvas pixel of a world point (self-test drives the mouse with it).
 QPointF world_to_screen(QPointF world)const{return to_screen(world);}
 // Zoom and pan so every node is visible (zoom never above 100%).
 void fit();
 // The primary chosen node (Find, menus); 0 when nothing is chosen.
 blueprint::NodeId selected()const{return sel_.primary();}
 // Every chosen node (Core blueprint_selection.hpp): Ctrl+click adds or
 // removes one, Shift+drag on empty canvas boxes nodes (Ctrl+Shift adds),
 // Ctrl+A chooses all, Esc clears. A drag moves them all, Delete removes them
 // all, copy and duplicate take them all; each is one undo step.
 const blueprint::NodeSelection& selection()const{return sel_;}
 // Select a node of the graph (0 or an unknown id clears the selection).
 void select(blueprint::NodeId id);
 void select_nodes(const std::vector<blueprint::NodeId>& ids,bool additive=false);
 void select_all();
 // Deletes the chosen nodes and their wires as one undo step.
 std::size_t remove_selected();
 // Moves the chosen nodes by a world offset as one undo step (as a drag does).
 bool move_selected(QPointF by);
 // Pan (zoom kept) so the node's middle is at the middle of the canvas, as
 // Find does. Unknown ids do nothing.
 void centre_on(blueprint::NodeId id);
 // The node's middle is inside the visible canvas.
 bool node_visible(blueprint::NodeId id)const;
 // After undo or redo replaced the graph: drop a selection, run mark or drag
 // that names a node no longer there.
 void forget_missing();
 // Copy and paste (Core blueprint_clipboard.hpp). The clipboard belongs to the
 // editor, so a node can be pasted into another graph of the project. Values
 // come along; breakpoints do not. A paste is one undo step and selects the
 // first pasted node. Paste with no point lands 32 units right and down from
 // the copy, and further each time; with a point the copy's top-left goes there.
 bool copy_selected();
 bool has_clipboard()const{return !clipboard_.fragment.empty();}
 std::vector<blueprint::NodeId> paste(std::optional<QPointF> at=std::nullopt);
 std::vector<blueprint::NodeId> duplicate_selected();
 // Nodes whose data outputs are all on the Watch tab (marked on the canvas;
 // the node menu offers "Stop watching" for them).
 void set_watched(std::set<blueprint::NodeId> nodes){watched_=std::move(nodes);update();}
 const std::set<blueprint::NodeId>& watched()const{return watched_;}
Q_SIGNALS:
 void watch_toggled(blueprint::NodeId node);    // node menu: Watch outputs / Stop watching
 void edit_started();                            // about to change graph or layout (undo "before")
 void edited();                                  // graph or layout changed
 void breakpoint_toggled(blueprint::NodeId node,bool on);
 void undo_requested();
 void redo_requested();
protected:
 bool event(QEvent*)override;
 void paintEvent(QPaintEvent*)override;
 void mousePressEvent(QMouseEvent*)override;
 void mouseMoveEvent(QMouseEvent*)override;
 void mouseReleaseEvent(QMouseEvent*)override;
 void wheelEvent(QWheelEvent*)override;
 void keyPressEvent(QKeyEvent*)override;
 void resizeEvent(QResizeEvent*)override;
 void contextMenuEvent(QContextMenuEvent*)override;
private:
 struct PinHit{blueprint::NodeId node=0;blueprint::PinId pin=0;bool output=false;};
 QRectF node_rect(const blueprint::GraphNode& n)const;     // world units
 QPointF pin_pos(const blueprint::GraphNode& n,blueprint::PinId pin)const;
 PinHit pin_at(QPointF world)const;
 blueprint::NodeId node_at(QPointF world)const;
 QPointF to_world(QPointF screen)const{return (screen-pan_)/zoom_;}
 QPointF to_screen(QPointF world)const{return world*zoom_+pan_;}
 blueprint::GraphDocument& doc_;
 BlueprintLayout& layout_;
 QPointF pan_{40,40};double zoom_=1.0;
 blueprint::NodeSelection sel_;
 blueprint::NodeId paused_=0,failed_=0;
 std::map<blueprint::NodeId,float> heat_;
 std::set<blueprint::NodeId> watched_;
 bool fit_pending_=false;
 enum class Drag{None,Node,Pan,Wire,Box} drag_=Drag::None;
 QPointF drag_last_;PinHit wire_from_;QPointF wire_end_;
 QPointF box_from_,box_to_;bool box_additive_=false;   // world units
 bool drag_moved_=false;
 struct Clipboard{
  blueprint::GraphFragment fragment;
  std::map<blueprint::NodeId,QPointF> positions;   // by the copied (old) ids
  std::map<blueprint::NodeId,qint64> values;
  int pastes=0;
 } clipboard_;
};

class BlueprintWorkspace;
Workspace* create_blueprint_workspace(EditorDocument* doc,QWidget* parent);

}
