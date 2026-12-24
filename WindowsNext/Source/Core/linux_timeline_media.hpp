#pragma once
#include "mp4_audio_timing.hpp"
#include "soundtrack_plan.hpp"
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <functional>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace mtb::media {
struct VideoMetadata {
 unsigned width=0,height=0;
 std::uint64_t duration_ms=0;
};

namespace linux_media {
// Use argv, never a shell. Stream bounded chunks and reap the child even
// when a progress callback cancels or throws during a staged import.
template<class Consumer>
bool stream(std::vector<std::string> args,Consumer consume){
 std::vector<char*> argv;
 for(auto& arg:args)argv.push_back(arg.data());
 argv.push_back(nullptr);
 int pipefd[2];
 if(::pipe2(pipefd,O_CLOEXEC))return false;
 posix_spawn_file_actions_t actions;
 pid_t pid=-1;
 if(!posix_spawn_file_actions_init(&actions)){
  if(!posix_spawn_file_actions_adddup2(&actions,pipefd[1],STDOUT_FILENO)){
   pid_t child;
   if(!posix_spawn(&child,argv[0],&actions,nullptr,argv.data(),environ))pid=child;
  }
  posix_spawn_file_actions_destroy(&actions);
 }
 ::close(pipefd[1]);
 if(pid<0){::close(pipefd[0]);return false;}
 struct Reader {
  int fd;
  pid_t pid;
  bool finish(){
   int status=0;
   pid_t result;
   do{result=::waitpid(pid,&status,0);}while(result<0&&errno==EINTR);
   pid=-1;
   return result>0&&WIFEXITED(status)&&WEXITSTATUS(status)==0;
  }
  ~Reader(){
   ::close(fd);
   if(pid>0){::kill(pid,SIGKILL);finish();}
  }
 } reader{pipefd[0],pid};
 char buffer[8192];
 for(;;){
  const auto n=::read(reader.fd,buffer,sizeof buffer);
  if(n<0&&errno==EINTR)continue;
  if(n==0)return reader.finish();
  if(n<0||!consume(buffer,static_cast<std::size_t>(n)))return false;
 }
}
}

inline bool probe_timeline_video(const std::filesystem::path& file,VideoMetadata& result){
 if(!file.is_absolute())return false;
 std::string info;
 if(!linux_media::stream({MTB_FFPROBE,"-v","error","-protocol_whitelist","file","-f","mov",
    "-select_streams","v:0","-show_entries","stream=width,height,duration","-of","csv=p=0",file.string()},
    [&](const char* bytes,std::size_t n){if(info.size()+n>256)return false;info.append(bytes,n);return true;}))return false;
 VideoMetadata data;
 double seconds=0;
 if(std::sscanf(info.c_str(),"%u,%u,%lf",&data.width,&data.height,&seconds)!=3||
    !data.width||!data.height||!std::isfinite(seconds)||seconds<=0||seconds>86400)return false;
 data.duration_ms=static_cast<std::uint64_t>(std::llround(seconds*1000));
 bool frame=false;
 if(!data.duration_ms||!linux_media::stream({MTB_FFMPEG,"-nostdin","-v","error","-protocol_whitelist","file",
    "-f","mov","-i",file.string(),"-map","0:v:0","-frames:v","1","-vf","scale=1:1","-pix_fmt","gray",
    "-f","rawvideo","pipe:1"},[&](const char*,std::size_t n){frame=n>0;return true;})||!frame)return false;
 result=data;
 return true;
}

inline bool extract_soundtrack(const std::filesystem::path& movie,const std::filesystem::path& wav,
                               std::uint64_t end_ms,const std::function<bool(double)>& progress={},
                               const std::function<void(std::uint64_t)>& check_space={}){
 // Keep the movie time origin for delayed AAC tracks. Decode into a private
 // staging file only, and cap output at the requested source endpoint.
 constexpr unsigned rate=48000,channels=2,align=channels*2;
 const auto plan=plan_soundtrack(end_ms,rate,channels,false);
 if(!plan.frames||!movie.is_absolute()||!wav.is_absolute())return false;
 if(check_space)check_space(plan.bytes);
 std::ofstream out(wav,std::ios::binary);
 if(!out)return false;
 out.seekp(44);
 const auto limit=plan.frames*align;
 std::uint32_t size=0;
 if(!linux_media::stream({MTB_FFMPEG,"-nostdin","-v","error","-protocol_whitelist","file","-copyts",
   "-f","mov","-i",movie.string(),"-map","0:a:0","-af","aresample=48000:async=1:first_pts=0,atrim=end_sample="+
   std::to_string(plan.frames),"-ac","2","-f","s16le","pipe:1"},
   [&](const char* pcm,std::size_t n){
    if(n>limit-size||!out.write(pcm,static_cast<std::streamsize>(n)))return false;
    size+=static_cast<std::uint32_t>(n);
    if(check_space)check_space(limit-size);
    return !progress||progress(double(size)/double(limit));
   })||!size||size%align)return false;
 out.seekp(0);
 auto le=[&](std::uint32_t v,unsigned n=4){for(unsigned i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));};
 out<<"RIFF";le(size+36);out<<"WAVEfmt ";le(16);le(1,2);le(channels,2);
 le(rate);le(rate*align);le(align,2);le(16,2);out<<"data";le(size);
 out.close();
 return bool(out);
}
}
