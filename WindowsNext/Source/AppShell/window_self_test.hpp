#pragma once
// "--window-self-test": after the main window appears, MTBStudioX Pro opens
// each separate window in turn (platformer play, Survival Horror play,
// character builder), lets it run, closes it, runs the fighting preview's
// match for a moment (it must advance), then builds a small stage in a new,
// never-saved platformer project through the editor's own fields and buttons
// (ground, start point, undo/redo, edits), saves it, plays it, checks Play
// in a Survival Horror project, reopens the saved stage, and closes the main
// window.
// The exit code is 0 only if every step worked, so CI can check that these
// windows open and shut down cleanly on real Windows. main.cpp performs the
// steps from a timer; this header holds the order and the bookkeeping, free
// of <windows.h> so it can be tested anywhere.
#include <string>
#include <vector>

namespace mtb::app::window_self_test {

inline constexpr const wchar_t* flag=L"--window-self-test";
inline constexpr unsigned tick_ms=750;     // each step waits this long

enum class Step { OpenStagePlay,CloseStagePlay,OpenSurvivalPlay,CloseSurvivalPlay,
                  OpenCharacterBuilder,CloseCharacterBuilder,StudioPages,
                  StartFightingPreview,StopFightingPreview,
                  CreateProject,AddGround,AddStartPoint,UndoRedo,EditGround,EditDialogue,SpeakDialogue,SaveProject,PlayKeptVoice,PlayProjectStage,CloseProjectStage,
                  PlaySurvivalProject,CloseSurvivalProject,ReopenProject,RecoverAutosave,
                  AddTimelineVideo,PlayTimeline,CheckTimelineVideo,EditTimeline,SaveRecovered,
                  CheckHardware,CloseMainWindow,Finished };

inline const char* name(Step step){
 switch(step){
  case Step::OpenStagePlay:return "open platformer play window";
  case Step::CloseStagePlay:return "close platformer play window";
  case Step::OpenSurvivalPlay:return "open Survival Horror play window";
  case Step::CloseSurvivalPlay:return "close Survival Horror play window";
  case Step::OpenCharacterBuilder:return "open character builder";
  case Step::CloseCharacterBuilder:return "close character builder";
  case Step::StudioPages:return "studio layout: every workspace page shows its own panel";
  case Step::StartFightingPreview:return "start fighting preview";
  case Step::StopFightingPreview:return "stop fighting preview (match advanced)";
  case Step::CreateProject:return "create a platformer project";
  case Step::AddGround:return "add ground in the stage editor";
  case Step::AddStartPoint:return "add a start point";
  case Step::UndoRedo:return "undo and redo the start point";
  case Step::EditGround:return "nudge, snap, duplicate and undo the ground";
  case Step::EditDialogue:return "add, change and remove dialogue lines";
  case Step::SpeakDialogue:return "speak a dialogue line with a Windows voice";
  case Step::PlayKeptVoice:return "keep a spoken line in the saved project and play the kept voice";
  case Step::SaveProject:return "save the project (non-English folder name)";
  case Step::PlayProjectStage:return "play the project's own stage";
  case Step::CloseProjectStage:return "close the project stage";
  case Step::PlaySurvivalProject:return "Play in a Survival Horror project opens its level";
  case Step::CloseSurvivalProject:return "close the Survival Horror level";
  case Step::ReopenProject:return "reopen the saved project (stage and dialogue intact)";
  case Step::RecoverAutosave:return "recover the autosave checkpoint";
  case Step::AddTimelineVideo:return "add an MP4 to the timeline (MTB_SELF_TEST_MP4)";
  case Step::PlayTimeline:return "play the timeline";
  case Step::CheckTimelineVideo:return "timeline video shows and the playhead moves; stop";
  case Step::EditTimeline:return "seek, split and remove a timeline clip";
  case Step::SaveRecovered:return "save the recovered project";
  case Step::CheckHardware:return "hardware detected and shown (NPU only if Windows reports one)";
  case Step::CloseMainWindow:return "close main window";
  case Step::Finished:return "finished";
 }
 return "unknown";
}

class Runner {
 Step step_=Step::OpenStagePlay;
 unsigned failures_=0;
 unsigned playbackWaits_=0;
 std::vector<std::string> log_;
public:
 Step current()const{return step_;}
 bool finished()const{return step_==Step::Finished;}
 unsigned failures()const{return failures_;}
 // Playback advances on a different WM_TIMER. A slow decoder can leave
 // the self-test timer queued ahead of its first tick. Yield at most two
 // intervals without advancing the test or synthesizing a playhead value.
 bool wait_for_playback(bool playing,bool atStart){
  if(step_!=Step::CheckTimelineVideo||!playing||!atStart||playbackWaits_>=2)return false;
  ++playbackWaits_;
  return true;
 }
 // Records how the current step went and moves to the next one. A failed
 // open still goes on to its close step, which then finds nothing to close
 // and fails too; every window is tried either way.
 void record(bool ok){
  if(finished())return;
  log_.push_back(std::string(ok?"ok    ":"FAILED ")+name(step_));
  if(!ok)++failures_;
  step_=static_cast<Step>(static_cast<int>(step_)+1);
 }
 // A line in the log under the current step, e.g. what was found or skipped.
 void note(const std::string& text){log_.push_back("       "+text);}
 // 0 when every step worked; 3 otherwise (1 and 2 are startup failures).
 int exit_code()const{return failures_?3:0;}
 std::string log()const{
  std::string out="MTBStudioX Pro window self-test\n";
  for(const auto& line:log_)out+=line+"\n";
  out+=failures_?"Result: "+std::to_string(failures_)+" step(s) failed\n":"Result: all steps passed\n";
  return out;
 }
};

} // namespace mtb::app::window_self_test
