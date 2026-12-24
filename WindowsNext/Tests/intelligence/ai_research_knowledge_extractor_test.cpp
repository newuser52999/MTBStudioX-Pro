#include "../../Source/Core/intelligence/ai_research_knowledge_extractor.hpp"
#include <algorithm>
#include <iostream>
#include <string>

using namespace mtb::ai::v2::research;

int main() {
 ResearchKnowledgeExtractor extractor;
 ResearchSourceContext source;
 source.source_url="https://example.org/paper";
 source.source_title="Research paper";
 source.source_publisher="Example publisher";
 source.source_version="v1";
 source.retrieved_utc="2026-12-24T00:00:00Z";
 source.provider="Qwen";
 source.model_revision="test-model";
 source.studio_scope="Shared";
 const std::string input=
   "# Sparse Attention Algorithm\n"
   "The method reduces attention work for long sequences.\n"
   "\n"
   "$$\n"
   "softmax(QK^T / sqrt(d))V\n"
   "$$\n"
   "\n"
   "```cpp\n"
   "float score = dot(q, k) * scale;\n"
   "```\n"
   "Inline equation $O(n log n)$ is a complexity note.\n";
 const auto report=extractor.extract(input,source);
 if(report.input_truncated||report.candidates.size()!=4)return 1;
 bool algorithm=false,formula=false,code=false,inline_formula=false;
 for(const auto& c:report.candidates) {
   if(c.source.source_url!=source.source_url||c.source.provider!="Qwen")return 2;
   if(c.source_offset>input.size()||c.source_length>input.size()-c.source_offset)return 3;
   if(c.body.empty()||c.fingerprint.empty())return 4;
   if(c.kind==EvidenceKind::Algorithm)algorithm=c.body.find("reduces attention")!=std::string::npos;
   if(c.kind==EvidenceKind::Formula) {
     if(c.title=="Display formula")formula=c.body.find("softmax")!=std::string::npos;
     if(c.title=="Inline formula")inline_formula=c.body=="O(n log n)";
   }
   if(c.kind==EvidenceKind::CodeExcerpt)code=c.body.find("float score")!=std::string::npos;
 }
 if(!algorithm||!formula||!code||!inline_formula)return 5;
 ResearchQuarantine quarantine;
 const auto code_it=std::find_if(report.candidates.begin(),report.candidates.end(),
   [](const auto& item){return item.kind==EvidenceKind::CodeExcerpt;});
 if(code_it==report.candidates.end())return 6;
 auto queued=to_quarantined_evidence(*code_it,"extracted:code:001");
 const auto captured=quarantine.capture(std::move(queued));
 if(!captured.accepted||captured.duplicate)return 7;
 if(quarantine.find("extracted:code:001")->state!=ReviewState::Captured)return 8;
 if(!quarantine.approved_for_studio("Game").empty())return 9;
 const std::string oversized(ResearchKnowledgeExtractor::kMaxInputBytes+1,'x');
 const auto bounded=extractor.extract(oversized,source);
 if(!bounded.input_truncated)return 10;
 const std::string mixed="```text\n$inside code$\n```\n"
                         "Price \\$5 and $x$.\n$unclosed\n$y+z$\n";
 const auto snippets=extractor.extract(mixed,source);
 if(snippets.candidates.size()!=3||snippets.candidates[1].body!="x"||
    snippets.candidates[2].body!="y+z")return 11;
 for(const auto& c:snippets.candidates)
   if(c.kind==EvidenceKind::Formula&&mixed.substr(c.source_offset,c.source_length)!=c.body)return 12;
 std::cout<<"Research extraction tests passed.\n";
 return 0;
}
