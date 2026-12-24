// Windows only. Real WinHTTP, isolated IPv4 loopback, no external requests.
#include <winsock2.h>
#include "../../Source/Core/intelligence/render_research.hpp"
#include <iostream>

namespace {
namespace web=mtb::ai::v2::render_research;
using Download=web::Download;
using State=Download::State;
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
namespace fs=std::filesystem;
struct Socket {
    SOCKET value;
    ~Socket(){if(value!=INVALID_SOCKET)closesocket(value);}
};
struct Internet {
    HINTERNET value;
    ~Internet(){if(value)WinHttpCloseHandle(value);}
};

struct Reply {
    std::string bytes;
    bool stall=false;
};

// The peer sends one response, then closes or stalls until WinHTTP times out.
// Each attempt gets a separate ephemeral port and a new session.
Download exchange(const Reply& reply,const std::atomic<bool>& cancelled,bool& served){
    Socket listener{socket(AF_INET,SOCK_STREAM,IPPROTO_TCP)};
    sockaddr_in addr{};
    addr.sin_family=AF_INET;
    addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    int len=sizeof(addr);
    if(bind(listener.value,reinterpret_cast<sockaddr*>(&addr),len)!=0||
       listen(listener.value,1)!=0||
       getsockname(listener.value,reinterpret_cast<sockaddr*>(&addr),&len)!=0)return {};
    Internet session{WinHttpOpen(L"MTB test",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,0)};
    if(!session.value||!WinHttpSetTimeouts(session.value,2000,2000,2000,reply.stall?400:3000))return {};
    Internet connection{WinHttpConnect(session.value,L"127.0.0.1",ntohs(addr.sin_port),0)};
    if(!connection.value)return {};
    Internet request{WinHttpOpenRequest(connection.value,L"GET",L"/fixture",nullptr,nullptr,nullptr,0)};
    if(!request.value)return {};
    std::atomic<bool> done{false};
    std::thread peer([&]{
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(listener.value,&readable);
        timeval wait{4,0};
        if(select(0,&readable,nullptr,nullptr,&wait)!=1)return;
        Socket client{accept(listener.value,nullptr,nullptr)};
        DWORD limit=3000;
        if(setsockopt(client.value,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&limit),sizeof(limit)))return;
        std::string line;
        while(line.size()<8192&&line.find("\r\n\r\n")==std::string::npos){
            char data[1024];
            int count=recv(client.value,data,sizeof(data),0);
            if(count<=0)return;
            line.append(data,count);
        }
        if(line.find("GET /fixture HTTP/")!=0)return;
        for(std::size_t i=0;i<reply.bytes.size();){
            int n=send(client.value,reply.bytes.data()+i,static_cast<int>(reply.bytes.size()-i),0);
            if(n<=0)return;
            i+=n;
        }
        if(reply.stall){
            auto deadline=Clock::now()+6s;
            while(!done&&Clock::now()<deadline)std::this_thread::sleep_for(10ms);
            if(!done)return;
        }
        served=true;
        shutdown(client.value,SD_SEND);
    });
    auto result=web::transfer(request.value,cancelled);
    done=true;
    peer.join();
    return result;
}

#define REQUIRE(x) do {if(!(x)){std::cerr<<"WinHTTP check failed on line "<<__LINE__<<": " #x "\n";return 1;}}while(false)
int scenarios(){
    const auto dir=fs::temp_directory_path()/("mtb-http-"+std::to_string(GetCurrentProcessId())+
        "-"+std::to_string(Clock::now().time_since_epoch().count()));
    REQUIRE(fs::create_directory(dir));
    struct Cleanup {
        fs::path root;
        ~Cleanup(){std::error_code ec;fs::remove_all(root,ec);}
    } cleanup{dir};
    REQUIRE(web::save(dir,{true,false})&&web::save_gpu(dir,true));
    const std::string text=web::sources[2].anchor;
    const std::string ok="HTTP/1.1 200 OK\r\nConnection: close\r\n";
    auto length=[&](std::size_t n){return ok+"Content-Length: "+std::to_string(n)+"\r\n\r\n";};
    const Reply good{length(text.size())+text};
    const Reply busy{"HTTP/1.1 503 Busy\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"};
    const Reply later{"HTTP/1.1 503 Busy\r\nRetry-After: 60\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"};
    const Reply cut{length(text.size()+25)+text};
    const Reply stall{length(text.size()),true};
    const auto cache=dir/"microsoft.excerpt";
    std::atomic<bool> cancelled{false};
    auto check=[&](const char* name,const Reply& first,State expected,const Reply* retry,bool success){
        unsigned calls=0;
        bool valid=true;
        Clock::time_point finished;
        auto result=web::gather(dir,cancelled,true,[&](unsigned i,const auto& stop)->Download{
            if(i!=2)return std::string(web::sources[i].anchor);
            ++calls;
            if(calls>2||(calls==2&&!retry)){valid=false;return {};}
            auto start=Clock::now();
            if(calls==2&&start-finished<200ms)valid=false;
            bool served=false;
            auto response=exchange(calls==1?first:*retry,stop,served);
            finished=Clock::now();
            if(!served||(calls==1&&response.state!=expected))valid=false;
            if(calls==1&&first.stall&&finished-start<250ms)valid=false;
            std::cout<<name<<" attempt "<<calls<<" "<<(response.state==State::Received?"received":response.reason())<<"\n";
            return response;
        });
        REQUIRE(valid&&calls==(retry?2u:1u)&&result.retries==calls-1);
        REQUIRE(result.references.size()==(success?3u:2u)&&result.unavailable==(success?0u:1u));
        REQUIRE(fs::exists(cache)==success);
        if(success){
            REQUIRE(!result.references.back().entry.verified);
            REQUIRE(fs::remove(cache));
        }
        std::cout<<"PASS WinHTTP "<<name<<"\n";
        return 0;
    };
    REQUIRE(!check("503 recovery",busy,State::Temporary,&good,true));
    REQUIRE(!check("Retry-After",later,State::Unavailable,nullptr,false));
    REQUIRE(!check("receive timeout",stall,State::Temporary,&good,true));
    REQUIRE(!check("truncated HLSL",cut,State::Temporary,&cut,false));
    REQUIRE(!check("oversized declaration",{length(web::byte_limit+1)},State::Oversize,nullptr,false));
    REQUIRE(!check("no declared length",{ok+"\r\n"+text},State::Received,nullptr,true));
    std::ostringstream chunk;
    chunk<<ok<<"Transfer-Encoding: chunked\r\n\r\n"<<std::hex<<text.size()<<"\r\n"<<text<<"\r\n0\r\n\r\n";
    REQUIRE(!check("chunked body",{chunk.str()},State::Received,nullptr,true));

    // A failed forced refresh must neither cite the old entry as new nor
    // destroy it. The next ordinary study should reuse the original text.
    auto seed=[](unsigned i,const auto&){return std::string(web::sources[i].anchor)+" old";};
    REQUIRE(web::gather(dir,cancelled,true,seed).downloaded==3);
    unsigned served=0;
    auto failed=web::gather(dir,cancelled,true,[&](unsigned i,const auto& stop)->Download{
        if(i!=2)return seed(i,stop);
        bool sent=false;
        auto result=exchange(cut,stop,sent);
        if(sent)++served;
        return result;
    });
    REQUIRE(served==2&&failed.retries==1&&failed.unavailable==1&&failed.references.size()==2);
    auto cached=web::gather(dir,cancelled,false,web::Fetch{});
    REQUIRE(cached.cached==3&&cached.references.size()==3);
    REQUIRE(cached.references.back().entry.content==text+" old"&&!cached.references.back().entry.verified);
    std::cout<<"PASS WinHTTP retained earlier unverified cache after failed refresh\n";
    return 0;
}
} // namespace

int research_http_test(){
    WSADATA data{};
    REQUIRE(WSAStartup(MAKEWORD(2,2),&data)==0);
    int result=scenarios();
    WSACleanup();
    return result;
}
