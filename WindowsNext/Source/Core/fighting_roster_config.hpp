#pragma once
#include <array>
#include <string>
#include <iomanip>
#include <istream>
#include <ostream>
#include "plain_count.hpp"
namespace mtb::fighting {
struct RosterEntry {std::wstring path;unsigned columns=1,rows=1,duration=100,facings=1;};
using RosterConfig=std::array<std::array<RosterEntry,6>,2>;
inline bool valid_roster(const RosterConfig& r){for(const auto& t:r)for(const auto& e:t)if(e.path.size()>32767||e.path.find_first_of(L"\r\n")!=std::wstring::npos||!e.columns||!e.rows||e.columns>16384/e.rows||!e.duration||(e.facings!=1&&e.facings!=4&&e.facings!=8)||e.rows%e.facings)return false;return true;}
inline bool save_roster(std::wostream& out,const RosterConfig& r){if(!valid_roster(r))return false;out<<L"MTB_ROSTER_1\n";for(const auto& t:r)for(const auto& e:t)out<<std::quoted(e.path)<<L' '<<e.columns<<L' '<<e.rows<<L' '<<e.duration<<L' '<<e.facings<<L'\n';return bool(out);}
inline bool load_roster(std::wistream& in,RosterConfig& r){std::wstring magic;if(!(in>>magic)||magic!=L"MTB_ROSTER_1")return false;RosterConfig next{};for(auto& t:next)for(auto& e:t)if(!(in>>std::quoted(e.path))||!mtb::text::read_plain_count(in,e.columns)||!mtb::text::read_plain_count(in,e.rows)||!mtb::text::read_plain_count(in,e.duration)||!mtb::text::read_plain_count(in,e.facings))return false;in>>std::ws;if(!in.eof()||!valid_roster(next))return false;r=std::move(next);return true;}
}
