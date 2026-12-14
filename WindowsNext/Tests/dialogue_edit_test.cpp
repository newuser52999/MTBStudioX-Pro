// Dialogue panel logic (Source/AppShell/dialogue_edit.hpp).
#include "../Source/AppShell/dialogue_edit.hpp"
#include <cassert>
#include <string>
using namespace mtb::app::dialogue_edit;
using mtb::audio::DialogueTrack;

int main(){
 DialogueTrack track;
 std::wstring why;std::uint64_t id=0;

 // 1. Add: ids count up, lines stay in time order, empty locale means "en".
 assert(add(track,{L"4000",L"6500",L"",L"Later line"},id,why)&&id==1&&why.empty());
 assert(add(track,{L" 1000 ",L"2500",L"fr-CA",L"  Caf\u00e9 \u65e5\u672c  "},id,why)&&id==2);
 assert(track.size()==2&&track.cues()[0].id==2&&track.cues()[1].id==1);
 assert(track.cues()[1].locale=="en");
 assert(track.cues()[0].text=="Caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC");   // trimmed, stored as UTF-8
 assert(track.cues()[0].locale=="fr-CA");

 // 2. Bad input is refused with a reason and changes nothing.
 struct Bad{Fields f;const wchar_t* word;};
 const Bad bad[]={
  {{L"",L"100",L"en",L"x"},L"Start"},
  {{L"10",L"",L"en",L"x"},L"End"},
  {{L"-5",L"100",L"en",L"x"},L"Start"},
  {{L"1.5",L"100",L"en",L"x"},L"Start"},
  {{L"100",L"100",L"en",L"x"},L"after start"},
  {{L"200",L"100",L"en",L"x"},L"after start"},
  {{L"0",L"86400001",L"en",L"x"},L"24 hours"},
  {{L"0",L"9999999999999",L"en",L"x"},L"End"},
  {{L"0",L"100",L"en us",L"x"},L"Language"},
  {{L"0",L"100",L"en<script>",L"x"},L"Language"},
  {{L"0",L"100",std::wstring(33,L'a'),L"x"},L"Language"},
  {{L"0",L"100",L"en",L"   "},L"text"},
  {{L"0",L"100",L"en",std::wstring(4097,L'a')},L"too long"},
  {{L"0",L"100",L"en",std::wstring(1366,L'\u65e5')},L"too long"},   // 4098 UTF-8 bytes
 };
 for(const auto& b:bad){
  why.clear();id=99;
  assert(!add(track,b.f,id,why));
  assert(id==99&&track.size()==2);
  assert(why.find(b.word)!=std::wstring::npos);
 }
 // Exactly 4096 bytes and exactly 24 hours are allowed.
 assert(add(track,{L"0",L"86400000",L"en",std::wstring(4096,L'a')},id,why)&&id==3);
 assert(remove(track,3,why)&&track.size()==2);

 // 3. Update keeps the id and voice asset, re-sorts, and refuses bad input
 //    without touching the line.
 {auto voiced=*track.find(1);voiced.voice_asset_id=42;assert(track.update(voiced));}
 assert(update(track,1,{L"500",L"900",L"de",L"Now first"},why));
 assert(track.cues()[0].id==1&&track.cues()[0].text=="Now first"&&track.cues()[0].voice_asset_id==42&&track.cues()[0].locale=="de");
 assert(!update(track,1,{L"900",L"500",L"de",L"Backwards"},why)&&why.find(L"after start")!=std::wstring::npos);
 assert(track.find(1)->text=="Now first"&&track.find(1)->start_ms==500);
 assert(!update(track,0,{L"0",L"10",L"en",L"x"},why)&&why.find(L"Select")!=std::wstring::npos);
 assert(!update(track,77,{L"0",L"10",L"en",L"x"},why));

 // 4. Remove.
 assert(!remove(track,0,why)&&!remove(track,77,why)&&track.size()==2);
 assert(remove(track,2,why)&&track.size()==1&&!track.find(2));

 // 5. Next id goes past removed ones' highest survivor; a gap is not reused
 //    while a higher id exists.
 assert(next_id(track)==2);
 assert(add(track,{L"3000",L"4000",L"en",L"B"},id,why)&&id==2);
 assert(add(track,{L"5000",L"6000",L"en",L"C"},id,why)&&id==3);
 assert(remove(track,2,why)&&next_id(track)==4);

 // 6. Rows, fields and the playhead helper.
 assert(row(*track.find(1))==L"0.500 - 0.900 s  [de]  Now first");
 {mtb::audio::DialogueCue multi{9,61005,62000,std::string("Line one\nline two"),"en",0};
  assert(row(multi)==L"61.005 - 62.000 s  [en]  Line one line two");
  multi.text=std::string(200,'z');
  const auto r=row(multi);assert(r.size()<140&&r.substr(r.size()-3)==L"...");}
 const auto f=fields_of(*track.find(1));
 assert(f.start_ms==L"500"&&f.end_ms==L"900"&&f.locale==L"de"&&f.text==L"Now first");
 auto p=at_playhead(12345,{L"",L"",L"ja",L"keep"});
 assert(p.start_ms==L"12345"&&p.end_ms==L"14345"&&p.locale==L"ja"&&p.text==L"keep");
 p=at_playhead(day_ms-500,{});assert(p.start_ms==std::to_wstring(day_ms-500)&&p.end_ms==std::to_wstring(day_ms));
 p=at_playhead(day_ms+5,{});assert(p.start_ms==std::to_wstring(day_ms-1)&&p.end_ms==std::to_wstring(day_ms));

 // 7. The line under the playhead.
 assert(now_text(track,600)==L"Now first");
 assert(now_text(track,900).empty());   // end is exclusive
 assert(add(track,{L"550",L"700",L"en",L"Overlap"},id,why));
 assert(now_text(track,600)==L"Now first\r\nOverlap");
 assert(now_text(track,600,4)==L"Now ");

 // 8. Summary.
 DialogueTrack none;
 assert(summary(none).find(L"No dialogue lines")==0);
 assert(summary(track).find(L"3 lines")==0&&summary(track).find(L"6.000 s")!=std::wstring::npos);
 return 0;
}
