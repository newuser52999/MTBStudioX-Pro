// Keeps the four headers that no program includes yet compiling, so they do
// not rot while their owner decision is open (issue #14, Source Quality
// record). Nothing here wires them into the app; it only proves each header
// still builds against today's Core APIs and behaves safely on empty input.
//
//   clone_project_analyzer.hpp          portable, checked everywhere
//   dx12_runtime.hpp                    Windows only
//   windows_video_frame_extraction.hpp  Windows only (empty elsewhere)
//   libvlc_playback_provider.hpp        only with MTB_ENABLE_LIBVLC
#include "clone_project_analyzer.hpp"
#include "libvlc_playback_provider.hpp"
#include "windows_video_frame_extraction.hpp"
#ifdef _WIN32
#include "dx12_runtime.hpp"
#endif

#include <type_traits>
#include <vector>

int main() {
 // Clone analysis of nothing must never report a ready project, and must not
 // move the workspace on.
 {
  mtb::clone::CloneWorkspace workspace;
  const std::vector<mtb::clone::ImportCandidate> none;
  const auto report=mtb::clone::CloneProjectAnalyzer::analyze(workspace,none);
  if(static_cast<bool>(report))return 1;
  if(report.status==mtb::clone::AnalysisStatus::Ready)return 2;
  if(report.selected_file_count!=0U)return 3;
 }
#ifdef MTB_ENABLE_LIBVLC
 static_assert(std::is_base_of_v<mtb::media::PlaybackProvider,mtb::media::LibVlcPlaybackProvider>);
 static_assert(!std::is_copy_constructible_v<mtb::media::LibVlcPlaybackProvider>);
#endif
#ifdef _WIN32
 // A relative or empty path is refused before COM or Media Foundation start.
 {
  int frames=0;
  const auto counting=[&frames](auto&&...){++frames;return true;};
  const auto empty=mtb::media::extract_windows_video_frames(std::filesystem::path{},{},counting);
  const auto relative=mtb::media::extract_windows_video_frames(std::filesystem::path{L"clip.mp4"},{},counting);
  if(frames!=0)return 4;
  if(empty.frames_emitted!=0||relative.frames_emitted!=0||empty.complete||relative.complete)return 5;
 }
 // Registered as unsupported, DirectX 12 is never started (no device needed).
 {
  mtb::EngineServices services;
  mtb::Dx12Runtime runtime;
  if(!runtime.register_with(services,false))return 6;
  if(runtime.active())return 7;
  runtime.stop();
 }
#endif
 return 0;
}
