#include "mtbx/hi/license_authority.hpp"
#include <cstdio>
#include <string>
using namespace mtbx::hi::patch04;
namespace { int checks=0, failures=0; void check(bool ok,const char* expr,int line){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %d: %s\n",line,expr);}} }
#define CHECK(x) check((x),#x,__LINE__)
static Asset valid_asset() {
    Asset a{}; a.asset_id="model.weights"; a.kind=AssetKind::ModelWeights;
    a.sha256=std::string(64,'a'); a.evidence.spdx_id="Apache-2.0";
    a.evidence.asset_sha256=a.sha256; a.evidence.evidence_uri="https://example.invalid/licence-proof";
    a.evidence.reviewer_id="reviewer-1"; a.evidence.reviewed_at_unix=100u;
    a.evidence.state=EvidenceState::Verified; a.evidence.personal_local=true;
    a.evidence.commercial_internal=true; a.evidence.commercial_redistribution=false;
    a.evidence.covers_weights=true; return a;
}
int main() {
    CHECK(is_sha256(std::string(64,'a'))); CHECK(!is_sha256("abc"));
    CHECK(!is_sha256(std::string(64,'z')));
    auto a=valid_asset();
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).allowed());
    CHECK(evaluate(a,IntendedUse::CommercialInternal,200u).allowed());
    CHECK(evaluate(a,IntendedUse::CommercialRedistribution,200u).decision==Decision::DenyUseNotGranted);
    a.evidence.state=EvidenceState::PendingReview;
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).decision==Decision::DenyUnverifiedEvidence);
    a=valid_asset();
    const char* nc_ids[]={"CC-BY-NC-1.0","CC-BY-NC-2.0","CC-BY-NC-3.0","CC-BY-NC-4.0",
                          "CC-BY-NC-SA-4.0","CC-BY-NC-ND-4.0","MIT OR CC-BY-NC-SA-4.0"};
    for (const char* id : nc_ids) {
        a.evidence.spdx_id=id;
        CHECK(evaluate(a,IntendedUse::CommercialInternal,200u).decision==Decision::DenyNonCommercial);
    }
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).allowed());
    a=valid_asset(); a.evidence.asset_sha256=std::string(64,'b');
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).decision==Decision::DenyScopeMismatch);
    a=valid_asset(); a.evidence.covers_weights=false;
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).decision==Decision::DenyScopeMismatch);
    a=valid_asset(); a.evidence.expires_at_unix=150u;
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).decision==Decision::DenyExpiredEvidence);
    a=valid_asset(); a.evidence.state=EvidenceState::Rejected;
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).decision==Decision::DenyRejectedEvidence);
    a=valid_asset(); a.evidence.spdx_id="NOASSERTION";
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).decision==Decision::DenyMissingLicense);
    a=valid_asset(); a.asset_id.clear();
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).decision==Decision::DenyMissingIdentity);
    a=valid_asset(); a.sha256="not-a-digest";
    CHECK(evaluate(a,IntendedUse::PersonalLocal,200u).decision==Decision::DenyMissingDigest);
    std::printf("license_authority_tests: %d/%d passed (%d failed)\n",checks-failures,checks,failures);
    return failures==0?0:1;
}
