#include "../../studio_pipeline/policy.hpp"
#include <sstream>
#include <iostream>

int main(){
    using namespace mtb::agent;
    Policy model;
    std::ostringstream trace, meta;
    const auto r=play(model,271828,&trace,&meta);
    if(!r.passed || r.ticks!=847 || r.cleared!=5 || r.jumps!=5 ||
       trace.str().find("847,")==std::string::npos ||
       meta.str().find("\"passed\":true")==std::string::npos) return 1;
    int passed=0;
    for(unsigned seed=50000;seed<50128;++seed) passed+=play(model,seed).passed;
    std::cout<<passed<<"/128 courses passed\n";
    if(passed<115) return 2;
    model.values.fill(0);
    model.values.back()=-1;
    if(play(model,271828).passed) return 3;
    const std::filesystem::path file="invalid-test-policy.mtb";
    for(const auto& text:{std::string("MTBJUMP1\n1.0\n"),std::string(8200,'0')}){
        std::ofstream(file)<<text;
        bool rejected=false;
        try { Policy::load(file); } catch(const std::runtime_error&){ rejected=true; }
        std::filesystem::remove(file);
        if(!rejected) return 4;
    }
    return 0;
}
