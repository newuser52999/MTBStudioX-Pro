#pragma once
#include "gpu_experiment.hpp"

namespace mtb::ai::v2::gpu {
// A negative cache only. An empty or cleared mask can never activate a
// shader. The live device must still run and verify each fresh pipeline.
inline const char* diagnosis(Fault kind){
    switch(kind){
    case Fault::VertexStream:return "Vertex upload reuse failed validation or mapping";
    case Fault::Reuse:return "Repeated resize working set failed verification";
    case Fault::Setup:return "DX12 resource setup unavailable";
    case Fault::Budget:return "Local video memory budget too low";
    case Fault::Allocation:return "DX12 buffer allocation or staging failed";
    case Fault::Dispatch:return "DX12 execution or readback failed";
    case Fault::DeviceLost:return "DX12 device removed or reset";
    case Fault::Preview:return "DX12 preview recording failed";
    case Fault::Mismatch:return "Reference or replay mismatch";
    case Fault::Compile:return "Shader compilation or pipeline creation failed";
    default:return "No GPU failure";
    }
}
struct Incident {
    Fault kind=Fault::None;
    Method method=Method::Original;
    unsigned width=0;
    std::string device;
    bool preview_upload=false,vertex_upload=false;
    bool transient()const{return kind==Fault::Budget||kind==Fault::Allocation;}
    explicit operator bool()const{return kind!=Fault::None&&!device.empty();}
    std::string summary()const{
        std::string label=vertex_upload?"Preview vertices":preview_upload?"Preview texture":kind==Fault::VertexStream?"Live preview":kind==Fault::Reuse?"Buffer reuse":kind==Fault::DeviceLost?"Adapter":name(method);
        if(method==Method::Tiled)label+=" "+std::to_string(width)+"x8";
        return label+" - "+diagnosis(kind);
    }
};
constexpr unsigned wide_bit=1u<<6,device_bit=1u<<7,reuse_bit=1u<<8,stream_bit=1u<<9;
constexpr unsigned kernels=bit(Method::Area)|bit(Method::Direct)|bit(Method::Tiled)|
    bit(Method::Quad)|bit(Method::Half);
constexpr unsigned key_bit(Method method,unsigned width){
    return method==Method::Tiled&&width==16?wide_bit:(kernels&bit(method));
}
struct Health {
    unsigned mask=0;
    std::uint64_t revision=0;
    bool damaged=false;
    bool paused()const{return damaged||(mask&device_bit);}
    bool same(const Health& h)const{
        return mask==h.mask&&revision==h.revision&&damaged==h.damaged;
    }
    unsigned excluded(unsigned width)const{
        if(paused())return kernels;
        unsigned filtered=mask&kernels&~bit(Method::Tiled);
        return filtered|((mask&key_bit(Method::Tiled,width))?bit(Method::Tiled):0u);
    }
    void route(Proposal& proposal,bool retest)const{
        proposal.skip_stream=!retest&&(mask&stream_bit);
        proposal.skip_reuse=!retest&&(mask&reuse_bit);
        if(retest){
            if(mask&wide_bit)proposal.layout=Layout::Wide;
            else if(mask&bit(Method::Tiled))proposal.layout=Layout::Square;
            proposal.blocked=0;
            return;
        }
        if(mask&key_bit(Method::Tiled,proposal.width()))
            proposal.layout=proposal.layout==Layout::Wide?Layout::Square:Layout::Wide;
        proposal.blocked=excluded(proposal.width());
    }
    void observe(const Incident& fault){
        if(!fault||fault.transient()||fault.kind==Fault::Setup)return;
        if(fault.kind==Fault::DeviceLost)mask|=device_bit;
        else if(fault.kind==Fault::VertexStream)mask|=stream_bit;
        else if(fault.kind==Fault::Reuse)mask|=reuse_bit;
        else mask|=key_bit(fault.method,fault.width);
    }
    std::string status()const{
        if(damaged)return "GPU history damaged. Retest required.";
        if(paused())return "Device paused after removal. Recover graphics, then Retest.";
        if(!mask)return {};
        std::string text="Paused until Retest:";
        for(auto m:{Method::Area,Method::Direct,Method::Half,Method::Quad})
            if(mask&bit(m))text+=" "+std::string(name(m));
        if(mask&bit(Method::Tiled))text+=" TiledCS 8x8";
        if(mask&stream_bit)text+=" vertex streaming";
        if(mask&reuse_bit)text+=" buffer reuse";
        if(mask&wide_bit)text+=" TiledCS 16x8";
        return text;
    }
    static std::filesystem::path path(const std::filesystem::path& dir,const std::string& identity){
        return dir/("dx12-"+learning_detail::hex64(learning_detail::fnv1a64(identity))+".health");
    }
    static Health load(const std::filesystem::path& dir,const std::string& identity){
        if(dir.empty()||identity.empty())return {};
        const auto file=path(dir,identity);
        std::error_code ec;
        if(!std::filesystem::exists(file,ec)&&!ec){
            auto backup=file;
            backup+=".bak";
            if(!std::filesystem::exists(backup,ec)&&!ec)return {};
        }
        std::string payload;
        if(learning_detail::read_checked(file,"MTBGPUHEALTH",payload,4096)){
            Health value;
            std::istringstream in(payload);
            std::string saved;
            in.imbue(std::locale::classic());
            if(in>>value.revision>>value.mask>>std::quoted(saved)&&saved==identity&&
               !(value.mask&~(kernels|wide_bit|device_bit|reuse_bit|stream_bit))&&in.peek()==std::char_traits<char>::eof())
                return value;
        }
        return {0,0,true};
    }
    // The caller holds the same writer lock as the learning store.
    bool save(const std::filesystem::path& dir,const std::string& identity)const{
        if(damaged||dir.empty()||identity.empty())return false;
        std::ostringstream data;
        data.imbue(std::locale::classic());
        data<<revision<<' '<<mask<<' '<<std::quoted(identity);
        return learning_detail::atomic_write(path(dir,identity),
            learning_detail::wrap("MTBGPUHEALTH",data.str()));
    }
};

// An unsupported flip signal or a failed timer is independent of shader
// correctness. Retry after a day, or immediately on a different driver.
inline bool clock_blocked(const std::filesystem::path& dir,const std::string& device,
                          std::int64_t at=PressureHistory::utc()){
    if(dir.empty()||device.empty()||at<=0)return true;
    const auto path=Health::path(dir,device).replace_extension(".clock");
    std::error_code ec;
    if(!std::filesystem::exists(path,ec)&&!ec)return false;
    std::string payload;
    if(!learning_detail::read_checked(path,"MTBPREVIEWCLOCK",payload,4096))return true;
    std::istringstream in(payload);
    in.imbue(std::locale::classic());
    std::string saved,reason;
    std::int64_t last=0;
    if(!(in>>last>>reason>>std::quoted(saved))||saved!=device||last<=0||
       (reason!="timer"&&reason!="flip")||in.peek()!=std::char_traits<char>::eof())return true;
    return at<last||at-last<86400;
}
inline bool record_clock_failure(const std::filesystem::path& dir,const std::string& device,
                                 bool timer,std::int64_t at=PressureHistory::utc()){
    if(dir.empty()||device.empty()||at<=0)return false;
    std::ostringstream data;
    data.imbue(std::locale::classic());
    data<<at<<(timer?" timer ":" flip ")<<std::quoted(device);
    return learning_detail::atomic_write(Health::path(dir,device).replace_extension(".clock"),
        learning_detail::wrap("MTBPREVIEWCLOCK",data.str()));
}

// Advisory only. A missing or invalid pressure record must neither pause a
// device nor clear the independent exclusions in its .health file.
inline std::filesystem::path pressure_path(const std::filesystem::path& dir,const std::string& device){
    return Health::path(dir,device).replace_extension(".pressure");
}
inline PressureHistory load_pressure(const std::filesystem::path& dir,const std::string& device,
                                     std::int64_t at=PressureHistory::utc()){
    std::string payload;
    if(dir.empty()||device.empty()||
       !learning_detail::read_checked(pressure_path(dir,device),"MTBGPUPRESSURE",payload,4096))return {};
    std::istringstream in(payload);
    in.imbue(std::locale::classic());
    PressureHistory history;
    std::string saved;
    if(in>>history.last>>history.strikes>>std::quoted(saved)&&saved==device&&history.recent(at)&&
       in.peek()==std::char_traits<char>::eof())return history;
    return {};
}
// The caller holds the learning store writer lock.
inline bool record_pressure(const std::filesystem::path& dir,const std::string& device,
                            std::int64_t at=PressureHistory::utc(),unsigned* delay=nullptr){
    if(dir.empty()||device.empty()||at<=0)return false;
    auto history=load_pressure(dir,device,at);
    const bool unchanged=history.last==at&&history.strikes==PressureHistory::limit;
    history.add(at);
    if(delay)*delay=PressureHistory::delay(history.strikes);
    if(unchanged)return true;
    std::ostringstream data;
    data.imbue(std::locale::classic());
    data<<history.last<<' '<<history.strikes<<' '<<std::quoted(device);
    return learning_detail::atomic_write(pressure_path(dir,device),
        learning_detail::wrap("MTBGPUPRESSURE",data.str()));
}
} // namespace mtb::ai::v2::gpu
