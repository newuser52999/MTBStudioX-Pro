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
#include <QPointF>
#include <QWidget>
#include <map>
#include <set>

namespace mtb::editor {

struct BlueprintLayout {
 std::map<blueprint::NodeId,QPointF> positions;
 std::map<blueprint::NodeId,qint64> values;      // Integer node constants
 std::set<blueprint::NodeId> breakpoints;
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
 // A copy of the node (type, value and data wires into it) beside the original.
 blueprint::NodeId duplicate_node(blueprint::NodeId id);
 void select(blueprint::NodeId id){selected_=id;update();}
 void set_run_marks(blueprint::NodeId paused,blueprint::NodeId failed);
 // Profiler heat per node (0..1); empty hides the heat map.
 void set_heat(const std::vector<blueprint::NodeHeat>& heat);
 const std::map<blueprint::NodeId,float>& heat()const{return heat_;}
 QPointF view_centre()const;
 // Zoom and pan so every node is visible (zoom never above 100%).
 void fit();
 blueprint::NodeId selected()const{return selected_;}
Q_SIGNALS:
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
 blueprint::NodeId selected_=0,paused_=0,failed_=0;
 std::map<blueprint::NodeId,float> heat_;
 bool fit_pending_=false;
 enum class Drag{None,Node,Pan,Wire} drag_=Drag::None;
 QPointF drag_last_;PinHit wire_from_;QPointF wire_end_;
};

class BlueprintWorkspace;
Workspace* create_blueprint_workspace(EditorDocument* doc,QWidget* parent);

}
