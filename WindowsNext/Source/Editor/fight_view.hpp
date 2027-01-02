#pragma once
#include <limits>
#include <map>
#include <optional>
#include "fight_arena.hpp"
// Fight view: a local 2D fighting game in the editor and in standalone play
// (--play-fight). Screens: title -> fighter select -> arena select -> bout
// (best of three, round timer, reactions) -> results, with a pause menu.
// Steps with fighting_bout (fighting_match_step underneath, shared with the
// AppShell preview) in fixed 10 ms steps; every bout is a version 3 replay.
// Input: remappable keyboard per player, plus a controller state per player
// fed by the host (Core SdlGamepads where the build has SDL3).
#include "../Core/fighting_replay.hpp"
#include "../Core/stage_background.hpp"
#include "../Core/stage_config.hpp"
#include <QElapsedTimer>
#include <QImage>
#include <QJsonObject>
#include <QTimer>
#include <QWidget>
#include <set>
#include <vector>

namespace mtb::editor {
// sheet: 7 x 3 cells of 256 px; null = Explorer. portrait/credit: optional art
// for the select and results screens. standIn: the fighter has no body of its
// own yet and fights with the Explorer sheet (shown as such on select).
struct FighterEntry { QString id,name; QImage sheet; QImage portrait; QString credit; bool standIn=false; };
struct ArenaEntry { QString id,name; QColor sky,horizon,ridge,floor; };

class FightView : public QWidget {
 Q_OBJECT
public:
 enum class Screen { Title, Controls, Select, Arena, Bout, Paused, Results };
 enum Action { Left, Right, Up, Down, Attack, Guard, ActionCount };
 explicit FightView(QWidget* parent=nullptr);
 void set_roster(const std::vector<FighterEntry>& fighters);
 const std::vector<FighterEntry>& roster()const{return roster_;}
 const std::vector<ArenaEntry>& arenas()const{return arenaList_;}
 static const std::vector<ArenaEntry>& builtin_arenas();
 // The project's Stage Studio layers (up to 64) as the arena "stage", drawn
 // through Core's parallax projection with the camera following the fighters.
 // Returns the number of layers loaded.
 int set_stage_layers(const stage::StageConfig& config);
 int stage_layer_count()const{return int(stageImages_.size());}
 arena::View stage_view()const; // window, zoom and camera for the current fighters
 // The stage layers alone (transparent where nothing covers), as the arena draws them.
 QImage stage_image(QSize size,const arena::View& v)const;
 // Checks only: every layer drawn whole at the same whole-pixel positions
 // (no culling, no tiles), at the art's resolution.
 QImage stage_reference(double camera)const;
 // Checks only: draw without the arena (fighters and HUD on transparent).
 void set_arena_hidden(bool hidden){arenaHidden_=hidden;update();}
 void set_rim_hidden(bool hidden){rimHidden_=hidden;update();}
 int stage_layers_skipped()const{return stageSkipped_;} // too large, over budget or unreadable
 static constexpr qint64 stage_memory_budget=768ll*1024*1024;
 void set_view_override(std::optional<arena::View> v){viewOverride_=v;update();} // checks: a fixed view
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
 // The real-time clock: adds `seconds` of wall time, runs the 100 Hz steps
 // that are due (at most 8), then sets the draw blend for the remainder.
 // While paused, time is dropped and the picture stays as it was.
 // tick() calls this; checks call it with a scripted frame clock.
 void pump(double seconds);
 // 120 fps presentation (on by default): fighters and camera are drawn at
 // previous + blend x (current - previous), blend = leftover time / step.
 // Drawing only - the simulation, replays and hashes are untouched. Adds at
 // most one step (10 ms) of display lag. Off: draw the current step.
 void set_interpolation(bool on){interp_=on;update();}
 bool interpolation()const{return interp_;}
 double blend()const{return blend_;}
 std::array<scene2d::Bounds,2> drawn_positions()const;
 const std::array<scene2d::Bounds,2>& previous_positions()const{return prev_;} // the step before the current one
 void set_pad(unsigned player,const input::GamepadState& pad); // host controller state
 input::GamepadState resolved(unsigned player)const;          // keyboard + controller after remapping
 int key_for(unsigned player,Action a)const{return player>=1&&player<=2&&a>=0&&a<ActionCount?keys_[player-1][a]:0;}
 bool finished()const{return screen_==Screen::Results;}
 unsigned winner()const{return bout_.bout_winner;}
 fighting::BoutState& bout(){return bout_;}
 const fighting::Replay& replay()const{return replay_;}
 QString name(unsigned player)const;
 QString arena_id()const{return arenaList_[std::size_t(arena_)].id;}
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
 std::array<scene2d::Bounds,2> prev_{};double blend_=1;bool interp_=true;
 std::set<int> held_;
 std::array<input::GamepadState,2> pads_{};
 std::vector<FighterEntry> roster_;
 std::array<int,2> pick_{{0,0}};
 int arena_=0,menu_=0,selecting_=0,cpuLevel_=2,remapping_=-1;
 std::uint64_t seed_=1;
 std::array<std::array<int,ActionCount>,2> keys_{};
 std::array<std::array<std::uint32_t,ActionCount>,2> padButtons_{};
 Screen screen_=Screen::Title;
 std::vector<ArenaEntry> arenaList_;
 static constexpr int rim_pad=4; // rim width in sheet pixels
 const QImage& rim_for(int pick,int cell)const;
 void draw_portrait(QPainter& p,const QRectF& box,const FighterEntry& f);
 mutable std::map<quint64,QImage> rims_;
 bool arenaHidden_=false,rimHidden_=false;QByteArray stageKey_;int stageSkipped_=0;
 stage::Background stageBg_;
 static constexpr int stage_tile=32;
 std::vector<std::vector<std::uint8_t>> stageTiles_; // per layer: 0 empty, 1 partly transparent, 2 solid
 std::vector<int> stageOpaqueTop_; // first row from which a layer is opaque to its bottom, across its width
 mutable QImage stageBuffer_;        // reused composite at the art's resolution
 void composite_stage(double camera)const;std::optional<arena::View> viewOverride_;
 void draw_stage_buffer(QPainter& p,QSize size,const arena::View& v)const;std::vector<QImage> stageImages_;
 fighting::Replay source_;std::size_t playback_=0;bool playing_back_=false;QString caption_;
 bool overlay_=false,versus_=false;
};
// Standalone play (fight_standalone.cpp): --play-fight and --play-fight-check.
int play_fight(const QString& project);
int play_fight_check(const QString& project,const QString& folder);
int fight_movie_check(const QString& project,const QString& folder); // works on the project in place: pass a copy
int fight_bench(const QString& project,const QString& folder,const QString& size,const QString& arenaId={});
// Step 2 check: generates the 64-layer arena into <project> (use a copy),
// saves, reopens and compares, checks edge coverage at the camera limits,
// fighter contrast, and writes a 4K screenshot to <folder>.
int arena_check(const QString& project,const QString& folder);
// --add-fighter <project> <image> <name> [credit]: prints the new fighter id.
int add_fighter_cli(const QString& project,const QStringList& args);
int fight_screens(const QString& project,const QStringList& args);
}
