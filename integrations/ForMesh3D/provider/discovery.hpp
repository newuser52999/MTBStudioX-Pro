#pragma once
#include "provider.hpp"
#include <cctype>
#include <string>
#include <utility>
namespace mtb::formesh {
namespace detail {
class JsonSyntax {
 const std::string& data_; std::size_t pos_=0;
 void ws(){while(pos_<data_.size() && (data_[pos_]==' '||data_[pos_]=='\r'||data_[pos_]=='\t'||data_[pos_]=='\n')) ++pos_;}
 bool literal(const char* p){for(;*p;++p) {if(pos_==data_.size()||data_[pos_++]!=*p)return false;}return true;}
 bool str(){if(pos_==data_.size()||data_[pos_++]!='"')return false;
  while(pos_<data_.size()){unsigned char c=static_cast<unsigned char>(data_[pos_++]);if(c=='"')return true;
   if(c<0x20)return false; if(c=='\\'){if(pos_==data_.size())return false;char e=data_[pos_++];
    if(e=='u'){for(int i=0;i<4;i++){if(pos_==data_.size()||!std::isxdigit(static_cast<unsigned char>(data_[pos_++])))return false;}}
    else if(e!='"'&&e!='\\'&&e!='/'&&e!='b'&&e!='f'&&e!='n'&&e!='r'&&e!='t')return false;}}
  return false;}
 bool num(){const auto start=pos_;if(data_[pos_]=='-')++pos_;if(pos_==data_.size())return false;
  if(data_[pos_]=='0')++pos_;else{if(data_[pos_]<'1'||data_[pos_]>'9')return false;while(pos_<data_.size()&&std::isdigit(static_cast<unsigned char>(data_[pos_])))++pos_;}
  if(pos_<data_.size()&&data_[pos_]=='.'){++pos_;if(pos_==data_.size()||!std::isdigit(static_cast<unsigned char>(data_[pos_])))return false;while(pos_<data_.size()&&std::isdigit(static_cast<unsigned char>(data_[pos_])))++pos_;}
  if(pos_<data_.size()&&(data_[pos_]=='e'||data_[pos_]=='E')){++pos_;if(pos_<data_.size()&&(data_[pos_]=='+'||data_[pos_]=='-'))++pos_;if(pos_==data_.size()||!std::isdigit(static_cast<unsigned char>(data_[pos_])))return false;while(pos_<data_.size()&&std::isdigit(static_cast<unsigned char>(data_[pos_])))++pos_;}
  return pos_>start;}
 bool value(unsigned depth){ws();if(depth>64||pos_==data_.size())return false;char c=data_[pos_];
  if(c=='"')return str();if(c=='t')return literal("true");if(c=='f')return literal("false");if(c=='n')return literal("null");if(c=='-'||std::isdigit(static_cast<unsigned char>(c)))return num();
  if(c=='['){++pos_;ws();if(pos_<data_.size()&&data_[pos_]==']'){++pos_;return true;}while(value(depth+1)){ws();if(pos_==data_.size())return false;if(data_[pos_]==']'){++pos_;return true;}if(data_[pos_++]!=',')return false;}return false;}
  if(c=='{'){++pos_;ws();if(pos_<data_.size()&&data_[pos_]=='}'){++pos_;return true;}while(str()){ws();if(pos_==data_.size()||data_[pos_++]!=':')return false;if(!value(depth+1))return false;ws();if(pos_==data_.size())return false;if(data_[pos_]=='}'){++pos_;return true;}if(data_[pos_++]!=',')return false;ws();}return false;}
  return false;}
 public: explicit JsonSyntax(const std::string& s):data_(s){}bool valid(){if(data_.empty()||data_.size()>2097152)return false;bool ok=value(0);ws();return ok&&pos_==data_.size();}
};
}
enum class DiscoveryStatus {Disabled,Offline,InvalidResponse,Available};
struct Discovery {DiscoveryStatus status=DiscoveryStatus::Disabled;std::string models_json;std::string features_json;};
inline Discovery discover(const Get& get,bool enabled){
 if(!enabled)return {};
 try {
  const auto health=get("http://localhost:7842/api/v1/system/health",std::chrono::milliseconds(1500));
  if(health.status!=200)return {DiscoveryStatus::Offline,{},{}};
  const auto schema=get("http://localhost:7842/openapi.json",std::chrono::milliseconds(1500));
  if(schema.status!=200||!detail::JsonSyntax(schema.body).valid())return {DiscoveryStatus::InvalidResponse,{},{}};
  const auto models=get("http://localhost:7842/api/v1/system/models",std::chrono::milliseconds(1500));
  const auto features=get("http://localhost:7842/api/v1/system/features",std::chrono::milliseconds(1500));
  if(models.status!=200||features.status!=200||!detail::JsonSyntax(models.body).valid()||!detail::JsonSyntax(features.body).valid())return {DiscoveryStatus::InvalidResponse,{},{}};
  return {DiscoveryStatus::Available,models.body,features.body};
 } catch(...) {return {DiscoveryStatus::Offline,{},{}};}
}
}
