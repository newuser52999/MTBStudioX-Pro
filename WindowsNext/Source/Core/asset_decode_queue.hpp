#pragma once
#include <future>
#include <optional>
#include <chrono>
#include <utility>
#include <cstdint>
namespace mtb::assets {
template<class Image> class DecodeQueue {
 std::future<std::optional<Image>> job_;
 std::uint64_t id_=0;
public:
 bool busy()const{return job_.valid();}
 template<class Decode> bool start(std::uint64_t id,Decode decode){
 if(!id||busy())return false;
 try{job_=std::async(std::launch::async,[decode=std::move(decode)]()mutable->std::optional<Image>{try{return decode();}catch(...){return std::nullopt;}});id_=id;return true;}catch(...){return false;}
 }
 bool poll(std::uint64_t& id,std::optional<Image>& image){
 if(!busy()||job_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
 id=id_;id_=0;image.reset();
 try{auto value=job_.get();if(value)image.emplace(std::move(*value));}catch(...){image.reset();}
 return true;
 }
};
}
