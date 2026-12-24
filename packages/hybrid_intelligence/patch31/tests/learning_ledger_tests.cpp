#include "mtbx/hi/learning_ledger.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
using namespace mtbx::hi::learning;
static Record make_record() {
 Record r{}; r.record_id="rec-001"; r.algorithm_id="solver-A"; r.algorithm_version="2";
 r.workload_id="cloth-10k"; r.platform_id="amd-uma-cpu"; r.evidence_ref="bench://run/123";
 r.outcome=Outcome::Rejected; r.artifact_state=ArtifactState::ReferenceOnly;
 r.reason="higher p95 latency"; r.lesson="retain fallback for small meshes";
 r.limitations="only tested on one workload"; r.restoration_condition="if p95 regresses";
 r.created_at_ns=123456u; r.correctness_verified=true; return r;
}
int main() {
 Record r=make_record();
 if(!valid(r)) return 1;
 const auto encoded=serialize(r);
 if(encoded.find("higher p95 latency")==std::string::npos||
    encoded.find("#")==std::string::npos||encoded.back()!='\n') return 2;
 Record bad=r; bad.lesson.clear(); if(valid(bad)) return 3;
 bad=r; bad.record_id.clear(); if(valid(bad)) return 4;
 bad=r; bad.algorithm_id=std::string("bad\0id",6); if(valid(bad)) return 5;
 bad=r; bad.schema_version=2u; if(valid(bad)) return 6;
 const std::string path="mtb_hi_learning_ledger_test.log";
 std::remove(path.c_str());
 if(append_record(path,r)!=AppendStatus::Appended) return 7;
 r.record_id="rec-002"; r.outcome=Outcome::Accepted; r.artifact_state=ArtifactState::Active;
 if(append_record(path,r)!=AppendStatus::Appended) return 8;
 std::ifstream in(path,std::ios::binary);
 const std::string contents((std::istreambuf_iterator<char>(in)),{});
 std::remove(path.c_str());
 const auto first=contents.find("rec-001");
 const auto second=contents.find("rec-002");
 if(first==std::string::npos||second==std::string::npos||second<=first) return 9;
 std::size_t lines=0; for(char c:contents) if(c=='\n') ++lines;
 if(lines!=2u) return 10;
 if(append_record("",r)!=AppendStatus::InvalidRecord) return 11;
 if(append_record("missing-directory/file.log",r)!=AppendStatus::IoError) return 12;
 std::cout<<"learning_ledger_tests: 12 checks passed\n"; return 0;
}
