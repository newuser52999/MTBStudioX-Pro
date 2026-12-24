#include "mtbx/hi/knowledge_retrieval.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>
#include <unordered_set>
namespace mtbx::hi::knowledge {
namespace {
std::vector<std::string> tokens(std::string_view text) {
 std::vector<std::string> out;
 std::string token;
 for(unsigned char raw:text) {
  const char c=static_cast<char>(std::tolower(raw));
  if(std::isalnum(static_cast<unsigned char>(c))!=0) token.push_back(c);
  else if(!token.empty()) { out.push_back(token); token.clear(); }
 }
 if(!token.empty()) out.push_back(token);
 std::sort(out.begin(),out.end());
 out.erase(std::unique(out.begin(),out.end()),out.end());
 return out;
}
bool contains_tag(const Entry& e,const std::string& tag) {
 return std::any_of(e.tags.begin(),e.tags.end(),[&](const std::string& t){return tokens(t)==tokens(tag);});
}
double overlap_score(const std::vector<std::string>& q,const std::vector<std::string>& d) {
 if(q.empty()||d.empty()) return 0.0;
 std::size_t common=0u;
 for(const auto& term:q)
  if(std::binary_search(d.begin(),d.end(),term)) ++common;
 const double denominator=static_cast<double>(q.size()+d.size());
 return denominator>0.0?(2.0*static_cast<double>(common)/denominator):0.0;
}
}
bool valid(const Entry& e) noexcept {
 const auto kind=static_cast<unsigned int>(e.kind);
 const auto trust=static_cast<unsigned int>(e.trust);
 const auto license=static_cast<unsigned int>(e.license);
 return !e.id.empty()&&!e.title.empty()&&!e.summary.empty()&&
  kind<=static_cast<unsigned int>(Kind::DesignDecision)&&
  trust<=static_cast<unsigned int>(Trust::Verified)&&
  license<=static_cast<unsigned int>(LicenseState::Incompatible);
}
SearchResult search(const std::vector<Entry>& entries,const Query& query) {
 SearchResult result{};
 const auto query_terms=tokens(query.text);
 std::vector<std::string> normalized_tags;
 for(const auto& tag:query.tags) {
  auto t=tokens(tag); normalized_tags.insert(normalized_tags.end(),t.begin(),t.end());
 }
 std::sort(normalized_tags.begin(),normalized_tags.end());
 normalized_tags.erase(std::unique(normalized_tags.begin(),normalized_tags.end()),normalized_tags.end());
 for(std::size_t i=0;i<entries.size();++i) {
  const auto& e=entries[i];
  if(!valid(e)) { ++result.filtered_count; continue; }
  if(e.retired&&!query.include_retired) { ++result.filtered_count; continue; }
  if(query.require_reviewed&&e.trust<Trust::Reviewed) { ++result.filtered_count; continue; }
  if(query.require_verified&&e.trust!=Trust::Verified) { ++result.filtered_count; continue; }
  if(query.require_approved_license&&e.license!=LicenseState::Approved) { ++result.filtered_count; continue; }
  if(query.require_correctness&&!e.correctness_passed) { ++result.filtered_count; continue; }
  const std::string document=e.title+" "+e.summary+" "+e.content;
  const auto doc_terms=tokens(document);
  double score=overlap_score(query_terms,doc_terms);
  std::size_t tag_matches=0u;
  for(const auto& tag:query.tags) if(contains_tag(e,tag)) ++tag_matches;
  if(!query.tags.empty())
   score+=0.25*(static_cast<double>(tag_matches)/static_cast<double>(query.tags.size()));
  if(query.text.empty()&&query.tags.empty()) score=0.0;
  if(score>0.0) result.hits.push_back({i,score});
 }
 std::sort(result.hits.begin(),result.hits.end(),[&](const Hit& a,const Hit& b) {
  if(a.score!=b.score) return a.score>b.score;
  return entries[a.entry_index].id<entries[b.entry_index].id;
 });
 if(query.max_results<result.hits.size()) result.hits.resize(query.max_results);
 return result;
}
} // namespace mtbx::hi::knowledge
