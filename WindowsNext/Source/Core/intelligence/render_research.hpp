#pragma once
#include "ai_knowledge_learning.hpp"
#include <chrono>
#include <functional>
#include <thread>
#ifdef _WIN32
#include <winhttp.h>
#endif

namespace mtb::ai::v2::render_research {
namespace fs=std::filesystem;
struct Options {
    bool online=false, apply=false;
    bool operator==(Options o) const { return online==o.online && apply==o.apply; }
};

inline Options options(const fs::path& dir) {
    std::string bytes;
    if(dir.empty()||!learning_detail::read_checked(dir/"render.cfg","MTBRENDER",bytes,128))return {};
    if(bytes=="sources+apply-v1")return {true,true};
    if(bytes=="sources-v1")return {true,false};
    if(bytes=="apply-v1")return {false,true};
    return {};
}

inline bool save(const fs::path& dir,Options choice) {
    return !dir.empty() && learning_detail::atomic_write(dir/"render.cfg",
        learning_detail::wrap("MTBRENDER",choice.online ?
            (choice.apply?"sources+apply-v1":"sources-v1") : (choice.apply?"apply-v1":"off")));
}

inline bool gpu_enabled(const fs::path& dir){
    std::string data;
    return !dir.empty()&&learning_detail::read_checked(dir/"gpu.cfg","MTBGPU",data,128)&&data=="gpu-study-v1";
}
inline bool save_gpu(const fs::path& dir,bool on){
    return !dir.empty()&&learning_detail::atomic_write(dir/"gpu.cfg",
        learning_detail::wrap("MTBGPU",on?"gpu-study-v1":"disabled"));
}

// Only these indices cross the transport boundary. No model, cache, local
// knowledge, project or clipboard value contributes to a network request.
struct Source {
    const char *id,*host,*path,*title,*anchor;
    std::string url() const {return std::string("https://")+host+path;}
};
inline constexpr Source sources[]={
    {"opencv","raw.githubusercontent.com","/opencv/opencv/4.x/modules/imgproc/include/opencv2/imgproc.hpp",
     "OpenCV INTER_AREA","resampling using pixel area relation"},
    {"w3c","www.w3.org","/TR/compositing-1/","W3C Simple alpha compositing",
     "the color values are multiplied by the alpha"},
    {"microsoft","raw.githubusercontent.com","/MicrosoftDocs/win32/docs/desktop-src/direct3dhlsl/dx-graphics-hlsl-variable-syntax.md",
     "Microsoft HLSL groupshared","Mark a variable for thread-group-shared memory for compute shaders."}
};
inline constexpr std::size_t byte_limit=512*1024;
// Keep transport failures distinct from an invalid or unrelated document.
// Never put a response body, an exception or a redirect URL in diagnostics.
struct Download {
    enum class State { Received, Unavailable, Temporary, Oversize };
    State state=State::Unavailable;
    std::string page;
    unsigned status=0;
    Download()=default;
    Download(std::string body):state(State::Received),page(std::move(body)) {}
    Download(State kind,unsigned code=0):state(kind),status(code) {}
    static Download http(unsigned code,bool retry_after) {
        const bool temporary=code==408||code==500||code==502||code==503||code==504;
        return {temporary&&!retry_after?State::Temporary:State::Unavailable,code};
    }
    std::string reason() const {
        if(status)return "HTTP "+std::to_string(status);
        if(state==State::Oversize||page.size()>byte_limit)return "response too large";
        if(state==State::Received)return "no valid excerpt";
        return state==State::Temporary?"temporary network error":"request failed";
    }
};
using Fetch=std::function<Download(unsigned,const std::atomic<bool>&)>;

#ifdef _WIN32
inline Download network_error(DWORD code) {
    switch(code){
        case WSAETIMEDOUT: // Some WinHTTP implementations surface the socket timeout directly.
        case ERROR_WINHTTP_TIMEOUT:
        case ERROR_WINHTTP_NAME_NOT_RESOLVED:
        case ERROR_WINHTTP_CANNOT_CONNECT:
        case ERROR_WINHTTP_CONNECTION_ERROR:
        case ERROR_WINHTTP_RESEND_REQUEST:
            return Download::State::Temporary;
        default:return {};
    }
}
// Borrow an already opened request. Only download() chooses a destination.
// The Windows regression test uses a loopback request and the same transfer path.
inline Download transfer(HINTERNET request,const std::atomic<bool>& cancelled) {
    DWORD flags=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION;
    if(!request||!WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof(flags))||
       cancelled)return {};
    if(!WinHttpSendRequest(request,nullptr,0,nullptr,0,0,0)||
       !WinHttpReceiveResponse(request,nullptr))return network_error(GetLastError());
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
       nullptr,&status,&size,nullptr))return network_error(GetLastError());
    if(status!=200){
        // Defer to the next user-initiated study if the server requests a delay.
        size=0;
        const bool no_delay=!WinHttpQueryHeaders(request,WINHTTP_QUERY_CUSTOM,L"Retry-After",
            nullptr,&size,nullptr)&&GetLastError()==ERROR_WINHTTP_HEADER_NOT_FOUND;
        return Download::http(status,!no_delay);
    }
    // A clean EOF can still be a truncated page. Never cache an anchor from
    // that prefix. A missing length is normal for streamed responses.
    wchar_t length[32]{};
    size=sizeof(length);
    const bool declared=WinHttpQueryHeaders(request,WINHTTP_QUERY_CONTENT_LENGTH,
        nullptr,length,&size,nullptr)!=FALSE;
    std::size_t expected=0;
    if(declared){
        if(!size)return {};
        for(wchar_t ch:std::wstring_view(length,size/sizeof(wchar_t))){
            if(ch<L'0'||ch>L'9')return {};
            expected=expected*10+static_cast<unsigned>(ch-L'0');
            if(expected>byte_limit)return Download::State::Oversize;
        }
    }else if(GetLastError()!=ERROR_WINHTTP_HEADER_NOT_FOUND)return {};
    std::string body;
    const auto start=GetTickCount64();
    while(!cancelled && GetTickCount64()-start<8000) {
        char chunk[16384];
        DWORD got=0;
        if(!WinHttpReadData(request,chunk,sizeof(chunk),&got))return network_error(GetLastError());
        if(body.size()+got>byte_limit)return Download::State::Oversize;
        if(!got){
            if(declared&&body.size()!=expected)return Download::State::Temporary;
            return body;
        }
        body.append(chunk,got);
    }
    return cancelled?Download{}:Download{Download::State::Temporary};
}

inline Download download(unsigned index,const std::atomic<bool>& cancelled) {
    if(index>=std::size(sources)||cancelled)return {};
    struct Internet {
        HINTERNET handle;
        ~Internet(){if(handle)WinHttpCloseHandle(handle);}
    };
    const auto& source=sources[index];
    auto widen=[](std::string s){return std::wstring(s.begin(),s.end());};
    Internet session{WinHttpOpen(L"MTBStudioX/2",WINHTTP_ACCESS_TYPE_NO_PROXY,
                                  WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
    if(!session.handle||!WinHttpSetTimeouts(session.handle,3000,3000,3000,4000))return {};
    Internet connection{WinHttpConnect(session.handle,widen(source.host).c_str(),
                                       INTERNET_DEFAULT_HTTPS_PORT,0)};
    if(!connection.handle)return network_error(GetLastError());
    Internet request{WinHttpOpenRequest(connection.handle,L"GET",widen(source.path).c_str(),
        nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
    return transfer(request.handle,cancelled);
}
#else
inline Download download(unsigned,const std::atomic<bool>&){return {};}
#endif

// Extract a short printable passage, never headers, scripts or whole pages.
// Even an exact topical match is untrusted data.
inline std::string extract(const Source& source,std::string_view page) {
    if(page.size()>byte_limit)return {};
    const auto begin=page.find(source.anchor);
    if(begin==std::string_view::npos)return {};
    const auto end=page.find_first_of("\n\r<>",begin);
    auto piece=page.substr(begin,std::min<std::size_t>(180,end-begin));
    if(piece.find_first_not_of(" ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.,()'-_")!=
       std::string_view::npos)return {};
    return std::string(piece);
}

struct Findings {
    std::vector<KnowledgeMatch> references;
    std::string audit;
    unsigned downloaded=0,cached=0,unavailable=0,retries=0;
    std::string missing;
    std::string summary() const {
        auto text=std::to_string(downloaded)+" downloaded, "+std::to_string(cached)+
            " cached, "+std::to_string(unavailable)+" unavailable";
        if(!missing.empty())text+=" ("+missing+")";
        if(retries)text+=" / retries "+std::to_string(retries);
        return text;
    }
};

inline Findings gather(const fs::path& dir,const std::atomic<bool>& cancelled,bool refresh,
                       const Fetch& fetch=download,std::int64_t now=std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch()).count()) {
    Findings result;
    for(unsigned i=0;i<std::size(sources);++i) {
        if(cancelled||!options(dir).online)return {};
        if(i==2&&!gpu_enabled(dir))break;
        const auto permitted=[&]{return !cancelled&&options(dir).online&&(i!=2||gpu_enabled(dir));};
        const auto& source=sources[i];
        const auto path=dir/(std::string(source.id)+".excerpt");
        std::string excerpt,payload;
        if(!refresh && learning_detail::read_checked(path,"MTBEXCERPT",payload,512)) {
            std::istringstream in(payload);
            std::int64_t stamp=0;
            std::string saved;
            if(in>>stamp>>std::quoted(saved) && stamp>0 && stamp<=now && now-stamp<86400 &&
               extract(source,saved)==saved && !saved.empty()) {
                excerpt=saved;
                ++result.cached;
            }
        }
        std::string state="cached";
        if(excerpt.empty()){
            auto request=[&]()->Download{
                try{return fetch(i,cancelled);}catch(...){return {};}
            };
            if(!permitted())return {};
            auto response=request();
            if(!permitted())return {};
            if(response.state==Download::State::Temporary){
                for(unsigned tick=0;tick<10&&!cancelled;++tick)
                    std::this_thread::sleep_for(std::chrono::milliseconds(25));
                if(!permitted())return {};
                ++result.retries;
                result.audit+=std::string(source.title)+" retry after "+response.reason()+"\r\n";
                response=request();
                if(!permitted())return {};
            }
            if(response.state==Download::State::Received)excerpt=extract(source,response.page);
            if(excerpt.empty()){
                ++result.unavailable;
                if(!result.missing.empty())result.missing+=", ";
                result.missing+=source.title;
                result.audit+=std::string(source.title)+" unavailable ("+response.reason()+")\r\n"+
                    source.url()+"\r\n";
                continue;
            }
            std::ostringstream out;
            out.imbue(std::locale::classic());
            out<<now<<" "<<std::quoted(excerpt);
            state=learning_detail::atomic_write(path,learning_detail::wrap("MTBEXCERPT",out.str())) ?
                "downloaded" : "downloaded, cache unavailable";
            ++result.downloaded;
        }
        const auto id="web:"+std::string(source.id)+":"+learning_detail::hex64(learning_detail::fnv1a64(excerpt));
        result.references.push_back({{id,"shared",source.title,excerpt,{},source.url(),false,0,0},0,{}});
        result.audit+=std::string(source.title)+" ("+state+", unverified)\r\n"+source.url()+"\r\n";
    }
    return result;
}
} // namespace mtb::ai::v2::render_research
