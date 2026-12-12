#pragma once
#include "provider.hpp"
#include <curl/curl.h>
#include <memory>
#include <stdexcept>
namespace mtb::formesh {
inline Reply http_get(const std::string& url, std::chrono::milliseconds timeout) {
 if(url.rfind("http://localhost:7842/",0)!=0 || timeout.count()<=0 || timeout.count()>60000) return {};
 static const auto init=curl_global_init(CURL_GLOBAL_DEFAULT);
 if(init!=CURLE_OK) return {};
 std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> c(curl_easy_init(),curl_easy_cleanup);
 if(!c) return {};
 Reply r;
 auto write=+[](char* p,size_t s,size_t n,void* data)->size_t {
  auto& b=*static_cast<std::string*>(data); if(s && n>2097152/s) return 0; auto len=s*n; if(len>2097152-b.size()) return 0; try { b.append(p,len); } catch(...) { return 0; } return len;
 };
 curl_easy_setopt(c.get(),CURLOPT_URL,url.c_str());
 curl_easy_setopt(c.get(),CURLOPT_PROXY,"");
 curl_easy_setopt(c.get(),CURLOPT_FOLLOWLOCATION,0L);
 curl_easy_setopt(c.get(),CURLOPT_NOSIGNAL,1L);
 curl_easy_setopt(c.get(),CURLOPT_TIMEOUT_MS,static_cast<long>(timeout.count()));
 curl_easy_setopt(c.get(),CURLOPT_CONNECTTIMEOUT_MS,static_cast<long>(timeout.count()));
 curl_easy_setopt(c.get(),CURLOPT_WRITEFUNCTION,write);
 curl_easy_setopt(c.get(),CURLOPT_WRITEDATA,&r.body);
 if(curl_easy_perform(c.get())!=CURLE_OK) return {};
 long code=0; curl_easy_getinfo(c.get(),CURLINFO_RESPONSE_CODE,&code); r.status=static_cast<int>(code); return r;
}
inline Provider make_provider(bool enabled=false){return Provider(http_get,enabled);}
}
