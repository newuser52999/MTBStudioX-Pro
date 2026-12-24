#include "../../Source/Core/intelligence/automatic_learning.hpp"
#include "../../Source/Core/intelligence/gpu_live.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

namespace gpu=mtb::ai::v2::gpu;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);} while(false)

static void test_draw_identity(){
    using namespace mtb::sprites;
    using namespace std::chrono;
    VertexBatch batch;
    RenderSprite left{{1,{0,0,16,16},{0,0,1,1,1,0}},1,0,0,.5,1};
    auto right=left;
    right.texture_id=2;
    right.sprite.bounds.x=16;
    CHECK(prepare_batch(build_quads({left,right},32,16),batch));
    CHECK(batch.vertices.size()==12&&batch.ranges.size()==2);
    auto other=batch;
    CHECK(gpu::same_draw(batch,other));
    CHECK(gpu::same_vertices(batch,other)&&gpu::same_ranges(batch,other));
    other.vertices.back().x+=.01f;
    CHECK(!gpu::same_vertices(batch,other)&&gpu::same_ranges(batch,other));
    CHECK(!gpu::same_draw(batch,other));
    other=batch;
    other.vertices[4].u=0;
    CHECK(!gpu::same_vertices(batch,other));
    CHECK(!gpu::same_draw(batch,other));
    other=batch;
    std::swap(other.ranges[0].texture_id,other.ranges[1].texture_id);
    CHECK(gpu::same_vertices(batch,other)&&!gpu::same_ranges(batch,other));
    CHECK(!gpu::same_draw(batch,other));
    other=batch;
    other.ranges[0].count=3;
    CHECK(gpu::same_vertices(batch,other)&&!gpu::same_ranges(batch,other));
    CHECK(!gpu::same_draw(batch,other));
    other=batch;
    other.ranges.pop_back();
    CHECK(!gpu::same_draw(batch,other));
    other=batch;
    other.vertices.clear();
    CHECK(!gpu::same_vertices(batch,other));
    CHECK(!gpu::same_draw(batch,other));
    gpu::FrameHold hold;
    auto now=gpu::FrameHold::Clock::time_point{};
    CHECK(!hold.current(0,now));
    hold.mark(8,now);
    CHECK(hold.current(8,now+milliseconds(159)));
    CHECK(!hold.current(9,now)&&!hold.current(8,now+milliseconds(160)));
    CHECK(!hold.current(8,now-milliseconds(1)));
    hold.mark(0,now);
    CHECK(!hold.current(0,now));
    std::cout<<"PASS texture order, UV changes, geometry, draw boundaries, repaint and heartbeat\n";
}

struct ScriptedCounter {
    using time_point=std::chrono::steady_clock::time_point;
    static inline int reads=0,repeat=0,ns=0;
    static time_point now(){
        return time_point{}+std::chrono::duration_cast<time_point::duration>(
            std::chrono::nanoseconds(++reads<=repeat?0:ns));
    }
};
static void test_upload_clock(){
    using Clock=ScriptedCounter;
    const auto measure=[](int tied,int ns){
        Clock::reads=0;
        Clock::repeat=tied;
        Clock::ns=ns;
        return gpu::upload_elapsed_us<Clock>({});
    };
    CHECK(measure(0,2000)==2&&Clock::reads==1);
    CHECK(std::abs(measure(3,100)-0.1)<1e-9&&Clock::reads==4);
    CHECK(measure(8,100)==0&&Clock::reads==8);
    CHECK(measure(0,-1000)<0&&Clock::reads==1);
    std::cout<<"PASS same-tick upload timing, stalled and reversed clock rejection\n";
}

static void test_live_uploads(){
    using namespace std::chrono;
    gpu::UploadTuner tuner(false);
    auto now=gpu::UploadTuner::Clock::time_point{};
    auto sample=[&](double fresh,double reuse){
        auto choice=tuner.next(12,true,now);
        tuner.completed(choice,choice.stream?reuse:fresh);
        now+=milliseconds(16);
    };
    for(int i=0;i<57;++i)sample(100,95);
    CHECK(tuner.window().valid()&&std::string(tuner.window().preference())=="Inconclusive");
    CHECK(tuner.rounds()==1&&!tuner.streaming()); // exactly 5 percent is insufficient
    for(int i=0;i<224;++i)sample(100,88);
    CHECK(std::string(tuner.window().preference())=="Stream");
    CHECK(tuner.rounds()==2&&tuner.streaming()&&tuner.switches()==1);
    for(int i=0;i<224;++i)sample(85,120);
    CHECK(std::string(tuner.window().preference())=="Fresh");
    CHECK(tuner.rounds()==3&&!tuner.streaming()&&tuner.switches()==2);
    for(int i=0;i<400;++i){
        auto choice=tuner.next(12,true,now);
        tuner.completed(choice,std::numeric_limits<double>::quiet_NaN());
        now+=milliseconds(16);
    }
    CHECK(tuner.rounds()==3&&!tuner.streaming());
    for(int i=0;i<400;++i){
        sample(100,20);
        now+=seconds(1);
    }
    CHECK(tuner.rounds()==3&&!tuner.streaming());
    for(int i=0;i<500;++i){
        auto choice=tuner.next(i%2?12:6,true,now);
        CHECK(!choice.sample);
        tuner.completed(choice,10);
        now+=milliseconds(16);
    }
    // Six old pairs cannot choose a winner after an idle interval.
    for(auto pause:{seconds(2),seconds(-1)}){
        gpu::UploadTuner resumed(true);
        auto frame=[&](double fresh,double stream){
            auto choice=resumed.next(6,true,now);
            resumed.completed(choice,choice.stream?stream:fresh);
            now+=milliseconds(16);
        };
        for(int i=0;i<49;++i)frame(1,10);
        CHECK(!resumed.rounds()&&resumed.streaming());
        now+=pause;
        for(int i=0;i<50;++i)frame(10,1);
        CHECK(!resumed.rounds()&&resumed.streaming());
        for(int i=0;i<8;++i)frame(10,1);
        CHECK(resumed.rounds()==1&&resumed.streaming()&&!resumed.switches());
        CHECK(resumed.window().stream_wins==7);
    }
    gpu::UploadTuner warm(true);
    CHECK(!warm.next(6,false,now).stream);
    CHECK(warm.next(6,true,now).stream);
    CHECK(!warm.next(0,true,now).stream);
    std::cout<<"PASS switching both ways, strict margin, invalid samples, stale pairs and changing sizes\n";
}

static void test_live_recall(){
    namespace lab=mtb::ai::v2::automatic;
    const std::string device="test adapter";
    gpu::LiveWindow result{7,3,6,1};
    CHECK(result.valid());
    const auto record=lab::live_sample(device,result);
    lab::Store memory;
    CHECK(memory.record(record));
    CHECK(lab::live_advice(memory,device)=="Stream");
    CHECK(lab::live_advice(memory,device+" new driver").empty());
    auto altered=record;
    altered.parameters_summary="Fresh and run commands";
    lab::Store other;
    CHECK(other.record(altered)&&lab::live_advice(other,device).empty());
    result.stream_wins=8;
    CHECK(!result.valid());
    result.stream_wins=7;
    CHECK(!result.valid());
    result.fresh_wins=0;
    result.stream_us=std::numeric_limits<double>::infinity();
    CHECK(!result.valid());
    std::cout<<"PASS advisory recall, driver isolation, bounded responses and malformed observations\n";
}

static void test_stream_exclusion(){
    gpu::Health h;
    h.observe({gpu::Fault::VertexStream,gpu::Method::Original,0,"adapter"});
    gpu::Proposal p;
    h.route(p,false);
    CHECK(p.skip_stream&&!p.skip_reuse&&!p.blocked&&!h.paused());
    h.route(p,true);
    CHECK(!p.skip_stream);
    h.observe({gpu::Fault::Mismatch,gpu::Method::Half,0,"adapter"});
    h.route(p,false);
    CHECK(p.skip_stream&&p.blocked==gpu::bit(gpu::Method::Half));
    gpu::VertexTrial trial;
    trial.verified=15;
    trial.fresh.elapsed.fill(100);
    trial.stream.elapsed.fill(50);
    CHECK(!trial.complete()&&!trial.faster());
    trial.verified=16;
    CHECK(trial.complete()&&trial.faster());
    trial.stream.elapsed[0]=trial.stream.elapsed[1]=102;
    CHECK(!trial.faster());
    trial.failed=true;
    CHECK(!trial.complete());
    std::cout<<"PASS independent stream exclusion, retest routing, incomplete and noisy GPU checks\n";
}

int main(){
    try{test_upload_clock();test_draw_identity();test_live_uploads();test_live_recall();test_stream_exclusion();}
    catch(const std::exception& e){std::cerr<<"live preview check failed: "<<e.what()<<std::endl;return 1;}
}
