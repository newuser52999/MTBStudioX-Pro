#pragma once
#include "character_session.hpp"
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
 bool skeleton=false,physics=true;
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
 bool self_test(QString& log);
protected:
 void showEvent(QShowEvent*) override;
 void hideEvent(QHideEvent*) override;
 bool eventFilter(QObject*,QEvent*) override;
private:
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
