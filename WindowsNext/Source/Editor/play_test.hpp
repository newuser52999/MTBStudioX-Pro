#pragma once
// Stage Studio play test: plays the project's own stage with Core's
// stage::StagePlay, whose player moves through the MTBX PhysicsBridge
// (basic provider). Drawn with QPainter; nothing here simulates physics.
#include "../Core/stage_play.hpp"
#include <QElapsedTimer>
#include <QImage>
#include <QTimer>
#include <QWidget>

namespace mtb::editor {

class PlayTestView : public QWidget {
 Q_OBJECT
public:
 explicit PlayTestView(QWidget* parent=nullptr);
 // Checks the stage the way the native app does, then starts it. On failure
 // returns false and `why` says what to fix. A stage without a start point
 // is still played: StagePlay stands the player on the leftmost ground.
 bool start(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,QString& why);
 void stop();
 bool running()const{return timer_.isActive();}
 // Deterministic stepping for the self-test (fixed 60 Hz inside StagePlay).
 bool advance(double seconds,const stage::PlayInput& input);
 const stage::StagePlay& game()const{return game_;}
 bool restart();
 // Player sheet: 7 x 3 cells of 256 px (see player_sprite.hpp). A null
 // image restores the built-in Explorer.
 void set_player(const QImage& sheet);
 bool custom_player()const{return custom_;}
 const QImage& player_sheet()const{return ember_;}
Q_SIGNALS:
 void stop_requested();
 void status_changed(const QString& text);
protected:
 void paintEvent(QPaintEvent*)override;
 void keyPressEvent(QKeyEvent*)override;
 void keyReleaseEvent(QKeyEvent*)override;
 void focusOutEvent(QFocusEvent*)override;
private:
 void tick();
 void key(int code,bool down);
 stage::StagePlay game_;
 stage::PlayInput input_;
 bool left_=false,right_=false;
 QTimer timer_;
 QElapsedTimer clock_;
 bool showFace_=false,custom_=false;
 QImage ember_{":/editor/ember.png"},basin_{":/editor/basin.jpg"};
 double camera_x_=0,stride_=0;
 unsigned failures_=0;
};

}
