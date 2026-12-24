#pragma once
// What the window says when a long audio import stops without finishing.
// The editor saves the open project before the worker starts, and Import MP4
// with audio has already put the picture on the timeline by then. So a
// cancelled or failed job never undoes the video: only the copy of the project
// that would have carried the sound is abandoned. The messages say that,
// instead of "nothing was changed".
#include <string>

namespace mtb::app {
struct ImportOutcomeText {
 std::wstring status;   // the one-line status beside the timeline
 std::wstring details;  // the message box text; empty for a cancel
};

// video_saved_first: true for Import MP4 with audio, where the video was
// added and saved before the sound was read.
inline ImportOutcomeText import_stopped_text(bool video_saved_first,bool cancelled,const std::wstring& error){
 ImportOutcomeText text;
 if(video_saved_first){
  const std::wstring kept=L"The video is saved in this project without its sound. No copy of the project was made.";
  if(cancelled){
   text.status=L"Sound import cancelled. The video stays in the project, without sound.";
   return text;
  }
  text.status=L"Sound import failed. The video stays in the project, without sound.";
  text.details=(error.empty()?std::wstring(L"The video's sound could not be added."):error)+L"\n\n"+kept+
   L"\n\nTo add sound later, use Sync external WAV to video. To remove the video, select its clip and use Remove clip.";
  return text;
 }
 const std::wstring kept=L"The project was saved before the import began and is otherwise unchanged. No copy was made.";
 if(cancelled){
  text.status=L"Import cancelled. The saved project is unchanged and no copy was made.";
  return text;
 }
 text.status=L"Import failed. The saved project is unchanged and no copy was made.";
 text.details=(error.empty()?std::wstring(L"The import failed."):error)+L"\n\n"+kept;
 return text;
}
}
