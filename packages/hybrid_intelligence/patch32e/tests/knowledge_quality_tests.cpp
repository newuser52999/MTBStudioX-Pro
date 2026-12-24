#include "mtbx/hi/knowledge_quality.hpp"
#include <cmath>
#include <iostream>
#include <string>
#include <vector>
#include <utility>
using namespace mtbx::hi::knowledge;
static Entry make_entry(std::string id,std::string title,std::string content) {
 Entry e{};e.id=std::move(id);e.title=std::move(title);e.summary="deterministic solver";
 e.content=std::move(content);e.tags={"physics"};return e;
}
int main() {
 if(sha256_hex("")!="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") return 1;
 if(sha256_hex("abc")!="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") return 2;
 auto a=make_entry("a","XPBD Solver","project constraints using compliance and timestep");
 auto exact=make_entry("b","xpbd solver","PROJECT constraints using compliance and timestep");
 auto near=make_entry("c","XPBD Solver","project constraints using compliance timestep iterations");
 DedupLimits normal{};normal.near_duplicate_threshold=0.75;\n auto d=find_duplicates({a,near},exact,normal);
 if(!d.valid_input||d.matches.size()!=2||!d.matches[0].exact||d.matches[0].entry_id!="a") return 3;
 DedupLimits strict{};strict.near_duplicate_threshold=1.0;
 d=find_duplicates({a,near},exact,strict);
 if(!d.valid_input||d.matches.size()!=1||!d.matches[0].exact) return 4;
 auto invalid=find_duplicates({a},exact,DedupLimits{250000u,0u,128u,0.8});
 if(invalid.valid_input) return 5;
 std::vector<BenchmarkObservation> obs{
  {"A","small-scene","frame-time-ms",8.0,10,false,true,true,"bench:a"},
  {"B","small-scene","frame-time-ms",10.0,10,false,true,true,"bench:b"},
  {"A","large-scene","frame-time-ms",14.0,10,false,true,true,"bench:c"},
  {"B","large-scene","frame-time-ms",12.0,10,false,true,true,"bench:d"}};
 auto cmp=compare_algorithms(obs,"A","B");
 if(cmp.size()!=2||cmp[0].outcome!="A_better_on_this_workload"||
    cmp[1].outcome!="B_better_on_this_workload") return 6;
 obs[0].licence_approved=false;
 cmp=compare_algorithms(obs,"A","B");
 if(cmp[0].evidence_eligible||cmp[0].outcome!="insufficient_or_unapproved_evidence") return 7;
 obs[0].licence_approved=true;obs[0].correctness_passed=false;
 cmp=compare_algorithms(obs,"A","B");
 if(cmp[0].evidence_eligible) return 8;
 obs[0].correctness_passed=true;obs[0].higher_is_better=true;
 cmp=compare_algorithms(obs,"A","B");
 if(cmp[0].evidence_eligible) return 9;
 ComparisonLimits few{};few.minimum_samples=11;
 cmp=compare_algorithms(obs,"A","B",few);
 if(cmp[0].evidence_eligible) return 10;
 obs[0].value=std::nan("");
 cmp=compare_algorithms(obs,"A","B");
 if(cmp[0].evidence_eligible) return 11;
 std::cout<<"knowledge_quality_tests: 11 checks passed\n";
 return 0;
}
