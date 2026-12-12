#pragma once
#include <thread>
#include <mutex>
#include <optional>
#include <functional>
#include <utility>
namespace mtb {
template<class Result> class BackgroundJob {
 std::thread worker_;
 std::mutex mutex_;
 bool running_=false;
 std::optional<Result> result_;
public:
 BackgroundJob()=default;
 BackgroundJob(const BackgroundJob&)=delete;
 BackgroundJob& operator=(const BackgroundJob&)=delete;
 ~BackgroundJob(){if(worker_.joinable())worker_.join();}
 bool start(std::function<Result()> work){
  std::lock_guard<std::mutex> lock(mutex_);
  if(running_||worker_.joinable()||!work)return false;
  result_.reset();running_=true;
  try{worker_=std::thread([this,work=std::move(work)]{
   std::optional<Result> value;
   try{value.emplace(work());}catch(...){}
   std::lock_guard<std::mutex> lock(mutex_);
   try{result_=std::move(value);}catch(...){result_.reset();}
   running_=false;
  });}catch(...){running_=false;return false;}
  return true;
 }
 bool poll(std::optional<Result>& out){
  std::lock_guard<std::mutex> lock(mutex_);
  if(running_||!worker_.joinable())return false;
  worker_.join();out=std::move(result_);result_.reset();return true;
 }
};
}
