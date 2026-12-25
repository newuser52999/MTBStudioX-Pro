#pragma once
// Lightweight viewports for the Qt editor. They paint with QPainter only when
// their data changes (no timers while idle), so the editor stays cheap.
// NativeViewport is the bridge to the native renderer: on Windows it hands
// its own HWND to Core's DX12 device and swap chain.
#include "../Core/character_model.hpp"
#include "../Core/model_surface.hpp"
#include "../Core/stage_checkpoint.hpp"
#include "../Core/stage_objects.hpp"
#include "../Core/stage_config.hpp"
#include <QMap>
#include <QImage>
#include <QVector3D>
#include <QWidget>
#include <memory>
#include <vector>

namespace mtb::editor {
struct GlbMesh;

class CharacterView : public QWidget {
 Q_OBJECT
public:
 explicit CharacterView(QWidget* parent=nullptr);
 void set_model(const character::CharacterModel& model){model_=model;update();}
 QSize sizeHint()const override{return {360,520};}
protected:
 void paintEvent(QPaintEvent*)override;
private:
 character::CharacterModel model_;
};

// Depth-tested DX12 GLB preview with a QPainter fallback. Drag to
// orbit, wheel to zoom, double-click to reset. Painted only on change.
class ModelView : public QWidget {
 Q_OBJECT
public:
 explicit ModelView(QWidget* parent=nullptr);
 ~ModelView()override;
 QString backend()const{return backend_;}
 std::size_t preview_vertices()const{return vertices_.size();}
 std::size_t preview_triangles()const{return indices_.size()/3;}
 unsigned rendered_frames()const{return frames_;}
 bool load_environment(const QString& path);
 bool set_skin_target(unsigned material);
 void set_mesh(const GlbMesh* mesh,const QString& caption);
 void clear(const QString& message);
 int drawn_triangles()const{return drawn_;}
 QSize sizeHint()const override{return {360,520};}
protected:
 void paintEvent(QPaintEvent*)override;
 void mousePressEvent(QMouseEvent*)override;
 void mouseMoveEvent(QMouseEvent*)override;
 void mouseDoubleClickEvent(QMouseEvent*)override;
 void mouseReleaseEvent(QMouseEvent*)override;
 void wheelEvent(QWheelEvent*)override;
 void keyPressEvent(QKeyEvent*)override;
private:
 struct NativeModel;
 std::unique_ptr<NativeModel> native_model_;
 QString backend_;
 bool shadow_=true,light_right_=false;
 bool ao_=true,skin_=false,antialias_=true,interacting_=false,profile_=false;
 bool contacts_=true,diffusion_=true,dof_=false;
 int focusSteps_=-2;
 float fStop_=1.4f,scatterMm_=4.f;
 unsigned frames_=0;
 float exposure_=0,environmentYaw_=0;
 QString environmentName_;
 QMap<unsigned,QString> materialNames_;
 unsigned skinMaterial_=0;
 bool adjust(int key);
 void lighting_menu(const QPoint& global);
 float floor_=0;
 void overlay(QPainter& painter);
 std::vector<model::Texture> textures_;
 std::vector<model::Vertex> vertices_;  // shared within a material range
 std::vector<unsigned> indices_;
 std::size_t sampleStep_=1;
 QString caption_,message_;
 float yaw_=30,pitch_=15,distance_=2.6f;
 QPointF last_,pan_;
 bool metallic_=false;
 int drawn_=0;
};

// Skeleton view: bones as lines, joints as dots. Drag to turn, click a joint
// to select its bone.
class RigView : public QWidget {
 Q_OBJECT
public:
 explicit RigView(QWidget* parent=nullptr);
 void set_rig(const std::vector<QVector3D>& joints,const std::vector<int>& parents,const QStringList& names,int selected);
 QSize sizeHint()const override{return {360,520};}
Q_SIGNALS:
 void bone_clicked(int index);
protected:
 void paintEvent(QPaintEvent*)override;
 void mousePressEvent(QMouseEvent*)override;
 void mouseMoveEvent(QMouseEvent*)override;
 void mouseReleaseEvent(QMouseEvent*)override;
private:
 QPointF project(const QVector3D& p)const;
 std::vector<QVector3D> joints_;std::vector<int> parents_;QStringList names_;
 int selected_=-1;float yaw_=20;QPointF press_,last_;bool dragged_=false;
};

class StageView : public QWidget {
 Q_OBJECT
public:
 explicit StageView(QWidget* parent=nullptr);
 void set_stage(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,const stage::StageConfig& config);
 void set_selected(std::uint64_t object,std::uint64_t point=0){selected_=object;selected_point_=point;update();}
 // Where a stage position is drawn in this view.
 QPointF to_view(double x,double y)const{return view_transform().map(QPointF(x,y));}
 QSize sizeHint()const override{return {640,320};}
Q_SIGNALS:
 void object_clicked(std::uint64_t id);
 void point_clicked(std::uint64_t id);
 // A start point was dragged and let go; x, y is the middle of the player.
 void point_dropped(std::uint64_t id,double x,double y);
 // An object was dragged, or resized by its corner, and let go: its new
 // top-left corner and size in stage units, in whole numbers.
 void object_placed(std::uint64_t id,double x,double y,double width,double height);
 // A lift's end was dragged and let go: the lift's top-left at that end.
 void lift_end_placed(std::uint64_t id,double x,double y);
 // A door's key was dragged onto a pickup and let go.
 void door_key_dropped(std::uint64_t door,std::uint64_t key);
protected:
 void paintEvent(QPaintEvent*)override;
 void mousePressEvent(QMouseEvent*)override;
 void mouseMoveEvent(QMouseEvent*)override;
 void mouseReleaseEvent(QMouseEvent*)override;
private:
 QRectF world_bounds()const;
 QTransform view_transform()const;
 stage::InteractiveStage objects_;
 std::vector<stage::CheckpointState> points_;
 int layer_count_=0;
 std::uint64_t selected_=0,selected_point_=0;
 std::uint64_t held_=0;bool dragging_=false;   // the start point under the mouse button
 QPointF press_,grab_,middle_;                 // press in pixels; the rest in stage units
 stage::StageCheckpointSystem checkpoints_;    // to judge a drop as the editor will
 std::uint64_t held_object_=0;bool resizing_=false;
 QRectF object_from_,object_to_;               // stage units: before and where it would go
 QRectF handle(const QRectF& on_screen)const{return {on_screen.right()-5,on_screen.bottom()-5,10,10};}
 bool lift_end_=false,key_=false;              // what of the held object is dragged
 QPointF key_to_;                              // stage units: where the key is held
 // The round grip at the middle of a lift's far end, and the key above a door, on screen.
 QRectF end_grip(const stage::InteractiveObject& lift,const QTransform& t)const;
 QRectF key_grip(const stage::InteractiveObject& door,const QTransform& t)const;
};

struct TimelineItem { std::uint64_t id=0; int track=0; double start=0,duration=0; QString label; QColor color; };
class TimelineView : public QWidget {
 Q_OBJECT
public:
 explicit TimelineView(QWidget* parent=nullptr);
 void set_tracks(const QStringList& tracks,const std::vector<TimelineItem>& items,double length);
 void set_playhead(double t){playhead_=t;update();}
 double playhead()const{return playhead_;}
 void set_selected(std::uint64_t id){selected_=id;update();}
 std::uint64_t selected()const{return selected_;}
 QSize sizeHint()const override{return {640,200};}
 QString unit=QStringLiteral("s");
Q_SIGNALS:
 void item_selected(std::uint64_t id);
 void item_moved(std::uint64_t id,double new_start);
 void playhead_moved(double t);
protected:
 void paintEvent(QPaintEvent*)override;
 void mousePressEvent(QMouseEvent*)override;
 void mouseMoveEvent(QMouseEvent*)override;
 void mouseReleaseEvent(QMouseEvent*)override;
private:
 double to_time(double x)const;
 double to_x(double t)const;
 QRectF item_rect(const TimelineItem& item)const;
 QStringList tracks_;
 std::vector<TimelineItem> items_;
 double length_=10,playhead_=0;
 std::uint64_t selected_=0,dragging_=0;
 double drag_offset_=0,drag_start_=0;
 bool scrubbing_=false;
 static constexpr int header_=110,row_=28,ruler_=22;
};

class TexturePreview : public QWidget {
 Q_OBJECT
public:
 explicit TexturePreview(QWidget* parent=nullptr);
 void set_image(const QImage& image){image_=image;update();}
 void set_tiling(int tiles){tiles_=tiles<1?1:tiles;update();}
 void set_zoom(double zoom){zoom_=zoom;update();}
 QSize sizeHint()const override{return {480,480};}
protected:
 void paintEvent(QPaintEvent*)override;
private:
 QImage image_;
 int tiles_=1;
 double zoom_=1;
};

// Native rendering bridge. On Windows with a working DX12 device this widget
// is a native child window whose HWND is the swap-chain target; otherwise it
// paints a QPainter fallback of the stage layers so the editor still works.
class NativeViewport : public QWidget {
 Q_OBJECT
public:
 explicit NativeViewport(QWidget* parent=nullptr);
 ~NativeViewport()override;
 bool native_active()const;
 QString status()const{return status_;}
 void set_clear_color(const QColor& c){clear_=c;update();}
 // Stage to draw: background layers at the project camera, objects on top.
 void set_stage(const stage::InteractiveStage& objects,const stage::StageConfig& config);
 // Self-test hook: draws one frame now; true if the native path presented it.
 bool render_native_frame();
 int native_textures()const;
 bool start_native();
 void stop_native();
 QPaintEngine* paintEngine()const override;
 QSize sizeHint()const override{return {640,360};}
Q_SIGNALS:
 void status_changed(const QString& status);
protected:
 void paintEvent(QPaintEvent*)override;
 void resizeEvent(QResizeEvent*)override;
private:
 struct Native;
 std::unique_ptr<Native> native_;
 QColor clear_{24,28,36};
 QStringList layers_;
 stage::StageConfig config_{};
 std::vector<stage::InteractiveObject> objects_;
 QString status_;
};

}
