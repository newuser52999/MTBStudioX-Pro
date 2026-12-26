#pragma once
// Reads a whole number written as digits only. A plain `in >> unsigned` takes
// "-80" as 4294967216 and "-4294967295" as 1, so a hand-edited settings file
// with a minus sign loaded a different, valid-looking value. Here a sign (or
// anything else that is not a digit) fails the stream instead.
#include <istream>
namespace mtb::text {
template<class Char,class Traits>
bool read_plain_count(std::basic_istream<Char,Traits>& in,unsigned& value){
 in>>std::ws;
 const auto next=in.peek();
 if(Traits::eq_int_type(next,Traits::eof())||Traits::to_char_type(next)<Char('0')||Traits::to_char_type(next)>Char('9')){in.setstate(std::ios::failbit);return false;}
 unsigned read=0;
 if(!(in>>read))return false;
 value=read;return true;
}
}
