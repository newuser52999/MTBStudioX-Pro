#pragma once
// Stage Studio play test: plays the project's own stage with Core's
// stage::StagePlay, whose player moves through the MTBX PhysicsBridge
// (basic provider). Drawn with QPainter; nothing here simulates physics.
#include "../Core/stage_play.hpp"
#include "../AppShell/blueprint_play.hpp"
#include <QElapsedTimer>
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
 bool start(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,QString& why,
            const std::filesystem::path& project_folder={},   // runs its Blueprints too
            const blueprint_native::MovieInfo& movie={});
 void stop();
 bool running()const{return timer_.isActive();}
 // Deterministic stepping for the self-test (fixed 60 Hz inside StagePlay).
 bool advance(double seconds,const stage::PlayInput& input);
 const stage::StagePlay& game()const{return game_;}
 const app::blueprint_runtime::ProjectBlueprints& blueprints()const{return blueprints_;}
 bool restart();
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
 app::blueprint_runtime::ProjectBlueprints blueprints_;
 app::blueprint_play::Driver driver_;
 stage::PlayInput input_;
 bool left_=false,right_=false;
 QTimer timer_;
 QElapsedTimer clock_;
 double camera_x_=0;
 unsigned failures_=0;
};

}
