#include "failure_record.hpp"
#include <string>
int main(){
 using namespace mtb::knowledge;
 FailureRecord r{FailureKind::Formula,"approved export","rev1","test","wrong sign","positive","negative","fix sign","check coordinate convention","test evidence",true,true,true};
 if(!valid_failure_record(r)) return 1;
 auto t=r; t.approved_import=false; if(valid_failure_record(t)) return 2;
 t=r; t.redaction_reviewed=false; if(valid_failure_record(t)) return 3;
 t=r; t.evidence={}; if(valid_failure_record(t)) return 4;
 t=r; t.lesson={}; if(valid_failure_record(t)) return 5;
 t=r; t.kind=static_cast<FailureKind>(99); if(valid_failure_record(t)) return 6;
 std::string huge(65537,'x'); t=r; t.diagnostic=huge; if(valid_failure_record(t)) return 7;
 t=r; t.source=std::string_view("a\0b",3); if(valid_failure_record(t)) return 8;
 t=r; t.correction_validated=false; t.evidence={}; t.correction={}; if(!valid_failure_record(t)) return 9;
 return 0;
}
