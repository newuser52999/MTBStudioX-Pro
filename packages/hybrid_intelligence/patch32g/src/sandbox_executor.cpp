#include "mtbx/hi/sandbox_executor.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <limits>
#include <string>
#if defined(__linux__)
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
namespace mtbx::hi::sandbox {
namespace {
bool safe_component(const std::string& s) {
 if(s.empty()||s.size()>4096u||s.find('\0')!=std::string::npos) return false;
 const std::filesystem::path p=std::filesystem::u8path(s);
 for(const auto& part:p) if(part=="..") return false;
 return true;
}
bool valid_limits(const Limits& l) {
 return l.timeout_ms>0u&&l.timeout_ms<=3600000u&&l.memory_bytes>=16u*1024u*1024u&&
  l.memory_bytes<=64ull*1024ull*1024ull*1024ull&&l.cpu_seconds>0u&&l.cpu_seconds<=3600u&&
  l.file_bytes>0u&&l.process_count>0u&&l.process_count<=4096u&&
  l.output_bytes>0u&&l.output_bytes<=64u*1024u*1024u;
}
#if defined(__linux__)
bool within(const std::filesystem::path& child,const std::filesystem::path& root) {
 auto c=child.begin(),r=root.begin();
 for(;r!=root.end();++r,++c) if(c==child.end()||*c!=*r) return false;
 return true;
}
bool set_limit(int resource,rlim_t value) {
 struct rlimit lim{};lim.rlim_cur=value;lim.rlim_max=value;
 return setrlimit(resource,&lim)==0;
}
void append_bounded(std::string& out,const char* data,std::size_t n,std::size_t cap,bool& overflow) {
 const auto room=out.size()<cap?cap-out.size():0u;
 const auto take=std::min(room,n);out.append(data,take);
 if(take<n) overflow=true;
}
#endif
}
Result execute(const Request& request) {
 Result result{};
 if(!safe_component(request.workspace_root)||!safe_component(request.working_directory)||
    !safe_component(request.executable_relative_path)||request.executable_relative_path.front()=='/'||
    !valid_limits(request.limits)||!request.network_disabled||!request.workspace_is_disposable||request.arguments.size()>256u) {
  result.status=Status::InvalidRequest;
  result.message="request must use bounded paths/limits and explicitly require network isolation";
  return result;
 }
 for(const auto& arg:request.arguments) if(arg.size()>32768u||arg.find('\0')!=std::string::npos) {
  result.status=Status::InvalidRequest;result.message="argument is invalid or too large";return result;
 }
#if defined(__linux__)
 namespace fs=std::filesystem;
 std::error_code ec;
 const auto root=fs::canonical(fs::u8path(request.workspace_root),ec);
 if(ec||!fs::is_directory(root)) {result.status=Status::InvalidRequest;result.message="workspace root must exist";return result;}
 const auto work=fs::canonical(root/fs::u8path(request.working_directory),ec);
 if(ec||!within(work,root)||!fs::is_directory(work)) {result.status=Status::InvalidRequest;result.message="working directory escapes workspace or does not exist";return result;}
 const auto executable=fs::canonical(root/fs::u8path(request.executable_relative_path),ec);
 if(ec||!within(executable,root)||!fs::is_regular_file(executable)) {result.status=Status::InvalidRequest;result.message="executable must be an existing file inside workspace";return result;}
 const auto bwrap=fs::path("/usr/bin/bwrap");
 if(!fs::exists(bwrap)) {result.status=Status::RuntimeUnavailable;result.message="bubblewrap (/usr/bin/bwrap) is required; no unsandboxed fallback is permitted";return result;}
 int out_pipe[2]{-1,-1},err_pipe[2]{-1,-1};
 if(pipe2(out_pipe,O_CLOEXEC|O_NONBLOCK)!=0) {
  result.status=Status::LaunchFailed;result.message="failed to create stdout pipe";return result;
 }
 if(pipe2(err_pipe,O_CLOEXEC|O_NONBLOCK)!=0) {
  close(out_pipe[0]);close(out_pipe[1]);
  result.status=Status::LaunchFailed;result.message="failed to create stderr pipe";return result;
 }
 const auto started=std::chrono::steady_clock::now();
 const pid_t pid=fork();
 if(pid<0) {
  close(out_pipe[0]);close(out_pipe[1]);close(err_pipe[0]);close(err_pipe[1]);
  result.status=Status::LaunchFailed;result.message="fork failed";return result;
 }
 if(pid==0) {
  close(out_pipe[0]);close(err_pipe[0]);
  (void)setpgid(0,0);
  (void)dup2(out_pipe[1],STDOUT_FILENO);(void)dup2(err_pipe[1],STDERR_FILENO);
  close(out_pipe[1]);close(err_pipe[1]);
  if(prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)!=0) _exit(126);
  const auto mem=static_cast<rlim_t>(request.limits.memory_bytes);
  if(!set_limit(RLIMIT_AS,mem)||!set_limit(RLIMIT_CPU,static_cast<rlim_t>(request.limits.cpu_seconds))||
     !set_limit(RLIMIT_FSIZE,static_cast<rlim_t>(request.limits.file_bytes))||
     !set_limit(RLIMIT_NOFILE,64u)||!set_limit(RLIMIT_NPROC,static_cast<rlim_t>(request.limits.process_count)))
   _exit(126);
  std::vector<std::string> args;
  args.emplace_back(bwrap.string());
  const std::vector<std::string> prefix{
   "--die-with-parent","--new-session","--unshare-all","--ro-bind","/usr","/usr",
   "--ro-bind","/bin","/bin","--ro-bind","/lib","/lib","--ro-bind","/lib64","/lib64",
   "--ro-bind","/etc/ld.so.cache","/etc/ld.so.cache","--proc","/proc","--dev","/dev",
   "--tmpfs","/tmp","--bind",root.string(),"/workspace","--chdir",
   (fs::path("/workspace")/fs::relative(work,root)).string(),"--setenv","HOME","/workspace",
   "--setenv","PATH","/usr/bin:/bin","--"};
  args.insert(args.end(),prefix.begin(),prefix.end());
  args.push_back(executable.string().replace(0,root.string().size(),"/workspace"));
  args.insert(args.end(),request.arguments.begin(),request.arguments.end());
  std::vector<char*> argv;argv.reserve(args.size()+1u);
  for(auto& a:args) { argv.push_back(a.data()); }\n  argv.push_back(nullptr);
  char env_path[]="PATH=/usr/bin:/bin";char env_home[]="HOME=/workspace";char env_lang[]="LANG=C";
  char* envp[]{env_path,env_home,env_lang,nullptr};
  execve(bwrap.c_str(),argv.data(),envp);
  _exit(errno==ENOENT?127:126);
 }
 close(out_pipe[1]);close(err_pipe[1]);(void)setpgid(pid,pid);
 int wait_status=0;bool exited=false,out_eof=false,err_eof=false,overflow=false;
 while(!exited||!out_eof||!err_eof) {
  const auto now=std::chrono::steady_clock::now();
  const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(now-started).count();
  if(!exited&&static_cast<std::uint64_t>(elapsed)>=request.limits.timeout_ms) {
   (void)kill(-pid,SIGKILL);(void)kill(pid,SIGKILL);result.status=Status::TimedOut;
  }
  struct pollfd fds[2]{{out_pipe[0],POLLIN|POLLHUP,0},{err_pipe[0],POLLIN|POLLHUP,0}};
  (void)poll(fds,2,20);
  char buffer[4096];
  for(int i=0;i<2;++i) {
   const int fd=i==0?out_pipe[0]:err_pipe[0];bool& eof=i==0?out_eof:err_eof;
   if(eof) continue;
   for(;;) {
    const auto n=read(fd,buffer,sizeof(buffer));
    if(n>0) append_bounded(i==0?result.standard_output:result.standard_error,buffer,static_cast<std::size_t>(n),request.limits.output_bytes,overflow);
    else if(n==0){eof=true;close(fd);break;}
    else {if(errno==EINTR)continue;if(errno==EAGAIN||errno==EWOULDBLOCK)break;eof=true;close(fd);break;}
   }
  }
  if(overflow&&!exited) {(void)kill(-pid,SIGKILL);result.status=Status::OutputLimitExceeded;}
  if(!exited) {
   const auto w=waitpid(pid,&wait_status,WNOHANG);
   if(w==pid) exited=true;
   else if(w<0&&errno!=EINTR) {exited=true;result.status=Status::LaunchFailed;}
  }
 }
 if(!exited) (void)waitpid(pid,&wait_status,0);
 const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
 result.elapsed_ms=static_cast<std::uint64_t>(std::max<std::int64_t>(0,elapsed));
 if(result.status==Status::InvalidRequest) {
  if(WIFEXITED(wait_status)) {result.exit_code=WEXITSTATUS(wait_status);result.status=result.exit_code==0?Status::Completed:Status::LaunchFailed;}
  else if(WIFSIGNALED(wait_status)){result.exit_code=128+WTERMSIG(wait_status);result.status=Status::ResourceLimitExceeded;}
 }
 if(overflow&&result.status==Status::Completed)result.status=Status::OutputLimitExceeded;
 result.message=result.status==Status::Completed?"sandboxed process completed":
  result.status==Status::TimedOut?"execution time limit exceeded":
  result.status==Status::OutputLimitExceeded?"captured output limit exceeded":
  "sandboxed process did not complete successfully";
 return result;
#else
 result.status=Status::PlatformUnsupported;
 result.message="this build has no verified OS sandbox backend; refusing unsandboxed execution";
 return result;
#endif
}
const char* status_name(Status s) noexcept {
 switch(s){case Status::Completed:return "Completed";case Status::InvalidRequest:return "InvalidRequest";
 case Status::RuntimeUnavailable:return "RuntimeUnavailable";case Status::IsolationUnavailable:return "IsolationUnavailable";
 case Status::LaunchFailed:return "LaunchFailed";case Status::TimedOut:return "TimedOut";
 case Status::ResourceLimitExceeded:return "ResourceLimitExceeded";case Status::OutputLimitExceeded:return "OutputLimitExceeded";
 case Status::Cancelled:return "Cancelled";case Status::PlatformUnsupported:return "PlatformUnsupported";}
 return "InvalidRequest";
}
}
