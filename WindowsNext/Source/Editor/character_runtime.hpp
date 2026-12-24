#pragma once
#include "character_gpu.hpp"
#include <QElapsedTimer>
#include <QSet>
#include <QTimer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;

namespace mtb::editor {
class CharacterCanvas final : public QWidget {
public:
 explicit CharacterCanvas(const CharacterSession& session,QWidget* parent);
 void home();
 double yaw() const {return yaw_;}
 CharacterGpu gpu;
 SecondaryMotion motion;
 bool computed=false;
 bool pbr=true,shadows=true,rendered_pbr=false;
 int sun_degrees=-38;
 LiveMesh mesh;
 LiveMesh::Frame posed;
 bool textures=true,skeleton=false,physics=true,show_mesh=false,drawn_mesh=false;
protected:
 void paintEvent(QPaintEvent*) override;
 void mousePressEvent(QMouseEvent*) override;
 void mouseMoveEvent(QMouseEvent*) override;
 void wheelEvent(QWheelEvent*) override;
private:
 const CharacterSession& sim_;
 QPointF drag_;
 double yaw_=0,pitch_=0,zoom_=1;
};

class CharacterRuntime final : public QWidget {
public:
 explicit CharacterRuntime(QWidget* parent=nullptr);
 void configure(const character::CharacterModel&);
 void set_mesh(std::shared_ptr<const GlbMesh> mesh,const QString& caption={});
 bool mesh_visible()const;
 bool self_test(QString& log);
protected:
 void showEvent(QShowEvent*) override;
 void hideEvent(QHideEvent*) override;
 bool eventFilter(QObject*,QEvent*) override;
private:
 void bind_mesh();
 std::shared_ptr<const GlbMesh> mesh_;
 QString caption_;
 QCheckBox* surface_;
 bool sync_mesh();
 LiveMesh::Playback playback_;
 double clip_offset_=0;
 QWidget* lighting_;
 QCheckBox *pbr_,*shadows_,*motion_;
 QSlider* sun_;
 QWidget *clip_row_,*morph_row_;
 QComboBox *clip_,*morph_;
 QSlider *clip_seek_,*weight_;
 QCheckBox *texture_,*automatic_;
 QLabel *clip_time_,*weight_text_;
 void set_playing(bool);
 void reset();
 void sync();
 void advance();
 void clear_input();
 void action(int key);
 CharacterSession sim_;
 CharacterCanvas* canvas_;
 QComboBox *scene_,*speed_;
 QSlider* timeline_;
 QPushButton *play_,*impact_,*recover_;
 QCheckBox *skeleton_,*physics_;
 QLabel *hint_,*clock_;
 QTimer timer_;
 QElapsedTimer elapsed_;
 double accumulator_=0;
 bool playing_=true;
 QSet<int> held_;
 CharacterSession::Input input_;
 QString error_;
};
}
