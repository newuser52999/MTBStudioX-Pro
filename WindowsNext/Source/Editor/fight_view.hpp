#pragma once
// Fight view: a local 2D match in the editor, stepped by the same
// fighting_match_step function the AppShell preview uses (fixed 10 ms steps).
// Player 1: A/D walk, W up, S down, F attack, G guard. Player 2: arrow keys,
// K attack, L guard, or the CPU opponent. Enter starts a round, R is a
// rematch. Every step is recorded into a fighting_replay.
#include "../Core/fighting_replay.hpp"
#include <QElapsedTimer>
#include <QImage>
#include <QTimer>
#include <QWidget>
#include <set>

namespace mtb::editor {
class FightView : public QWidget {
 Q_OBJECT
public:
 explicit FightView(QWidget* parent=nullptr);
 // Sheets are 7 x 3 cells of 256 px; null means the built-in Explorer.
 void set_fighters(const QImage& one,const QString& name1,const QImage& two,const QString& name2);
 void set_cpu(int level); // -1 = player 2 is human, 0..3 CPU strength
 int cpu()const{return cpuLevel_;}
 void set_seed(std::uint64_t seed){seed_=seed;}
 bool start_round();       // also the rematch
 void stop();
 void leave(); // back to "Press Enter" (leaving the fight view)
 bool running()const{return timer_.isActive();}
 bool round_over()const;
 unsigned winner()const;   // 0 while fighting
 // Deterministic stepping for tests: one fixed step with these P1 buttons/axis.
 bool advance(const input::GamepadState& one,const input::GamepadState* two=nullptr);
 input::GamepadState keyboard(unsigned player)const;
 fighting::MatchState& match(){return match_;}
 const fighting::Replay& replay()const{return replay_;}
 void set_overlay(bool on){overlay_=on;update();}
 QString name(unsigned player)const{return player>=1&&player<=2?names_[player-1]:QString();}
Q_SIGNALS:
 void status_changed(const QString& text);
 void stop_requested();
protected:
 void paintEvent(QPaintEvent*)override;
 void keyPressEvent(QKeyEvent*)override;
 void keyReleaseEvent(QKeyEvent*)override;
 void focusOutEvent(QFocusEvent*)override;
private:
 void tick();
 fighting::MatchState match_;
 fighting::Replay replay_;
 QTimer timer_;QElapsedTimer clock_;double pending_=0;qint64 lastNs_=0;
 std::set<int> held_;
 QImage sheets_[2];QString names_[2];
 int cpuLevel_=2;std::uint64_t seed_=1;
 bool started_=false,overlay_=false;
};
}
