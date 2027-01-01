#pragma once
// Fight view: a local 2D fighting game in the editor and in standalone play
// (--play-fight). Screens: title -> fighter select -> arena select -> bout
// (best of three, round timer, reactions) -> results, with a pause menu.
// Steps with fighting_bout (fighting_match_step underneath, shared with the
// AppShell preview) in fixed 10 ms steps; every bout is a version 3 replay.
// Input: remappable keyboard per player, plus a controller state per player
// fed by the host (Core SdlGamepads where the build has SDL3).
#include "../Core/fighting_replay.hpp"
#include <QElapsedTimer>
#include <QImage>
#include <QJsonObject>
#include <QTimer>
#include <QWidget>
#include <set>
#include <vector>

namespace mtb::editor {
struct FighterEntry { QString id,name; QImage sheet; }; // sheet: 7 x 3 cells of 256 px; null = Explorer
struct ArenaEntry { QString id,name; QColor sky,horizon,ridge,floor; };

class FightView : public QWidget {
 Q_OBJECT
public:
 enum class Screen { Title, Controls, Select, Arena, Bout, Paused, Results };
 enum Action { Left, Right, Up, Down, Attack, Guard, ActionCount };
 explicit FightView(QWidget* parent=nullptr);
 void set_roster(const std::vector<FighterEntry>& fighters);
 const std::vector<FighterEntry>& roster()const{return roster_;}
 static const std::vector<ArenaEntry>& arenas();
 // Saved with the project ("fight" in the editor state).
 QJsonObject settings()const;
 void apply_settings(const QJsonObject& o);
 void set_cpu(int level); // -1: player 2 is human; 0..3 CPU strength
 int cpu()const{return versus_?-1:cpuLevel_;}
 bool versus()const{return versus_;}
 void set_seed(std::uint64_t seed){seed_=seed;}
 // Opens the title screen and starts the real-time clock.
 void open();
 void stop();                 // pause the clock (tests step by hand)
 void leave();                // back to the title, clock stopped
 bool running()const{return timer_.isActive();}
 Screen screen()const{return screen_;}
 // Deterministic stepping for tests and the clock: one fixed step.
 bool advance();
 void set_pad(unsigned player,const input::GamepadState& pad); // host controller state
 input::GamepadState resolved(unsigned player)const;          // keyboard + controller after remapping
 int key_for(unsigned player,Action a)const{return player>=1&&player<=2&&a>=0&&a<ActionCount?keys_[player-1][a]:0;}
 bool finished()const{return screen_==Screen::Results;}
 unsigned winner()const{return bout_.bout_winner;}
 fighting::BoutState& bout(){return bout_;}
 const fighting::Replay& replay()const{return replay_;}
 QString name(unsigned player)const;
 QString arena_id()const{return arenas()[std::size_t(arena_)].id;}
 QString fighter_id(unsigned player)const;
 void set_overlay(bool on){overlay_=on;update();}
 // Playback of a recorded bout (movie export): picks fighters and arena by ID,
 // then steps with the recorded pads only. Nothing is recorded.
 bool load_replay(const fighting::Replay& r);
 bool playback_step();                  // false at the end of the recording
 std::size_t playback_position()const{return playback_;}
 void set_caption(const QString& text){caption_=text;}
Q_SIGNALS:
 void status_changed(const QString& text);
 void stop_requested();
 void bout_finished();
 void settings_changed();
protected:
 void paintEvent(QPaintEvent*)override;
 void keyPressEvent(QKeyEvent*)override;
 void keyReleaseEvent(QKeyEvent*)override;
 void focusOutEvent(QFocusEvent*)override;
private:
 void tick();
 void start_bout();
 void menu_key(int key);
 void draw_arena(QPainter& p);
 void draw_fighters(QPainter& p);
 void draw_hud(QPainter& p);
 void draw_menu(QPainter& p,const QString& title,const QStringList& items,int current,const QString& hint);
 QString round_banner()const;
 fighting::BoutState bout_;
 fighting::MatchConfig config_;
 fighting::BoutRules rules_;
 fighting::Replay replay_;
 QTimer timer_;QElapsedTimer clock_;double pending_=0;qint64 lastNs_=0;
 std::set<int> held_;
 std::array<input::GamepadState,2> pads_{};
 std::vector<FighterEntry> roster_;
 std::array<int,2> pick_{{0,0}};
 int arena_=0,menu_=0,selecting_=0,cpuLevel_=2,remapping_=-1;
 std::uint64_t seed_=1;
 std::array<std::array<int,ActionCount>,2> keys_{};
 std::array<std::array<std::uint32_t,ActionCount>,2> padButtons_{};
 Screen screen_=Screen::Title;
 fighting::Replay source_;std::size_t playback_=0;bool playing_back_=false;QString caption_;
 bool overlay_=false,versus_=false;
};
// Standalone play (fight_standalone.cpp): --play-fight and --play-fight-check.
int play_fight(const QString& project);
int play_fight_check(const QString& project,const QString& folder);
int fight_movie_check(const QString& project,const QString& folder); // works on the project in place: pass a copy
int fight_bench(const QString& project,const QString& folder,const QString& size);
}
