#include "mtbx/hi/learning_memory.hpp"
#include <cstdio>
#include <fstream>
#include <string>
#include <cstdio>
using namespace mtbx::hi::patch07;
int main(){
    const std::string path="mtb_hi_learning_memory_test.bin";std::remove(path.c_str());
    LearningRecord r{"r-001","rendering","taa-v2","Ghosting on thin geometry","History clamp too broad",
      "Broad clamp rejects valid history under fast motion","Use motion-aware variance bounds for thin geometry",
      "benchmark-sha256:abc123","evaluator-1",0.8,0.9,4.0,3.5,true,true,true,ModelUse::TrainingCandidate};
    if(!valid_record(r)||!append_record(path,r))return 1;
    auto loaded=load_records(path);
    if(loaded.valid_records!=1u||loaded.records.size()!=1u)return 2;
    if(curated_model_records(loaded).size()!=1u)return 3;
    loaded.records[0].privacy_reviewed=false;
    if(!curated_model_records(loaded).empty())return 4;
    LearningRecord unreviewed=r;unreviewed.record_id="r-002";unreviewed.lesson_reviewed=false;
    if(!append_record(path,unreviewed))return 5;
    loaded=load_records(path);
    if(loaded.valid_records!=2u||curated_model_records(loaded).size()!=1u)return 6;
    {std::ofstream f(path,std::ios::binary|std::ios::app);f.write("bad",3);}
    loaded=load_records(path);
    if(!loaded.truncated_tail||loaded.valid_records!=2u)return 7;
    std::remove(path.c_str());
    std::puts("learning_memory_tests: 7 checks passed");return 0;
}
