#include "../Source/Core/kokoro_async_synthesis_job.hpp"
#include <chrono>
#include <memory>
#include <thread>
using namespace mtb::audio::kokoro;
int main(){
 KokoroAsyncSynthesisJob job;
 KokoroSynthesisRequest request;request.text="hello";request.voice="af_heart";request.relative_output_path="Audio/hello.wav";
 if(job.start({},request))return 1;
 auto worker=std::make_shared<KokoroWorkerProcess>(std::filesystem::path{},std::filesystem::path{});
 if(job.start(worker,request))return 2;
 if(job.poll()!=AsyncSynthesisState::Idle)return 3;
 return 0;
}