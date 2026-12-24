#include "compact_admission.hpp"
#include <array>
int main(){
 using namespace mtb::knowledge;
 const std::array<Candidate,3> c{{{1,Kind::Native,10,50,1,true},{2,Kind::LocalModel,100,80,10,true},{3,Kind::External,1,90,20,true}}};
 Request r{Mode::Hybrid,200,50,50,100,false,false,false,false};
 auto is=[&](unsigned id){auto a=admit(c,r);return a && a->id==id;};
 if(!is(1)) return 1;
 r.minimum_quality=80;
 if(!is(2)) return 2;
 r.free_bytes=149;
 if(admit(c,r)) return 3;
 r.internet=r.external_approved=r.disclosure_approved=r.cost_approved=true;
 if(!is(3)) return 4;
 r.disclosure_approved=false;
 if(admit(c,r)) return 5;
 r.mode=Mode::LocalAI; r.free_bytes=150;
 if(!is(2)) return 6;
 r.mode=Mode::Native;
 if(admit(c,r)) return 7;
 r.free_bytes=49;
 if(admit(c,r)) return 8;
 return 0;
}
