// The --window-self-test step order and result (Source/AppShell/window_self_test.hpp).
#include "../Source/AppShell/window_self_test.hpp"
#include "../Source/AppShell/crash_report.hpp"
#include <cassert>
#include <string>
using namespace mtb::app::window_self_test;
int main(){
 // The flag uses the same whole-argument rule as --crash-self-test.
 using mtb::app::crash::has_flag;
 assert(has_flag(L"--window-self-test",flag)&&has_flag(L"a \"--window-self-test\"",flag));
 assert(!has_flag(L"--window-self-test2",flag)&&!has_flag(L"",flag)&&!has_flag(nullptr,flag));
 assert(!has_flag(L"--window-self-test",nullptr)&&!has_flag(L"x",L""));
 assert(!mtb::app::crash::wants_self_test(L"--window-self-test"));    // never the crash test
 assert(mtb::app::crash::wants_self_test(L"--crash-self-test"));
 // Every window is opened, then closed, before the main window closes.
 Runner all;
 const Step order[]={Step::OpenStagePlay,Step::CloseStagePlay,Step::OpenSurvivalPlay,Step::CloseSurvivalPlay,
                     Step::OpenCharacterBuilder,Step::CloseCharacterBuilder,Step::StudioPages,
                     Step::StartFightingPreview,Step::StopFightingPreview,
                     Step::CreateProject,Step::AddGround,Step::AddStartPoint,Step::UndoRedo,Step::EditGround,Step::EditDialogue,Step::SpeakDialogue,Step::SaveProject,Step::PlayKeptVoice,
                     Step::PlayProjectStage,Step::CloseProjectStage,
                     Step::PlaySurvivalProject,Step::CloseSurvivalProject,Step::ReopenProject,
                     Step::RecoverAutosave,
                     Step::AddTimelineVideo,Step::PlayTimeline,Step::CheckTimelineVideo,Step::EditTimeline,
                     Step::SaveRecovered,Step::CheckHardware,Step::CloseMainWindow};
 for(Step s:order){assert(all.current()==s&&!all.finished());all.record(true);}
 assert(all.finished()&&all.failures()==0&&all.exit_code()==0);
 all.record(false);                                    // nothing after the end
 assert(all.failures()==0&&all.exit_code()==0);
 assert(all.log().find("Result: all steps passed")!=std::string::npos);
 Runner playback;
 assert(!playback.wait_for_playback(true,true));
 while(playback.current()!=Step::CheckTimelineVideo)playback.record(true);
 assert(!playback.wait_for_playback(false,true));
 assert(playback.wait_for_playback(true,true));
 assert(!playback.wait_for_playback(true,false));
 assert(playback.wait_for_playback(true,true));
 assert(!playback.wait_for_playback(true,true));
 assert(playback.current()==Step::CheckTimelineVideo);
 playback.record(false);
 assert(playback.exit_code()==3&&playback.current()==Step::EditTimeline);
 // One failure is counted, named, and gives exit code 3; the rest still run.
 Runner one;
 one.record(true);one.record(true);
 one.record(false);                                    // survival failed to open
 assert(one.current()==Step::CloseSurvivalPlay);
 one.record(false);                                    // so its close finds nothing
 while(!one.finished())one.record(true);                 // the rest pass
 assert(one.finished()&&one.failures()==2&&one.exit_code()==3);
 const auto log=one.log();
 assert(log.find("FAILED open Survival Horror play window")!=std::string::npos);
 assert(log.find("ok    open character builder")!=std::string::npos);
 assert(log.find("Result: 2 step(s) failed")!=std::string::npos);
 Runner noted;noted.note("2 voices");noted.record(true);
 assert(noted.log().find("       2 voices\nok    open platformer play window")!=std::string::npos&&noted.failures()==0);
 assert(std::string(name(Step::Finished))=="finished");
 assert(std::string(name(Step::CheckHardware)).find("NPU")!=std::string::npos);
 assert(std::string(name(Step::StopFightingPreview)).find("advanced")!=std::string::npos);
 return 0;
}
