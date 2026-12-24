#include "../Source/AppShell/import_outcome.hpp"
#include <cassert>

static bool has(const std::wstring& text,const wchar_t* part){return text.find(part)!=std::wstring::npos;}

int main(){
 using mtb::app::import_stopped_text;

 // MP4 with audio: the video was saved before the sound was read, so neither
 // outcome may claim that nothing changed.
 const auto mp4_cancel=import_stopped_text(true,true,L"");
 assert(!has(mp4_cancel.status,L"Nothing was changed"));
 assert(has(mp4_cancel.status,L"cancelled")&&has(mp4_cancel.status,L"video stays"));
 assert(mp4_cancel.details.empty());

 const auto mp4_fail=import_stopped_text(true,false,L"The video's sound could not be read.");
 assert(!has(mp4_fail.status,L"Nothing was changed")&&!has(mp4_fail.details,L"Nothing was changed"));
 assert(has(mp4_fail.status,L"failed")&&has(mp4_fail.status,L"without sound"));
 assert(has(mp4_fail.details,L"The video's sound could not be read."));
 assert(has(mp4_fail.details,L"saved in this project without its sound"));
 assert(has(mp4_fail.details,L"No copy of the project was made"));
 assert(has(mp4_fail.details,L"Sync external WAV to video")&&has(mp4_fail.details,L"Remove clip"));

 // An empty worker error still gives a reason.
 assert(has(import_stopped_text(true,false,L"").details,L"could not be added"));

 // WAV modes: the project was saved, but nothing was added to it.
 const auto wav_cancel=import_stopped_text(false,true,L"");
 assert(has(wav_cancel.status,L"cancelled")&&has(wav_cancel.status,L"unchanged"));
 assert(!has(wav_cancel.status,L"video"));
 assert(wav_cancel.details.empty());

 const auto wav_fail=import_stopped_text(false,false,L"Not enough free space.");
 assert(has(wav_fail.status,L"failed")&&has(wav_fail.status,L"no copy"));
 assert(has(wav_fail.details,L"Not enough free space.")&&has(wav_fail.details,L"saved before the import began"));
 assert(!has(wav_fail.details,L"video"));
 assert(has(import_stopped_text(false,false,L"").details,L"The import failed."));
 return 0;
}
