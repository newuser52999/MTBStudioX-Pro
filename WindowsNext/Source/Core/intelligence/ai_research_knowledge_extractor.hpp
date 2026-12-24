#pragma once
// Deterministic extraction of research references. No truth/licence decisions and no code execution.
#include "ai_research_quarantine.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mtb::ai::v2::research {
struct ResearchSourceContext {
 std::string source_url, source_title, source_publisher, source_version, retrieved_utc;
 std::string source_content_sha256, licence_spdx, licence_evidence_url, licence_evidence_sha256;
 std::string provider, model_revision, studio_scope = "Shared";
};
struct ExtractedResearchCandidate {
 EvidenceKind kind = EvidenceKind::Explanation;
 std::string title, body;
 std::size_t source_offset=0, source_length=0;
 std::string fingerprint;
 ResearchSourceContext source;
};
struct ExtractionReport {
 std::vector<ExtractedResearchCandidate> candidates;
 std::size_t rejected_oversize=0, rejected_empty=0, rejected_limit=0;
 bool input_truncated=false;
};
inline ResearchEvidence to_quarantined_evidence(
    const ExtractedResearchCandidate& candidate, std::string record_id) {
 ResearchEvidence evidence;
 evidence.id=std::move(record_id);
 evidence.title=candidate.title;
 evidence.body=candidate.body;
 evidence.kind=candidate.kind;
 evidence.studio_scope=candidate.source.studio_scope;
 evidence.source_url=candidate.source.source_url;
 evidence.source_title=candidate.source.source_title;
 evidence.source_publisher=candidate.source.source_publisher;
 evidence.source_version=candidate.source.source_version;
 evidence.retrieved_utc=candidate.source.retrieved_utc;
 evidence.source_content_sha256=candidate.source.source_content_sha256;
 evidence.licence_spdx=candidate.source.licence_spdx;
 evidence.licence_evidence_url=candidate.source.licence_evidence_url;
 evidence.licence_evidence_sha256=candidate.source.licence_evidence_sha256;
 evidence.provider=candidate.source.provider;
 evidence.model_revision=candidate.source.model_revision;
 evidence.evidence_notes="Extracted deterministically from source byte range " +
   std::to_string(candidate.source_offset) + " length " +
   std::to_string(candidate.source_length) + "; extractor fingerprint=" +
   candidate.fingerprint + ". Requires independent provenance/licence review.";
 return evidence;
}

class ResearchKnowledgeExtractor final {
public:
 static constexpr std::size_t kMaxInputBytes=1024u*1024u, kMaxCandidates=256,
   kMaxCandidateBytes=64u*1024u, kMaxTitleBytes=512;
private:
 static std::size_t line_end(std::string_view s,std::size_t p) {
   auto n=s.find('\n',p); return n==std::string_view::npos?s.size():n;
 }
 static std::string trim(std::string_view s) {
   while(!s.empty()&&(s.front()==' '||s.front()=='\t'||s.front()=='\r'||s.front()=='\n'))s.remove_prefix(1);
   while(!s.empty()&&(s.back()==' '||s.back()=='\t'||s.back()=='\r'||s.back()=='\n'))s.remove_suffix(1);
   return std::string(s);
 }
 static std::string hash(std::string_view s) {
   std::uint64_t h=14695981039346656037ull;
   for(unsigned char c:s){h^=c;h*=1099511628211ull;}
   static constexpr char d[]="0123456789abcdef"; std::string out(16,'0');
   for(int i=15;i>=0;--i){out[static_cast<std::size_t>(i)]=d[h&15u];h>>=4u;} return out;
 }
 static bool algorithm_heading(std::string_view s) {
   std::string l; l.reserve(s.size());
   for(unsigned char c:s)l.push_back(c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):static_cast<char>(c));
   return l.find("algorithm")!=std::string::npos||l.find("pseudocode")!=std::string::npos||
     l.find("method")!=std::string::npos||l.find("approach")!=std::string::npos||
     l.find("complexity")!=std::string::npos;
 }
 static void add(ExtractionReport& r,EvidenceKind kind,std::string title,std::string body,
                 std::size_t offset,std::size_t length,const ResearchSourceContext& source) {
   if(r.candidates.size()>=kMaxCandidates){++r.rejected_limit;return;}
   if(body.empty()){++r.rejected_empty;return;}
   if(body.size()>kMaxCandidateBytes||title.size()>kMaxTitleBytes){++r.rejected_oversize;return;}
   ExtractedResearchCandidate c; c.kind=kind;c.title=title.empty()?"Extracted research":std::move(title);
   c.body=std::move(body);c.source_offset=offset;c.source_length=length;c.fingerprint=hash(c.body);
   c.source=source;r.candidates.push_back(std::move(c));
 }
public:
 ExtractionReport extract(std::string_view input,const ResearchSourceContext& source) const {
   ExtractionReport r;
   if(input.size()>kMaxInputBytes){input=input.substr(0,kMaxInputBytes);r.input_truncated=true;}
   std::size_t p=0;
   while(p<input.size()) {
     auto e=line_end(input,p);auto line=trim(input.substr(p,e-p));
     if(line.size()>=3&&line.substr(0,3)=="```") {
       auto lang=trim(std::string_view(line).substr(3));auto start=e<input.size()?e+1:e;
       auto q=start,close=input.size();bool found=false;
       while(q<input.size()){auto z=line_end(input,q);if(trim(input.substr(q,z-q)).substr(0,3)=="```"){close=q;p=z<input.size()?z+1:z;found=true;break;}q=z<input.size()?z+1:z;}
       if(!found){++r.rejected_empty;break;}
       add(r,EvidenceKind::CodeExcerpt,lang.empty()?"Code excerpt":"Code excerpt ("+lang+")",
           trim(input.substr(start,close-start)),start,close-start,source);continue;
     }
     if(line=="$$"||line=="\\[") {
       const std::string closing=line=="$$"?"$$":"\\]";
       auto start=e<input.size()?e+1:e;auto q=start,close=input.size();bool found=false;
       while(q<input.size()){auto z=line_end(input,q);if(trim(input.substr(q,z-q))==closing){close=q;p=z<input.size()?z+1:z;found=true;break;}q=z<input.size()?z+1:z;}
       if(!found){++r.rejected_empty;break;}
       add(r,EvidenceKind::Formula,"Display formula",trim(input.substr(start,close-start)),start,close-start,source);continue;
     }
     // Parse inline math only on ordinary lines outside fenced blocks.
     const auto text=input.substr(p,e-p);
     std::size_t open=std::string_view::npos;
     for(std::size_t i=0;i<text.size();++i){
       if(text[i]=='\\'&&i+1<text.size()){++i;continue;}
       if(text[i]!='$')continue;
       if(i+1<text.size()&&text[i+1]=='$'){open=std::string_view::npos;++i;continue;}
       if(open==std::string_view::npos){open=i;continue;}
       const auto length=i-open-1;
       if(length>0&&length<=2048)
         add(r,EvidenceKind::Formula,"Inline formula",trim(text.substr(open+1,length)),p+open+1,length,source);
       open=std::string_view::npos;
     }
     p=e<input.size()?e+1:e;
   }
   p=0;
   while(p<input.size()) {
     auto e=line_end(input,p);auto line=trim(input.substr(p,e-p));std::size_t n=0;
     while(n<line.size()&&line[n]=='#')++n;
     if(n>0&&n<=6&&n<line.size()&&line[n]==' ') {
       auto title=trim(std::string_view(line).substr(n+1));auto start=e<input.size()?e+1:e;
       auto end=start;
       while(end<input.size()){auto z=line_end(input,end);auto next=trim(input.substr(end,z-end));std::size_t k=0;
         while(k<next.size()&&next[k]=='#')++k;
         if(k>0&&k<=6&&k<next.size()&&next[k]==' ')break;
         end=z<input.size()?z+1:z;}
       if(algorithm_heading(title)&&start<end)
         add(r,EvidenceKind::Algorithm,title,trim(input.substr(start,end-start)),start,end-start,source);
     }
     p=e<input.size()?e+1:e;
   }
   return r;
 }
};
} // namespace mtb::ai::v2::research
