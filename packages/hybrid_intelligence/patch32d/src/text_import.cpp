#include "mtbx/hi/text_import.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string_view>
#include <utility>
namespace mtbx::hi::knowledge {
namespace {
bool utf8_ok(std::string_view s) noexcept {
 std::size_t i=0;
 while(i<s.size()) {
  const auto c=static_cast<unsigned char>(s[i]);
  if(c<0x80u) { ++i; continue; }
  std::size_t n=0; std::uint32_t cp=0;
  if(c>=0xc2u&&c<=0xdfu) { n=2; cp=c&0x1fu; }
  else if(c>=0xe0u&&c<=0xefu) { n=3; cp=c&0x0fu; }
  else if(c>=0xf0u&&c<=0xf4u) { n=4; cp=c&0x07u; }
  else return false;
  if(n>s.size()-i) return false;
  for(std::size_t j=1;j<n;++j) {
   const auto x=static_cast<unsigned char>(s[i+j]);
   if((x&0xc0u)!=0x80u) return false;
   cp=(cp<<6u)|(x&0x3fu);
  }
  if((n==3&&cp<0x800u)||(n==4&&cp<0x10000u)||cp>0x10ffffu||
     (cp>=0xd800u&&cp<=0xdfffu)) return false;
  i+=n;
 }
 return true;
}
bool controls_ok(std::string_view s) noexcept {
 for(char raw:s) {
  const auto c=static_cast<unsigned char>(raw);
  if((c<0x20u&&c!='\n'&&c!='\r'&&c!='\t')||c==0x7fu) return false;
 }
 return true;
}
std::string_view trim(std::string_view s) noexcept {
 while(!s.empty()&&(s.front()==' '||s.front()=='\t')) s.remove_prefix(1);
 while(!s.empty()&&(s.back()==' '||s.back()=='\t'||s.back()=='\r')) s.remove_suffix(1);
 return s;
}
bool md_heading(std::string_view s) noexcept {
 s=trim(s); std::size_t n=0;
 while(n<s.size()&&s[n]=='#') ++n;
 return n>0&&n<=6&&n<s.size()&&s[n]==' ';
}
bool underline(std::string_view s) noexcept {
 s=trim(s); if(s.size()<3) return false;
 const char c=s.front(); if(c!='='&&c!='-') return false;
 return std::all_of(s.begin(),s.end(),[&](char x){return x==c;});
}
std::string title_from(std::string_view s) {
 s=trim(s); while(!s.empty()&&s.front()=='#') s.remove_prefix(1);
 s=trim(s); return std::string(s.substr(0,512));
}
std::string first_line(std::string_view s) {
 std::size_t p=0;
 while(p<s.size()) {
  auto e=s.find('\n',p); auto l=trim(s.substr(p,e==s.npos?s.size()-p:e-p));
  if(!l.empty()) return std::string(l.substr(0,512));
  if(e==s.npos) break;
  p=e+1;
 }
 return "Imported TXT section";
}
Kind classify(std::string_view s) {
 std::string lower(s);
 std::transform(lower.begin(),lower.end(),lower.begin(),
  [](unsigned char c){return static_cast<char>(std::tolower(c));});
 if(lower.find("formula")!=lower.npos||lower.find("equation")!=lower.npos) return Kind::Formula;
 if(s.find("```")!=s.npos||s.find("#include")!=s.npos||s.find("namespace ")!=s.npos) return Kind::SourceReference;
 if(lower.find("algorithm")!=lower.npos||lower.find("pseudocode")!=lower.npos||
    lower.find("complexity")!=lower.npos) return Kind::Algorithm;
 return Kind::DesignDecision;
}
struct Part { std::string heading; std::size_t begin; std::size_t end; };
}
TextImportPreview preview_txt(const std::string& id,const std::string& source,
 const std::string& input,TextImportLimits limits) {
 TextImportPreview out{}; out.document_id=id;
 if(id.empty()||id.size()>256||source.empty()||source.size()>4096||
    !limits.maximum_document_bytes||!limits.maximum_line_bytes||!limits.maximum_lines||
    !limits.maximum_sections||!limits.maximum_section_bytes) {
  out.status=TextImportStatus::InvalidInput; out.message="invalid identity, source or limits"; return out;
 }
 if(input.size()>limits.maximum_document_bytes) {
  out.status=TextImportStatus::DocumentTooLarge; out.message="document byte limit exceeded"; return out;
 }
 std::string_view s(input);
 if(s.size()>=3&&static_cast<unsigned char>(s[0])==0xefu&&
    static_cast<unsigned char>(s[1])==0xbbu&&static_cast<unsigned char>(s[2])==0xbfu) s.remove_prefix(3);
 if(!utf8_ok(s)) { out.status=TextImportStatus::InvalidUtf8; out.message="invalid UTF-8"; return out; }
 if(!controls_ok(s)) { out.status=TextImportStatus::UnsupportedControl; out.message="unsupported control byte"; return out; }
 if(trim(s).empty()) { out.status=TextImportStatus::EmptyDocument; out.message="empty text document"; return out; }
 std::vector<std::pair<std::size_t,std::size_t>> lines;
 std::size_t pos=0;
 while(pos<s.size()) {
  const auto e=s.find('\n',pos); const auto stop=e==s.npos?s.size():e;
  if(stop-pos>limits.maximum_line_bytes) { out.status=TextImportStatus::LineTooLarge; out.message="line byte limit exceeded"; return out; }
  lines.emplace_back(pos,stop);
  if(lines.size()>limits.maximum_lines) { out.status=TextImportStatus::TooManyLines; out.message="line count limit exceeded"; return out; }
  if(e==s.npos) break;
  pos=e+1;
 }
 out.lines_read=lines.size();
 std::vector<Part> parts; Part current{}; bool active=false;
 for(std::size_t i=0;i<lines.size();++i) {
  const auto [a,b]=lines[i]; const auto line=trim(s.substr(a,b-a));
  bool heading=md_heading(line); std::string title=heading?title_from(line):std::string{};
  if(!heading&&i+1<lines.size()) {
   const auto [na,nb]=lines[i+1];
   if(!line.empty()&&underline(s.substr(na,nb-na))) { heading=true; title=std::string(line); }
  }
  if(heading) {
   if(active) { current.end=a; parts.push_back(std::move(current)); }
   current=Part{std::move(title),a,0}; active=true;
  } else if(!active&&!line.empty()) {
   current=Part{std::string(line.substr(0,512)),a,0}; active=true;
  }
 }
 if(active) { current.end=s.size(); parts.push_back(std::move(current)); }
 if(parts.empty()) { out.status=TextImportStatus::EmptyDocument; out.message="no text sections"; return out; }
 if(parts.size()>limits.maximum_sections) { out.status=TextImportStatus::TooManySections; out.message="section count limit exceeded"; return out; }
 for(std::size_t i=0;i<parts.size();++i) {
  const auto& p=parts[i]; const auto raw=trim(s.substr(p.begin,p.end-p.begin));
  if(raw.empty()) continue;
  if(raw.size()>limits.maximum_section_bytes) {
   out.status=TextImportStatus::SectionTooLarge; out.message="section byte limit exceeded"; out.drafts.clear(); return out;
  }
  IntakeDraft d{};
  d.id=id+"#section-"+std::to_string(i+1);
  d.kind=classify(raw);
  d.title=p.heading.empty()?first_line(raw):p.heading;
  d.summary=first_line(raw);
  if(d.summary.size()>4096) d.summary.resize(4096);
  d.content=std::string(raw);
  d.tags={"txt-import","unverified-reference"};
  d.source_ref=source+"#section-"+std::to_string(i+1);
  d.evidence_ref="user-supplied-txt:"+id;
  out.drafts.push_back(std::move(d));
 }
 out.sections_found=out.drafts.size(); out.status=TextImportStatus::Ok;
 out.message="preview ready; each draft requires separate review and approval";
 return out;
}
const char* text_import_status_name(TextImportStatus s) noexcept {
 switch(s) {
  case TextImportStatus::Ok:return "Ok";
  case TextImportStatus::InvalidInput:return "InvalidInput";
  case TextImportStatus::InvalidUtf8:return "InvalidUtf8";
  case TextImportStatus::UnsupportedControl:return "UnsupportedControl";
  case TextImportStatus::DocumentTooLarge:return "DocumentTooLarge";
  case TextImportStatus::LineTooLarge:return "LineTooLarge";
  case TextImportStatus::TooManyLines:return "TooManyLines";
  case TextImportStatus::TooManySections:return "TooManySections";
  case TextImportStatus::SectionTooLarge:return "SectionTooLarge";
  case TextImportStatus::EmptyDocument:return "EmptyDocument";
 }
 return "InvalidInput";
}
}
