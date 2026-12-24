#pragma once
#include "ai_knowledge_learning.hpp"
#include "../mtb_ai_intelligence.hpp"
#include <array>
#include <optional>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace mtb::ai::build_recall {

// The recorder publishes ASCII rows atomically. Read afresh on the query
// worker so a new test result is visible without reconnecting the provider.
inline std::vector<std::string> terms(std::string text) {
 for(auto& c:text)if(static_cast<unsigned char>(c)>=128)c=' ';
 auto words=intelligence_detail::tokenize_terms(text.substr(0,2048));
 static const std::unordered_set<std::string> common={
  "compile","compiler","compil","cmake","ctest","build","test","fail","failed","failure","error","warn","fix","fixed","file","cpp","hpp",
  "engine","project","source","core","windowsnext","windows","window","linux","github",
  "local","run","help","please","what","why","when","where","show","previous","last","check",
  "work","code","step","command","release","debug","job","issue","problem","with","from"};
 words.erase(std::remove_if(words.begin(),words.end(),[](const auto& term){
  return term.size()<3||common.count(term)>0;
 }),words.end());
 return words;
}

inline std::optional<v2::KnowledgeMatch> find(const std::filesystem::path& file,
                                               const std::string& prompt) {
 if(file.empty()||prompt.empty()||prompt.size()>16384)return {};
 // A creative prompt mentioning a character or a mesh is not a build question.
 const auto words=intelligence_detail::tokenize_terms(prompt.substr(0,2048));
 static const std::unordered_set<std::string> cues={
  "build","compile","compiler","compil","test","ctest","link","linker","regression",
  "crash","fail","failed","failure","error","warn","fix","fixed","debug","diagnose",
  "msvc","cmake","unavailable","broken","recovery","passed","resolved","hpp","cpp"};
 if(std::none_of(words.begin(),words.end(),[](const auto& word){
  return cues.count(word)||(word.size()>=4&&std::isdigit(static_cast<unsigned char>(word.back())));
 }))return {};
 const auto query=terms(prompt);
 if(query.empty())return {};
 std::error_code ec;
 if(!std::filesystem::is_regular_file(file,ec)||ec)return {};
 std::ifstream in(file,std::ios::binary);
 std::string bytes(512*1024+1,'\0');
 in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
 if(!in.eof()||in.bad()||in.gcount()<=0)return {};
 bytes.resize(static_cast<std::size_t>(in.gcount()));
 if(bytes.back()!='\n')return {};
 for(unsigned char c:bytes)if(c!='\n'&&c!='\t'&&(c<32||c>126))return {};
 std::istringstream rows(bytes);
 std::string line;
 if(!std::getline(rows,line)||line!="MTBBUILD 1")return {};
 std::optional<v2::KnowledgeMatch> best;
 unsigned count=0;
 while(std::getline(rows,line)){
  if(++count>256||line.size()>2048)return {};
  std::array<std::string,5> fields;
  std::istringstream row(line);
  for(auto& field:fields)if(!std::getline(row,field,'\t')||field.empty())return {};
  if(std::count(line.begin(),line.end(),'\t')!=4)return {};
  const auto& [id,title,source,keys,body]=fields;
  if(id.size()!=22||id.compare(0,6,"build:")||
     id.find_first_not_of("0123456789abcdef",6)!=std::string::npos||
     title.size()>192||source.size()>256||keys.size()>768||body.size()>768)return {};
  const auto indexed=terms(title+" "+keys);
  const auto check=terms(title);
  int score=0;
  for(const auto& q:query){
   if(std::find(indexed.begin(),indexed.end(),q)==indexed.end())continue;
   const bool diagnostic=q.size()>=4&&std::isdigit(static_cast<unsigned char>(q.back()));
   score+=(q.size()>=6||q=="msvc"||diagnostic)?3:1;
   if(std::find(check.begin(),check.end(),q)!=check.end())score+=2;
  }
  // Break equal scores in favor of a narrower recovery.
  const double rank=score+1.0/(1.0+static_cast<double>(indexed.size()));
  if(score<2||(best&&best->score>=rank))continue;
  v2::KnowledgeEntry entry{id,"shared",title,body,{},source,false,0,0};
  best=v2::KnowledgeMatch{std::move(entry),rank,"build history"};
 }
 return best;
}
} // namespace mtb::ai::build_recall
