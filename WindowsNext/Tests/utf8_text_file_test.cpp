#include "../Source/Core/utf8_text_file.hpp"
#include "../Source/Core/stage_config.hpp"
#include "../Source/Core/fighting_roster_config.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using namespace mtb::text;

static std::wstring w(char32_t cp){std::wstring s;append_code_point(s,cp);return s;}
static const std::wstring fffd=w(0xFFFD);

static void write_bytes(const std::filesystem::path& p,const std::string& b){std::ofstream o(p,std::ios::binary);o.write(b.data(),static_cast<std::streamsize>(b.size()));}
static std::string read_bytes(const std::filesystem::path& p){std::ifstream i(p,std::ios::binary);return {std::istreambuf_iterator<char>(i),std::istreambuf_iterator<char>()};}

int main(){
 // ASCII, two-, three- and four-byte sequences round-trip.
 const std::wstring mixed=L"Stage "+w(0xE9)+w(0x20AC)+w(0x6F22)+w(0x1F3AE)+L" end";
 const std::string mixed_utf8="Stage \xC3\xA9\xE2\x82\xAC\xE6\xBC\xA2\xF0\x9F\x8E\xAE end";
 assert(wide_to_utf8(mixed)==mixed_utf8);
 assert(utf8_to_wide(mixed_utf8)==mixed);
 if constexpr(sizeof(wchar_t)==2)assert(w(0x1F3AE).size()==2);  // surrogate pair on Windows
 assert(utf8_to_wide("")==L""&&wide_to_utf8(L"")=="");

 // A BOM is dropped on read and never written.
 assert(utf8_to_wide("\xEF\xBB\xBFMTB")==L"MTB");
 assert(wide_to_utf8(L"MTB")=="MTB");
 assert(utf8_to_wide("\xEF\xBB")==fffd);  // half a BOM is a truncated sequence

 // Invalid input becomes U+FFFD without eating the following ASCII.
 assert(utf8_to_wide("a\x80z")==L"a"+fffd+L"z");             // stray continuation
 assert(utf8_to_wide("a\xC3z")==L"a"+fffd+L"z");             // truncated two-byte
 assert(utf8_to_wide("a\xE2\x82z")==L"a"+fffd+L"z");         // truncated three-byte
 assert(utf8_to_wide("a\xF0\x9F\x8E")==L"a"+fffd);           // truncated at end of input
 assert(utf8_to_wide("\xC0\xAF")==fffd+fffd);                // overlong lead bytes C0/C1
 assert(utf8_to_wide("\xE0\x80\xAF")==fffd);                 // overlong three-byte
 assert(utf8_to_wide("\xED\xA0\x80")==fffd);                 // encoded surrogate
 assert(utf8_to_wide("\xF4\x90\x80\x80")==fffd);             // above U+10FFFF
 assert(utf8_to_wide("\xFF")==fffd);
 assert(utf8_to_wide(std::string("a\0b",3))==std::wstring(L"a\0b",3));

 // Lone surrogates in a wide string are written as U+FFFD, not as broken bytes.
 if constexpr(sizeof(wchar_t)==2){
  assert(wide_to_utf8(std::wstring{L'a',static_cast<wchar_t>(0xD83C),L'b'})=="a\xEF\xBF\xBD" "b");
  assert(wide_to_utf8(std::wstring{static_cast<wchar_t>(0xDF2E)})=="\xEF\xBF\xBD");
 }

 const auto dir=std::filesystem::temp_directory_path()/"mtb_utf8_text_file_test";
 std::error_code ec;std::filesystem::remove_all(dir,ec);std::filesystem::create_directories(dir);

 // File helpers: missing file fails, written file has no BOM and reads back.
 std::wstring text=L"untouched";
 assert(!read_utf8_file(dir/"missing.cfg",text)&&text==L"untouched");
 assert(write_utf8_file(dir/"a.cfg",mixed));
 assert(read_bytes(dir/"a.cfg")==mixed_utf8);
 assert(read_utf8_file(dir/"a.cfg",text)&&text==mixed);
 assert(write_utf8_file(dir/"a.cfg",L"x")&&read_bytes(dir/"a.cfg")=="x");  // truncates
 assert(!write_utf8_file(dir/"no_such_dir"/"b.cfg",L"x"));

 // Stage config through the same path main.cpp uses: save to a wide string,
 // write UTF-8, read back and load. A Unicode asset path must survive.
 mtb::stage::StageConfig stage;
 stage.camera_x=12.5;stage.camera_y=-3;stage.zoom=1.5;
 stage.layers[0].depth=0.5;
 stage.layers[0].path=L"C:\\Assets\\"+w(0x80CC)+w(0x666F)+L" "+w(0x1F332)+L".png";
 std::wostringstream stage_out;assert(mtb::stage::save_config(stage_out,stage));
 assert(write_utf8_file(dir/"level.mtbStage",stage_out.str()));
 std::wstring stage_text;assert(read_utf8_file(dir/"level.mtbStage",stage_text));
 std::wistringstream stage_in(stage_text);mtb::stage::StageConfig stage_back;
 assert(mtb::stage::load_config(stage_in,stage_back));
 assert(stage_back.layers[0].path==stage.layers[0].path&&stage_back.layers[1].path.empty());
 assert(stage_back.zoom==stage.zoom&&stage_back.camera_x==stage.camera_x);

 // The same file saved by Notepad with a BOM still loads.
 write_bytes(dir/"bom.mtbStage","\xEF\xBB\xBF"+read_bytes(dir/"level.mtbStage"));
 assert(read_utf8_file(dir/"bom.mtbStage",stage_text));
 std::wistringstream bom_in(stage_text);mtb::stage::StageConfig bom_back;
 assert(mtb::stage::load_config(bom_in,bom_back)&&bom_back.layers[0].path==stage.layers[0].path);

 // Roster: a corrupted byte inside a quoted path still parses; the path shows U+FFFD.
 mtb::fighting::RosterConfig roster{};
 for(auto& team:roster)for(auto& e:team){e.path=L"fighter_"+w(0xF1)+L".png";e.columns=4;e.rows=2;e.duration=100;e.facings=1;}
 assert(mtb::fighting::valid_roster(roster));
 {
  std::wostringstream roster_out;assert(mtb::fighting::save_roster(roster_out,roster));
  assert(write_utf8_file(dir/"fighter_roster.cfg",roster_out.str()));
  std::wstring roster_text;assert(read_utf8_file(dir/"fighter_roster.cfg",roster_text));
  std::wistringstream roster_in(roster_text);mtb::fighting::RosterConfig roster_back{};
  assert(mtb::fighting::load_roster(roster_in,roster_back)&&roster_back[0][0].path==roster[0][0].path);
  auto bytes=read_bytes(dir/"fighter_roster.cfg");
  const auto at=bytes.find("\xC3\xB1");assert(at!=std::string::npos);bytes[at+1]='_';  // break the first ñ
  write_bytes(dir/"fighter_roster.cfg",bytes);
  assert(read_utf8_file(dir/"fighter_roster.cfg",roster_text));
  std::wistringstream damaged_in(roster_text);mtb::fighting::RosterConfig damaged{};
  assert(mtb::fighting::load_roster(damaged_in,damaged));
  assert(damaged[0][0].path==L"fighter_"+fffd+L"_.png");
 }

 std::filesystem::remove_all(dir,ec);
 return 0;
}
