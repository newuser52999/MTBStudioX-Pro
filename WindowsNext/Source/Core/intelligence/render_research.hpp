#pragma once
#include "ai_knowledge_learning.hpp"
#include <chrono>
#include <functional>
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
using Fetch=std::function<std::string(unsigned,const std::atomic<bool>&)>;

#ifdef _WIN32
inline std::string download(unsigned index,const std::atomic<bool>& cancelled) {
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
    if(!connection.handle)return {};
    Internet request{WinHttpOpenRequest(connection.handle,L"GET",widen(source.path).c_str(),
        nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE)};
    DWORD flags=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION;
    if(!request.handle||!WinHttpSetOption(request.handle,WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof(flags))||
       cancelled||!WinHttpSendRequest(request.handle,nullptr,0,nullptr,0,0,0)||
       !WinHttpReceiveResponse(request.handle,nullptr))return {};
    DWORD status=0,size=sizeof(status);
    if(!WinHttpQueryHeaders(request.handle,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
       nullptr,&status,&size,nullptr)||status!=200)return {};
    std::string body;
    const auto start=GetTickCount64();
    while(!cancelled && GetTickCount64()-start<8000) {
        char chunk[16384];
        DWORD got=0;
        if(!WinHttpReadData(request.handle,chunk,sizeof(chunk),&got)||body.size()+got>byte_limit)return {};
        if(!got)return body;
        body.append(chunk,got);
    }
    return {};
}
#else
inline std::string download(unsigned,const std::atomic<bool>&){return {};}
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
    unsigned downloaded=0,cached=0,unavailable=0;
};

inline Findings gather(const fs::path& dir,const std::atomic<bool>& cancelled,bool refresh,
                       const Fetch& fetch=download,std::int64_t now=std::chrono::duration_cast<std::chrono::seconds>(
                           std::chrono::system_clock::now().time_since_epoch()).count()) {
    Findings result;
    for(unsigned i=0;i<std::size(sources);++i) {
        if(cancelled||!options(dir).online)return {};
        if(i==2&&!gpu_enabled(dir))break;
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
            try{excerpt=extract(source,fetch(i,cancelled));}catch(...){excerpt.clear();}
            if(cancelled||!options(dir).online)return {};
            if(excerpt.empty()){
                ++result.unavailable;
                result.audit+="Unavailable: "+source.url()+"\r\n";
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
