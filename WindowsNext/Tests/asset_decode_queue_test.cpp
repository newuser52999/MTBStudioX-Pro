#include "../Source/Core/asset_decode_queue.hpp"
#include <thread>
#include <stdexcept>
int main(){using namespace mtb::assets;DecodeQueue<int> q;std::uint64_t id=0;std::optional<int> value;
 if(q.start(0,[]{return 1;})||!q.start(7,[]{return 42;})||q.start(8,[]{return 2;}))return 1;
 auto wait=[&]{auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(std::chrono::steady_clock::now()<end){if(q.poll(id,value))return true;std::this_thread::sleep_for(std::chrono::milliseconds(1));}return false;};
 if(!wait()||id!=7||!value||*value!=42||q.busy())return 2;
 if(!q.start(9,[]()->int{throw std::runtime_error("decode");})||!wait()||id!=9||value||q.busy())return 3;
 return 0;}
