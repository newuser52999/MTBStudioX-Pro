#pragma once
// Dialogue panel logic for the Text and dialogue band of the main window:
// reading the edit boxes, adding, changing and removing lines, list rows and
// the line under the playhead. No Windows headers, so it is tested on its own
// (dialogue_edit_test). main.cpp only moves text between controls and these
// functions.
#include "../Core/dialogue_track.hpp"
#include "../Core/utf8_text_file.hpp"
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

namespace mtb::app::dialogue_edit {

inline constexpr std::uint64_t day_ms=24ull*60ull*60ull*1000ull;
inline constexpr std::uint64_t default_length_ms=2000;
inline constexpr std::size_t max_text_bytes=4096;   // DialogueTrack's own limit
inline constexpr std::size_t max_locale=32;

// What the four edit boxes hold.
struct Fields {std::wstring start_ms,end_ms,locale,text;};

inline std::wstring_view trim(std::wstring_view s){
 while(!s.empty()&&(s.front()==L' '||s.front()==L'\t'||s.front()==L'\r'||s.front()==L'\n'))s.remove_prefix(1);
 while(!s.empty()&&(s.back()==L' '||s.back()==L'\t'||s.back()==L'\r'||s.back()==L'\n'))s.remove_suffix(1);
 return s;
}
// Whole milliseconds, digits only (the boxes are ES_NUMBER, but pasted text is not checked by Windows).
inline bool parse_ms(std::wstring_view text,std::uint64_t& out){
 text=trim(text);
 if(text.empty()||text.size()>12)return false;
 std::uint64_t value=0;
 for(wchar_t c:text){if(c<L'0'||c>L'9')return false;value=value*10+static_cast<std::uint64_t>(c-L'0');}
 out=value;return true;
}
// Letters, digits, '-' and '_' only, such as en, fr-CA or zh_Hant.
inline bool valid_locale(std::wstring_view locale){
 if(locale.empty()||locale.size()>max_locale)return false;
 for(wchar_t c:locale)
  if(!((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'-'||c==L'_'))return false;
 return true;
}

// Turn the boxes into a cue with this id. An empty locale means "en". On
// failure, why says what to fix and out is left alone.
inline bool read(const Fields& fields,std::uint64_t id,mtb::audio::DialogueCue& out,std::wstring& why){
 std::uint64_t start=0,end=0;
 if(!parse_ms(fields.start_ms,start)){why=L"Start must be a whole number of milliseconds.";return false;}
 if(!parse_ms(fields.end_ms,end)){why=L"End must be a whole number of milliseconds.";return false;}
 if(end<=start){why=L"End must be after start.";return false;}
 if(end>day_ms){why=L"A line must end within 24 hours (86400000 ms).";return false;}
 auto locale=trim(fields.locale);
 if(locale.empty())locale=L"en";
 if(!valid_locale(locale)){why=L"Language must be a short code such as en or fr-CA.";return false;}
 const auto text=trim(fields.text);
 if(text.empty()){why=L"Type the line's text first.";return false;}
 auto utf8=mtb::text::wide_to_utf8(text);
 if(utf8.size()>max_text_bytes){why=L"The line is too long (over 4096 bytes).";return false;}
 mtb::audio::DialogueCue cue;
 cue.id=id;cue.start_ms=start;cue.end_ms=end;cue.text=std::move(utf8);
 cue.locale=mtb::text::wide_to_utf8(locale);
 out=std::move(cue);return true;
}

// One past the highest id in use, or 0 when no id is left.
inline std::uint64_t next_id(const mtb::audio::DialogueTrack& track){
 std::uint64_t high=0;
 for(const auto& cue:track.cues())if(cue.id>high)high=cue.id;
 return high==std::numeric_limits<std::uint64_t>::max()?0:high+1;
}

inline bool add(mtb::audio::DialogueTrack& track,const Fields& fields,std::uint64_t& new_id,std::wstring& why){
 if(track.size()>=10000){why=L"This project already has the most lines it can hold (10000).";return false;}
 const auto id=next_id(track);
 if(!id){why=L"No line number is left.";return false;}
 mtb::audio::DialogueCue cue;
 if(!read(fields,id,cue,why))return false;
 if(!track.add(std::move(cue))){why=L"The line could not be added.";return false;}
 new_id=id;why.clear();return true;
}
// Change the selected line; keeps its voice asset.
inline bool update(mtb::audio::DialogueTrack& track,std::uint64_t id,const Fields& fields,std::wstring& why){
 const auto* existing=id?track.find(id):nullptr;
 if(!existing){why=L"Select a line to change.";return false;}
 mtb::audio::DialogueCue cue;
 if(!read(fields,id,cue,why))return false;
 cue.voice_asset_id=existing->voice_asset_id;
 if(!track.update(std::move(cue))){why=L"The line could not be changed.";return false;}
 why.clear();return true;
}
inline bool remove(mtb::audio::DialogueTrack& track,std::uint64_t id,std::wstring& why){
 if(!id||!track.remove(id)){why=L"Select a line to remove.";return false;}
 why.clear();return true;
}

inline std::wstring seconds(std::uint64_t ms){
 auto frac=std::to_wstring(ms%1000);
 frac.insert(0,3-frac.size(),L'0');
 return std::to_wstring(ms/1000)+L"."+frac;
}
// List row: "1.000 - 2.500 s  [fr-CA]  text", with long text cut short.
inline std::wstring row(const mtb::audio::DialogueCue& cue){
 auto text=mtb::text::utf8_to_wide(cue.text);
 for(auto& c:text)if(c==L'\r'||c==L'\n'||c==L'\t')c=L' ';
 if(text.size()>90){text.resize(87);text+=L"...";}
 return seconds(cue.start_ms)+L" - "+seconds(cue.end_ms)+L" s  ["+mtb::text::utf8_to_wide(cue.locale)+L"]  "+text;
}
// What the edit boxes show for a selected line.
inline Fields fields_of(const mtb::audio::DialogueCue& cue){
 return {std::to_wstring(cue.start_ms),std::to_wstring(cue.end_ms),
         mtb::text::utf8_to_wide(cue.locale),mtb::text::utf8_to_wide(cue.text)};
}
// Start at the playhead and run for two seconds (cut at 24 hours).
inline Fields at_playhead(std::uint64_t position_ms,Fields fields){
 if(position_ms>=day_ms)position_ms=day_ms-1;
 const auto end=position_ms+default_length_ms>day_ms?day_ms:position_ms+default_length_ms;
 fields.start_ms=std::to_wstring(position_ms);fields.end_ms=std::to_wstring(end);
 return fields;
}
// The lines under the playhead, one per row, for the timeline's caption area.
inline std::wstring now_text(const mtb::audio::DialogueTrack& track,std::uint64_t position_ms,std::size_t limit=4096){
 std::wstring out;
 for(const auto* cue:track.active_subtitles(position_ms)){
  if(!out.empty())out+=L"\r\n";
  out+=mtb::text::utf8_to_wide(cue->text);
  if(out.size()>=limit){out.resize(limit);break;}
 }
 return out;
}
// One-line summary under the list.
inline std::wstring summary(const mtb::audio::DialogueTrack& track){
 if(track.size()==0)return L"No dialogue lines yet. Type a start, end and text, then Add line.";
 std::uint64_t latest=0;for(const auto& cue:track.cues())if(cue.end_ms>latest)latest=cue.end_ms;
 return std::to_wstring(track.size())+(track.size()==1?L" line, ending at ":L" lines, the last ending at ")+seconds(latest)+L" s. Save the project to keep changes.";
}

} // namespace mtb::app::dialogue_edit
