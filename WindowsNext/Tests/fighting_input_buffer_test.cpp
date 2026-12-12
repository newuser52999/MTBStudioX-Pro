#include "../Source/Core/fighting_input_buffer.hpp"
#include <cassert>
using namespace mtb::fighting;
int main(){
 constexpr std::uint64_t down=1, down_right=2, right=4, punch=8;
 InputBuffer b(8);
 InputCommand qcf{{{down,0,1,0,true},{down_right,0,1,0,true},{right|punch,0,1,0,true}},12,5};
 if(!valid_command(qcf)||b.matches(qcf))return 1;
 if(!b.push(100,down)||!b.push(102,down_right)||!b.push(104,right|punch))return 2;
 if(!b.matches(qcf))return 3;
 if(b.push(104,right|punch)||b.push(103,right))return 4; // nonmonotonic samples
 if(!b.push(105,0)||!b.matches(qcf))return 5;
 if(!b.push(120,0)||b.matches(qcf))return 6; // stale command
 b.clear();
 if(!b.push(200,down)||!b.push(201,down_right)||!b.push(213,right|punch)||b.matches(qcf))return 7; // gap too long
 b.clear();if(!b.push(1,down|punch)||!b.push(2,down_right)||!b.push(3,right|punch)||b.matches(qcf))return 8; // exact
 InputCommand hold{{{down,0,3,5,false}},10,2};
 b.clear();if(!b.push(10,down)||!b.push(11,down)||b.matches(hold))return 9;
 if(!b.push(12,down)||!b.matches(hold))return 10;
 if(!b.push(13,down)||!b.push(14,down)||!b.matches(hold))return 11;
 if(!b.push(15,down)||!b.matches(hold))return 12; // previous five-frame window remains in buffer
 if(!b.push(26,0)||b.matches(hold))return 18; // expires after time window
 b.clear();if(!b.push(30,down)||!b.push(32,down)||!b.push(33,down)||b.matches(hold))return 13; // missing frame
 InputCommand invalid{{{0,0,1,0,false}},10,2};if(valid_command(invalid)||b.matches(invalid))return 14;
 invalid={{{down,down,1,0,false}},10,2};if(valid_command(invalid))return 15;
 invalid={{{down,0,4,3,false}},10,2};if(valid_command(invalid))return 16;
 InputBuffer bounded(2);if(!bounded.push(1,down)||!bounded.push(2,down_right)||!bounded.push(3,right|punch)||bounded.size()!=2||bounded.matches(qcf))return 17;
 InputBuffer zero;InputCommand same{{{down,0,1,0,true},{down,0,1,0,true}},10,2};
 if(!zero.push(0,down)||zero.matches(same))return 19; // cannot reuse one frame for both steps
 InputBuffer long_hold;InputCommand tight{{{down,0,1,0,false}},3,1};
 for(std::uint64_t f=0;f<8;++f)if(!long_hold.push(f,down))return 20;
 if(long_hold.matches(tight))return 21; // held action began outside permitted age
 return 0;
}
