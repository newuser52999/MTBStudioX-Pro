#include "../Source/Core/background_job.hpp"
#include <chrono>
int main(){
 mtb::BackgroundJob<int> job;
 std::optional<int> out;
 if(!job.start([]{return 42;})||job.start([]{return 0;}))return 1;
 auto wait=[&]{for(int i=0;i<500;++i){if(job.poll(out))return true;std::this_thread::sleep_for(std::chrono::milliseconds(2));}return false;};
 if(!wait()||out!=42)return 2;
 if(!job.start([]()->int{throw 1;})||!wait()||out.has_value())return 3;
 return 0;
}
