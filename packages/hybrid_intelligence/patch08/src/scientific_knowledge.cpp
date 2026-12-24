#include "mtbx/hi/scientific_knowledge.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
namespace mtbx::hi::patch08 {
bool valid_evidence(const Evidence& e) noexcept {
    return !e.evidence_id.empty()&&!e.source_id.empty()&&!e.content_hash.empty()&&
      std::isfinite(e.reliability)&&e.reliability>=0.0&&e.reliability<=1.0&&
      std::isfinite(e.reproducibility)&&e.reproducibility>=0.0&&e.reproducibility<=1.0&&
      static_cast<std::uint8_t>(e.method)<=static_cast<std::uint8_t>(EvidenceMethod::Anecdotal)&&
      static_cast<std::uint8_t>(e.polarity)<=static_cast<std::uint8_t>(EvidencePolarity::ContextOnly);
}
bool valid_claim(const KnowledgeClaim& c) noexcept {
    if(c.claim_id.empty()||c.domain.empty()||c.statement.empty()||c.conditions.empty())return false;
    for(const auto& e:c.evidence)if(!valid_evidence(e))return false;
    return true;
}
ClaimEvaluation evaluate_claim(const KnowledgeClaim& c,const EvaluationPolicy& p) noexcept {
    ClaimEvaluation out{};
    if(!valid_claim(c)||!std::isfinite(p.minimum_evidence_weight)||p.minimum_evidence_weight<0.0||
       !std::isfinite(p.minimum_margin)||p.minimum_margin<0.0||p.minimum_independent_sources==0u)return out;
    std::vector<std::string> support_sources,refute_sources,seen_ids;
    for(const auto& e:c.evidence){
        if(std::find(seen_ids.begin(),seen_ids.end(),e.evidence_id)!=seen_ids.end()){++out.excluded_evidence;continue;}
        seen_ids.push_back(e.evidence_id);
        if((p.require_reviewed&&!e.independently_reviewed)||
           (p.require_license_clearance&&!e.license_cleared)||
           (p.require_privacy_clearance&&!e.privacy_cleared)){++out.excluded_evidence;continue;}
        if(e.polarity==EvidencePolarity::ContextOnly){++out.excluded_evidence;continue;}
        const double weight=e.reliability*e.reproducibility;
        if(e.polarity==EvidencePolarity::Supports){
            out.support_weight+=weight;
            if(weight>0.0&&std::find(support_sources.begin(),support_sources.end(),e.source_id)==support_sources.end())
                support_sources.push_back(e.source_id);
        }else{
            out.refute_weight+=weight;
            if(weight>0.0&&std::find(refute_sources.begin(),refute_sources.end(),e.source_id)==refute_sources.end())
                refute_sources.push_back(e.source_id);
        }
    }
    out.independent_support_sources=static_cast<std::uint32_t>(support_sources.size());
    out.independent_refute_sources=static_cast<std::uint32_t>(refute_sources.size());
    const bool enough_support=out.support_weight>=p.minimum_evidence_weight&&
      out.independent_support_sources>=p.minimum_independent_sources;
    const bool enough_refute=out.refute_weight>=p.minimum_evidence_weight&&
      out.independent_refute_sources>=p.minimum_independent_sources;
    if(enough_support&&enough_refute){out.status=ClaimStatus::Contested;return out;}
    if(enough_support&&out.support_weight-out.refute_weight>=p.minimum_margin){
        out.status=ClaimStatus::Supported;return out;
    }
    if(enough_refute&&out.refute_weight-out.support_weight>=p.minimum_margin){
        out.status=ClaimStatus::Refuted;return out;
    }
    if(out.support_weight>0.0||out.refute_weight>0.0)out.status=ClaimStatus::NeedsReplication;
    return out;
}
bool eligible_for_learning(const KnowledgeClaim& c,const ClaimEvaluation& e,const EvaluationPolicy& p) noexcept {
    if(!valid_claim(c)||e.status==ClaimStatus::InsufficientEvidence||e.status==ClaimStatus::Contested||
       e.status==ClaimStatus::NeedsReplication)return false;
    if(e.status==ClaimStatus::Supported)
        return e.support_weight>=p.minimum_evidence_weight&&
          e.independent_support_sources>=p.minimum_independent_sources&&!c.lesson.empty();
    if(e.status==ClaimStatus::Refuted)
        return e.refute_weight>=p.minimum_evidence_weight&&
          e.independent_refute_sources>=p.minimum_independent_sources&&!c.lesson.empty();
    return false;
}
} // namespace mtbx::hi::patch08
