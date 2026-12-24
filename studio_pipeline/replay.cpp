#include "course.hpp"
#include <onnxruntime_cxx_api.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>

int main(int argc,char** argv) try {
    if(argc!=4){std::cerr<<"Usage: mtb_replay model.onnx seed trace.csv\n";return 2;}
    Ort::Env env(ORT_LOGGING_LEVEL_WARNING,"mtb");
    Ort::SessionOptions opts;
    opts.SetIntraOpNumThreads(1);
    const std::filesystem::path model(argv[1]);
    Ort::Session session(env,model.c_str(),opts);
    if(session.GetInputCount()!=1||session.GetOutputCount()!=1) return 3;
    const char* in[]={"state"};
    const char* out[]={"jump_logit"};
    const std::int64_t dims[]={1,6};
    auto mem=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    auto seed=static_cast<std::uint32_t>(std::stoul(argv[2]));
    course::Game g(seed);
    std::ofstream csv(argv[3]);
    csv.exceptions(std::ios::failbit|std::ios::badbit);
    csv<<std::setprecision(12)<<"tick,x,height,vx,vy,grounded,jump,cleared,status\n";
    auto write=[&](bool jump){
        csv<<g.tick<<','<<g.body.x<<','<<-g.body.y<<','<<g.body.vx<<','<<-g.body.vy<<','
           <<g.body.grounded<<','<<jump<<','<<g.next<<','<<g.status<<'\n';
    };
    write(false);
    while(!g.status){
        bool jump=false;
        if(g.body.grounded && g.tick%6==0){
            auto state=g.observe();
            auto input=Ort::Value::CreateTensor<float>(mem,state.data(),state.size(),dims,2);
            auto result=session.Run(Ort::RunOptions{nullptr},in,&input,1,out,1);
            auto info=result[0].GetTensorTypeAndShapeInfo();
            if(info.GetElementType()!=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT || info.GetElementCount()!=1) return 3;
            const float value=*result[0].GetTensorData<float>();
            if(!std::isfinite(value)) return 3;
            jump=value>=0;
        }
        g.step(jump);write(jump);
    }
    csv.close();
    std::cout<<"C++ ONNX replay: "<<g.next<<" hurdles in "<<g.tick<<" ticks\n";
    return g.status==1 ? 0 : 1;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
