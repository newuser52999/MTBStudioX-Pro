#include "mtbx/hi/knowledge_retrieval.hpp"
#include <iostream>
#include <vector>
using namespace mtbx::hi::knowledge;
static Entry entry(std::string id,std::string title,std::vector<std::string> tags) {
 Entry e{}; e.id=std::move(id); e.title=std::move(title); e.summary="deterministic CPU implementation";
 e.content="fixed timestep simulation and benchmark evidence"; e.tags=std::move(tags);
 e.trust=Trust::Verified; e.license=LicenseState::Approved; e.correctness_passed=true;
 e.evidence_ref="evidence://test"; return e;
}
int main() {
 std::vector<Entry> db;
 db.push_back(entry("physics-01","Rigid body impulse solver",{"physics","simulation"}));
 db.push_back(entry("render-01","Temporal upscaling",{"graphics","rendering"}));
 db.push_back(entry("ai-01","Behavior tree planner",{"ai","pathfinding"}));
 Query q{}; q.text="physics simulation"; auto r=search(db,q);
 if(r.hits.empty()||db[r.hits[0].entry_index].id!="physics-01") return 1;
 q={}; q.tags={"graphics"}; r=search(db,q);
 if(r.hits.size()!=1u||db[r.hits[0].entry_index].id!="render-01") return 2;
 q={}; q.text="planner"; q.require_verified=true; r=search(db,q);
 if(r.hits.size()!=1u||db[r.hits[0].entry_index].id!="ai-01") return 3;
 q={}; q.text="physics"; q.require_reviewed=true; db[0].trust=Trust::Unverified;
 r=search(db,q); if(!r.hits.empty()||r.filtered_count!=3u) return 4;
 db[0].trust=Trust::Verified; q.require_approved_license=true;
 db[0].license=LicenseState::Unknown; r=search(db,q); if(!r.hits.empty()) return 5;
 db[0].license=LicenseState::Approved; q.require_correctness=true;
 db[0].correctness_passed=false; r=search(db,q); if(!r.hits.empty()) return 6;
 db[0].correctness_passed=true; db[0].retired=true; q.include_retired=false;
 r=search(db,q); if(!r.hits.empty()) return 7;
 q.include_retired=true; r=search(db,q); if(r.hits.size()!=1u) return 8;
 q.max_results=0u; r=search(db,q); if(!r.hits.empty()) return 9;
 q.max_results=10u; q.text=""; q.tags={"physics","simulation"};
 db[0].retired=false; r=search(db,q);
 if(r.hits.size()!=1u||r.hits[0].score<=0.0) return 10;
 Entry invalid{}; if(valid(invalid)) return 11;
 q={}; r=search(db,q); if(!r.hits.empty()) return 12;
 std::vector<Entry> ties;
 ties.push_back(entry("zeta","common algorithm",{"shared"}));
 ties.push_back(entry("alpha","common algorithm",{"shared"}));
 q.text="common"; r=search(ties,q);
 if(r.hits.size()!=2u||ties[r.hits[0].entry_index].id!="alpha") return 13;
 q.max_results=1u; r=search(ties,q); if(r.hits.size()!=1u) return 14;
 std::cout<<"knowledge_retrieval_tests: 14 checks passed\n"; return 0;
}
