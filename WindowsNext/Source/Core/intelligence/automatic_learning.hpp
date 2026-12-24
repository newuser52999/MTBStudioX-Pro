#pragma once
#include "../local_llm_provider.hpp"
#include "strip_experiment.hpp"
#include "render_validation.hpp"
#include "enlargement_validation.hpp"
#include "render_research.hpp"
#include "gpu_health.hpp"
#include <optional>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace mtb::ai::v2::automatic {

namespace lab = resize_lab;
using Store = EnhancedEpisodicMemoryStore;
using Record = AlgorithmLearningRecord;
namespace fs = std::filesystem;

// Only application-observed categories cross project boundaries. No file
// names, chat text, generated explanations or pixels are logged.
enum class Failure { Resize, Budget, ModelStart, ModelExit, Inference };
inline Record observation(Failure event) {
    Record r;
    r.outcome=LearningOutcome::Failed;
    r.profile_name="Editor observation";
    r.provenance="WindowsNext local event";
    switch(event) {
    case Failure::Resize:
        r.algorithm_id="resize-job";
        r.why_explanation="An image resize job failed. Check the provider and try a smaller image.";
        break;
    case Failure::Budget:
        r.algorithm_id="resize-memory-budget";
        r.why_explanation="The image resize memory budget check declined a job. Try a smaller output.";
        break;
    case Failure::ModelStart:
        r.algorithm_id="model-start";
        r.why_explanation="Local model startup or discovery did not reach ready. Check file, port and model ID.";
        break;
    case Failure::ModelExit:
        r.algorithm_id="model-exit";
        r.why_explanation="The managed llama.cpp process stopped unexpectedly. Check resources and reconnect.";
        break;
    case Failure::Inference:
        r.algorithm_id="model-inference";
        r.why_explanation="A local inference request produced no usable model reply. Check the server before retrying.";
        break;
    }
    r.tags={"topic-index",event==Failure::Resize||event==Failure::Budget ?
        "image resize memory" : "llama.cpp server connection inference"};
    r.id="observed:v1:"+r.algorithm_id;
    return r;
}

inline bool permitted(const sim_make::AiPolicy& policy) {
    return policy.enabled() && policy.research_enabled() &&
        policy.provider()==sim_make::AiProvider::Local;
}

inline bool enabled(const fs::path& dir) {
    std::string value;
    return !dir.empty() && learning_detail::read_checked(dir/"automatic.cfg","MTBAUTO",value,128) &&
        value=="local-research-v1";
}
inline bool enable(const fs::path& dir, bool value) {
    return !dir.empty() && learning_detail::atomic_write(dir/"automatic.cfg",
        learning_detail::wrap("MTBAUTO",value ? "local-research-v1" : "disabled"));
}

struct Proposal {
    bool replied=false;
    std::optional<lab::Filter> choice;
    std::string provider;
    std::vector<std::string> sources;
};

// No interpretation of prose, code, paths, URLs or commands. An unrecognized
// choice gives the deterministic search no ordering preference.
inline std::optional<lab::Filter> parse_choice(const std::string& text) {
    auto begin=text.find_first_not_of(" \n\t\r");
    if(begin==std::string::npos || text.size()>64) return {};
    const auto end=text.find_last_not_of(" \n\t\r.");
    if(end==std::string::npos || end<begin) return {};
    const auto word=text.substr(begin,end+1-begin);
    if(word.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")!=std::string::npos)
        return {};
    for(auto choice:lab::candidates)
        if(learning_detail::normalize(word)==learning_detail::normalize(lab::name(choice))) return choice;
    return {};
}

// Bind each local research attempt to the particular model ID and matching
// material. A new reviewed source can trigger new experiments on reconnect.
// This identity is a cache key only. It grants no trust or authority.
struct Inputs {
    LocalInferenceEvidence evidence;
    std::vector<std::string> ids;
    std::string key;
    void annotate(Record& note,bool replied) const {
        if(replied)note.tags.push_back(key);
        note.parameters_summary=key;
        for(const auto& id:ids)
            note.provenance+="; reference="+intelligence_detail::utf8_prefix(id,128);
        for(const auto& hit:evidence.references)
            if(hit.entry.id.find("web:")==0)
                note.provenance+="; unverified="+intelligence_detail::utf8_prefix(hit.entry.source,200);
    }
};

inline Inputs inputs(const std::string& query, const std::string& study,
                     const LocalLlmProvider& model, const EnhancedKnowledgeBase* kb,
                     const Store& store, const render_research::Findings& web={}) {
    Inputs inputs;
    std::ostringstream identity;
    identity.imbue(std::locale::classic());
    identity<<std::quoted(study)<<std::quoted(model.config().model_id)
            <<static_cast<unsigned>(model.config().runtime);
    for(const auto& hit:web.references) {
        inputs.evidence.references.push_back(hit);
        inputs.ids.push_back(hit.entry.id);
        identity<<std::quoted(hit.entry.id)<<std::quoted(hit.entry.source)<<std::quoted(hit.entry.content);
    }
    if(kb) {
        for(auto& hit:kb->search_bm25(query,StudioDomain::Shared,true,4,true)) {
            const auto& entry=hit.entry;
            if(entry.source.empty())continue;
            inputs.ids.push_back(entry.id);
            identity<<std::quoted(entry.id)<<std::quoted(entry.source)<<std::quoted(entry.title)
                    <<std::quoted(entry.content)<<entry.confidence;
            inputs.evidence.references.push_back(std::move(hit));
            if(inputs.evidence.references.size()==(web.references.empty()?2u:3u))break;
        }
    }
    // Reviewed excerpts remain partial hypotheses, including formulas.
    // The model cannot cause any text in an excerpt to run.
    inputs.evidence.records=store.recall(query,StudioDomain::Shared,1,false,RecallPurpose::ReviewedResearch);
    for(const auto& r:inputs.evidence.records) {
        inputs.ids.push_back(r.id);
        identity<<std::quoted(r.id)<<std::quoted(r.content_id);
    }
    inputs.key="study:"+learning_detail::hex64(learning_detail::fnv1a64(identity.str()));
    return inputs;
}

inline Proposal research(LocalLlmProvider& provider, const Inputs& inputs,
                         const lab::Score& observed) {
    Proposal result;
    result.sources=inputs.ids;
    AiTaskRequest request;
    request.max_context_hits=inputs.ids.size();
    const bool online=!inputs.ids.empty() && inputs.ids.front().find("web:")==0;
    const std::string context=online ?
        "Consider the unverified online excerpts about area sampling and alpha. " :
        "W3C Compositing and Blending defines premultiplied color as opacity times color. "
        "Pixel area resampling averages over the output footprint. ";
    request.prompt="Research an RGBA sprite reduction failure. The editor's bilinear filter missed "+
        std::to_string(observed.errors)+" of "+std::to_string(observed.channels)+
        " channel checks. "+context+"Hidden RGB should not bleed into visible edges. "
        "Which method should we test first? Point samples the middle. Box averages RGBA channels separately. "
        "Mask ignores fully transparent colors. Coverage averages opacity and weights RGB by opacity. "
        "Reply with exactly one name: Point, Box, Mask or Coverage.";
    std::string answer;
    result.replied=provider.execute_local(request,{},inputs.evidence,answer,result.provider);
    if(result.replied) result.choice=parse_choice(answer);
    return result;
}

inline std::string suffix() {
    return std::string(lab::version)+":"+learning_detail::hex64(
        learning_detail::fnv1a64(lab::architecture()+"/"+lab::toolchain()));
}
inline std::string win_id() { return "verified:"+suffix(); }
inline std::string failure_id() { return "failure:"+suffix(); }
inline bool completed(const Store& store) {
    Record r;
    return store.lookup(win_id(),r) && r.verified && r.outcome==LearningOutcome::Succeeded &&
        r.benchmark_evidence==BenchmarkEvidenceKind::Measured && store.lookup(failure_id(),r) &&
        r.outcome==LearningOutcome::Failed;
}

inline Record measurement(const std::string& id, const std::string& algorithm, lab::Score score) {
    Record r;
    r.id=id;
    r.algorithm_id=algorithm;
    r.profile_name=lab::task;
    r.hardware_backend="CPU";
    r.hardware_vendor="vendor-neutral scalar C++";
    r.hardware_architecture=lab::architecture();
    r.hardware_runtime_version=lab::toolchain();
    r.benchmark_evidence=BenchmarkEvidenceKind::Measured;
    r.metric_name="channel_errors";
    r.metric_value=score.errors;
    r.quality_score=score.accuracy();
    r.parameters_summary=std::string(lab::version)+", generated RGBA8 sprite tiles, CPU, half-up rounding";
    r.provenance="MTBStudioX deterministic resize checks";
    r.licence="Generated test data. No external code imported.";
    r.tags={"topic-index","image","resize","sprite","alpha","downsampling",
            "transparent transparency edge bleeding RGBA color filtering"};
    return r;
}

struct Result {
    std::shared_ptr<Store> snapshot;
    std::size_t changed=0;
    bool tested=false, verified=false, cached=false;
    Proposal proposal;
    unsigned rows=0;
    bool stream_verified=false;
    render_research::Findings web;
    gpu::Study shader;
    std::string gpu_message;
    gpu::Health before,after;
    bool checked_gpu=false,retry_when_ready=false,study_pressure=false;
    unsigned retry_delay=0;
    std::string health_message;
    bool checked_render=false;
    upscale::RenderPlan plan;
    std::string render_message;
    std::string error;
    std::string detail;
};

// Derive all verification fields from a local execution. Neither a model
// recommendation nor an existing saved score is a verification input.
inline std::vector<Record> experiment(LocalLlmProvider& provider,
                                     const Inputs& material, Result& result) {
    const auto discovery=lab::corpus(lab::discovery_seed,0);
    const auto observed=lab::measure(discovery,lab::Filter::Baseline,lab::reduce);
    if(!observed.score.errors) {
        result.detail="No baseline mismatch reproduced.";
        return {};
    }
    result.proposal=research(provider,material,observed.score);
    const auto& proposal=result.proposal;
    const auto search=lab::search(proposal.choice.value_or(lab::Filter::Point));
    result.tested=true;
    auto failure=measurement(failure_id(),"Bilinear",observed.score);
    failure.outcome=LearningOutcome::Failed;
    failure.implementation_reference="Source/Core/cpu_upscale.hpp resize_rgba";
    failure.parameters_summary+=", discovery seed "+std::to_string(lab::discovery_seed);
    failure.why_explanation="Bilinear reduction failed the alpha and color conservation test on "+
        std::to_string(observed.score.errors)+" of "+std::to_string(observed.score.channels)+
        " channels. Straight RGB can bleed across transparent edges.";
    failure.tags.push_back("run-manifest");
    failure.provenance+="\ninputs="+observed.input+"; outputs="+observed.output;
    std::vector<Record> batch{std::move(failure)};
    std::string trials;
    for(const auto& attempt:search.attempts)
        trials+=std::string(lab::name(attempt.first))+"="+std::to_string(attempt.second.score.errors)+" ";
    // Store the proposal as a separate, unverified, non-executable note.
    Record note;
    note.algorithm_id="resize-search";
    note.profile_name=lab::task;
    note.tags={"audit-only"};
    note.outcome=LearningOutcome::Partial;
    note.why_explanation="Unverified first choice: ";
    note.why_explanation+=proposal.choice ? lab::name(*proposal.choice) :
        (proposal.replied ? "unrecognized response" : "model unavailable");
    note.why_explanation+=". Discovery channel errors in test order: "+trials;
    note.provenance=proposal.replied ? proposal.provider : "built-in search";
    note.provenance+="; https://www.w3.org/TR/compositing-1/#simplealphacompositing"
        "; https://docs.opencv.org/4.x/da/d54/group__imgproc__transform.html (INTER_AREA)";
    material.annotate(note,proposal.replied);
    note.id="proposal:"+suffix()+":"+learning_detail::hex64(
        learning_detail::fnv1a64(material.key+note.provenance+note.why_explanation));
    batch.push_back(std::move(note));
    const auto report=lab::validate(search.winner,lab::reduce);
    if(!report.verified) {
        result.detail=report.reason;
        return batch;
    }
    auto win=measurement(win_id(),lab::name(search.winner),report.candidate);
    win.tags.push_back("run-manifest");
    win.outcome=LearningOutcome::Succeeded;
    win.verified=true;
    win.implementation_reference="Source/Core/area_resize.hpp area_resize";
    win.parameters_summary+=", integer 2x-5x reduction, holdout seed "+std::to_string(lab::validation_seed);
    win.why_explanation="Verified sprite resize method: "+win.algorithm_id+
        ". Held-out channel errors fell from "+std::to_string(report.baseline.errors)+" to "+
        std::to_string(report.candidate.errors)+" of "+std::to_string(report.candidate.channels)+
        " versus Bilinear. This measurement covers integer RGBA8 reduction. Rendering requires separate approval and validation.";
    if(search.winner==lab::Filter::Coverage)
        win.formula="Average alpha over the block. RGB = sum(alpha * RGB) / sum(alpha), or zero for empty coverage.";
    win.provenance+="; panels="+std::to_string(lab::samples)+
        "; replay matched; minimum gain=0.02; 95% score gain lower bound="+
        std::to_string(report.comparison.lower_confidence_bound_95)+
        "; paired runs\n"+
        report.fingerprints;
    result.verified=true;
    result.detail=win.algorithm_id+" verified on "+std::to_string(lab::samples)+" panels";
    batch.push_back(std::move(win));
    return batch;
}


inline std::string strip_id() {
    return std::string(strip_lab::version)+":"+learning_detail::hex64(
        learning_detail::fnv1a64(lab::architecture()+"/"+lab::toolchain()));
}
inline bool stream_complete(const Store& store) {
    Record r;
    return store.lookup("verified:"+strip_id(),r) && r.verified &&
        r.outcome==LearningOutcome::Succeeded && r.benchmark_evidence==BenchmarkEvidenceKind::Measured &&
        store.lookup("failure:"+strip_id(),r) && r.outcome==LearningOutcome::Failed;
}

inline unsigned proposed_rows(const std::string& answer) {
    if(answer.size()>64)return 0;
    const auto start=answer.find_first_not_of(" \t\r\n");
    if(start==std::string::npos)return 0;
    const auto number=answer.substr(start,answer.find_last_not_of(" \t\r\n")-start+1);
    if(number.size()>2 || number.find_first_not_of("0123456789")!=std::string::npos)return 0;
    unsigned value=0;
    for(auto digit:number)value=value*10+(digit-'0');
    return value<=64 ? value : 0;
}

// A physical allocation in the reference computation exceeded the artificial
// test limit. Nothing here diagnoses the user's machine or its available RAM.
inline void study_memory(LocalLlmProvider& provider,const Inputs& material,Result& result,
                         std::vector<Record>& batch) {
    const strip_lab::Panel test({91,137,64,96},4004);
    const auto count=static_cast<unsigned>(test.reference.size());
    if(count<=strip_lab::budget)return;
    auto failure=measurement("failure:"+strip_id(),"FullFrame",{});
    failure.profile_name="row streaming output buffer";
    failure.metric_name="output_pixel_bytes";
    failure.metric_value=count;
    failure.tags={"topic-index","memory","buffer","rows","budget","streaming","strip scanline pixel storage"};
    failure.parameters_summary="RGBA8 CPU, generated 64 x 96 output, 4096 byte output pixel limit";
    failure.outcome=LearningOutcome::Failed;
    failure.why_explanation="A whole frame required "+std::to_string(count)+
        " output bytes, over the synthetic 4096 byte limit.";
    failure.provenance="row-stream-v1: seed 4004, CPU reference "+lab::fingerprint(test.reference);
    batch.push_back(std::move(failure));

    AiTaskRequest request;
    request.max_context_hits=material.ids.size();
    request.prompt="Research a streaming scanline buffer. A full 64 by 96 pixel image exceeds a 4096 byte "
        "output buffer. Each RGBA pixel takes 4 bytes. A strip must contain whole rows. "
        "Propose the most rows fitting in one strip. Reply with just one integer from 1 to 64.";
    std::string answer,provider_name;
    const bool replied=provider.execute_local(request,{},material.evidence,answer,provider_name);
    result.rows=replied ? proposed_rows(answer) : 0;
    std::string audit;
    const auto cap=strip_lab::tune(test,result.rows ? result.rows : 1,audit);
    Record note;
    note.algorithm_id="strip-search";
    note.profile_name="pixel buffer";
    note.tags={"audit-only"};
    note.outcome=LearningOutcome::Partial;
    note.why_explanation=result.rows ? "Unverified proposed rows: "+std::to_string(result.rows) :
        (replied ? "Unrecognized proposal" : "Model unavailable");
    note.why_explanation+=". Search trace: "+audit;
    note.provenance=replied ? provider_name : "built-in search";
    material.annotate(note,replied);
    note.id="proposal:"+strip_id()+":"+learning_detail::hex64(
        learning_detail::fnv1a64(material.key+note.provenance+note.why_explanation));
    batch.push_back(std::move(note));

    const auto report=strip_lab::validate(cap,[](const auto& panel,unsigned rows){return panel.evaluate(rows);});
    if(!report.verified) {
        result.detail+=" | Strip checks failed";
        return;
    }
    auto win=measurement("verified:"+strip_id(),"RowStream",{});
    win.profile_name="row streaming output buffer";
    win.tags={"topic-index","memory","buffer","rows","budget","streaming","strip scanline pixel storage","run-manifest"};
    win.metric_name="peak_output_pixel_bytes";
    win.metric_value=report.peak;
    win.quality_score=1;
    win.verified=true;
    win.outcome=LearningOutcome::Succeeded;
    win.parameters_summary="CPU RGBA8, 12 generated shapes, whole-row sink, 4096 byte pixel buffer limit";
    win.formula="rows = min(height, "+std::to_string(cap)+", floor(4096 / (4 * width)))";
    win.implementation_reference="strip_experiment.hpp stream";
    win.why_explanation="RowStream matched all 12 reference images byte for byte. Peak output pixel storage fell from "+
        std::to_string(report.baseline_peak)+" to "+std::to_string(report.peak)+
        " bytes. This excludes the input and sink and requires a streaming consumer.";
    win.provenance="row-stream-v1, seeds 11897..11908, replay matched. Minimum saving "+
        std::to_string(report.minimum_reduction)+". Panel, input/output hashes, rows and bytes\n"+report.audit;
    batch.push_back(std::move(win));
    result.stream_verified=true;
}

// Serialize automatic read-modify-write cycles across editor instances.
// The OS releases this lock if an editor exits during a write.
class Writer {
#ifdef _WIN32
    HANDLE handle_=INVALID_HANDLE_VALUE;
public:
    explicit Writer(const fs::path& file) {
        handle_=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL,nullptr);
    }
    bool acquired() const { return handle_!=INVALID_HANDLE_VALUE; }
    ~Writer() { if(acquired()) CloseHandle(handle_); }
#else
    int fd_=-1;
public:
    explicit Writer(const fs::path& file) {
        fd_=::open(file.c_str(),O_CREAT|O_RDWR|O_CLOEXEC,0600);
        if(fd_>=0 && flock(fd_,LOCK_EX|LOCK_NB)!=0) {
            ::close(fd_);
            fd_=-1;
        }
    }
    bool acquired() const { return fd_>=0; }
    ~Writer() { if(acquired()) ::close(fd_); }
#endif
    Writer(const Writer&)=delete;
    Writer& operator=(const Writer&)=delete;
};

// Persist a runtime exclusion before scheduling another model call. This
// also invalidates an older study still running in another editor window.
inline bool protect(const fs::path& dir,const gpu::Incident& fault){
    if(!fault)return true;
    if(!enabled(dir)||!render_research::gpu_enabled(dir))return false;
    Writer writer(dir/"automatic.lock");
    if(!writer.acquired())return false;
    if(fault.transient())return gpu::record_pressure(dir,fault.device);
    auto state=gpu::Health::load(dir,fault.device);
    state.observe(fault);
    ++state.revision;
    return state.save(dir,fault.device);
}

inline Record gpu_failure(const gpu::Incident& incident){
    Record r;
    r.algorithm_id="dx12-incident";
    r.id="gpu-fault:v1:"+learning_detail::hex64(
        learning_detail::fnv1a64(incident.device+" / "+incident.summary()));
    r.outcome=LearningOutcome::Failed;
    r.profile_name="DirectX 12 runtime";
    r.provenance=incident.device;
    r.hardware_runtime_version=incident.device;
    r.why_explanation=incident.summary()+". "+(incident.transient()?
        "Reduce allocation pressure. Shader eligibility unchanged.":
        "Do not use this path until a fresh Retest passes.");
    r.tags={"audit-only","gpu","failure"};
    return r;
}

inline Record study_shortage(const std::string& device){
    Record r;
    r.id="gpu-study-memory:v1:"+learning_detail::hex64(learning_detail::fnv1a64(device));
    r.algorithm_id="dx12-study-memory";
    r.profile_name="DirectX 12 study";
    r.provenance=r.hardware_runtime_version=device;
    r.outcome=LearningOutcome::Failed;
    r.why_explanation="Allocation failed during GPU testing. Partial results withheld.";
    r.tags={"audit-only","gpu","failure"};
    return r;
}

inline std::string live_id(const std::string& device){
    return "dx12-live:v1:"+learning_detail::hex64(learning_detail::fnv1a64(device));
}

inline Record live_sample(const std::string& device,const gpu::LiveWindow& window){
    Record r;
    r.algorithm_id="DX12 live uploads";
    r.id=live_id(device);
    // Observational data can guide the next study but can never validate
    // code. The paired timing measures CPU preparation, not draw latency.
    r.outcome=LearningOutcome::Partial;
    r.profile_name="DX12 preview observation";
    r.provenance=device+" / local preview";
    r.hardware_runtime_version=device;
    r.hardware_backend="CPU";
    r.hardware_vendor=device;
    r.hardware_architecture=lab::architecture();
    r.benchmark_evidence=BenchmarkEvidenceKind::Measured;
    r.metric_name="live_stream_over_fresh_upload_time";
    r.metric_value=window.stream_us/window.fresh_us;
    r.parameters_summary=window.preference();
    r.why_explanation=window.report();
    r.tags={"audit-only","gpu","preview"};
    return r;
}

inline std::string live_advice(const Store& store,const std::string& device){
    Record r;
    if(device.empty()||!store.lookup(live_id(device),r)||r.hardware_runtime_version!=device||
       r.verified||r.outcome!=LearningOutcome::Partial||r.algorithm_id!="DX12 live uploads"||
       r.benchmark_evidence!=BenchmarkEvidenceKind::Measured||r.metric_name!="live_stream_over_fresh_upload_time"||
       !std::isfinite(r.metric_value)||r.metric_value<=0)return {};
    // Translate to a fixed vocabulary. No text from the store enters the prompt.
    if(r.parameters_summary=="Stream"&&r.metric_value<0.95)return "Stream";
    if(r.parameters_summary=="Fresh"&&r.metric_value>1.0/0.95)return "Fresh";
    if(r.parameters_summary=="Inconclusive")return "Inconclusive";
    return {};
}

struct Request {
    bool benchmark=false, memory=false;
    bool repeat=false;
    render_research::Options options;
    gpu::Evaluate evaluate_gpu;
    gpu::Incident gpu_event;
    std::optional<gpu::LiveWindow> live;
    bool explicit_retest=false,memory_retry=false;
    gpu::Method slowdown=gpu::Method::Original;
    std::string device;
    std::vector<Failure> events;
    void observe(Failure item) {
        if(std::find(events.begin(),events.end(),item)==events.end()) events.push_back(item);
        if(item==Failure::Resize) benchmark=repeat=true;
        if(item==Failure::Budget) memory=repeat=true;
    }
    bool empty() const { return !benchmark && !memory && events.empty() && !gpu_event && !live; }
};

// Historical observations guide which variant to benchmark, never activation.
inline std::string comparison_id(const std::string& device,gpu::Layout layout){
    return "dx12-time:v1:"+learning_detail::hex64(learning_detail::fnv1a64(device))+
        (layout==gpu::Layout::Wide?":16":":8");
}

struct GpuHistory {
    double square=0,wide=0;
    bool has(gpu::Layout layout)const{return (layout==gpu::Layout::Wide?wide:square)>0;}
    std::string guidance()const{
        if(!wide&&!square)return {};
        std::ostringstream info;
        info.imbue(std::locale::classic());
        info<<"Earlier tiled/direct dispatch time ratios on this device (lower is better). ";
        if(square)info<<"Width 8 was "<<square<<". ";
        if(wide)info<<"Width 16 was "<<wide<<". ";
        return info.str();
    }
    std::string explore(gpu::Proposal& proposal)const{
        if(!square&&!wide)return {};
        if(!square||!wide){
            proposal.layout=square?gpu::Layout::Wide:gpu::Layout::Square;
            return "Testing the other tile layout on this device.";
        }
        // Use the better historical sample for a fresh check. A near tie
        // leaves the choice with the model and its latest research.
        if(wide<square*0.95)proposal.layout=gpu::Layout::Wide;
        else if(square<wide*0.95)proposal.layout=gpu::Layout::Square;
        return "Both layouts measured previously. Rechecking on this device.";
    }
};

inline GpuHistory gpu_history(const Store& store,const std::string& device){
    if(device.empty())return {};
    auto ratio=[&](gpu::Layout layout){
        Record r;
        if(!store.lookup(comparison_id(device,layout),r)||r.hardware_runtime_version!=device||
           r.algorithm_id!="TiledCS"||r.metric_name!="tiled_over_direct_dispatch_time"||
           r.benchmark_evidence!=BenchmarkEvidenceKind::Measured||!r.verified||
           r.outcome!=LearningOutcome::Succeeded||!std::isfinite(r.metric_value)||r.metric_value<=0)return 0.;
        return r.metric_value;
    };
    return {ratio(gpu::Layout::Square),ratio(gpu::Layout::Wide)};
}

inline void study_gpu(const fs::path& dir,LocalLlmProvider& provider,const Inputs& material,const Request& work,const Store& store,
                      const std::atomic<bool>& cancelled,Result& result,std::vector<Record>& batch){
    const auto& evaluate=work.evaluate_gpu;
    result.checked_gpu=!work.device.empty();
    auto& health=result.after;
    if(health.paused()&&!work.explicit_retest){
        result.health_message=health.status();
        result.gpu_message=health.status();
        return;
    }
    if(!evaluate){result.gpu_message="DX12 device or baseline unavailable.";return;}
    AiTaskRequest request;
    request.max_context_hits=material.ids.size();
    std::string guidance=health.mask?"Previous GPU failures on this adapter. "+health.status()+" ":std::string{};
    const auto pressure=gpu::load_pressure(dir,work.device);
    if(pressure.strikes>=2)guidance+="Repeated GPU memory pressure. Prefer small temporary allocations. ";
    if(work.slowdown!=gpu::Method::Original){
        Record event;
        event.algorithm_id=gpu::name(work.slowdown);
        event.id="gpu-slow:v1:"+learning_detail::hex64(learning_detail::fnv1a64(
            work.device+event.algorithm_id));
        event.outcome=LearningOutcome::Partial;
        event.profile_name="DX12 resize observation";
        event.provenance=work.device;
        event.why_explanation=event.algorithm_id+
            " had three slow resize jobs. Recheck the alternatives with generated images.";
        event.tags={"audit-only","gpu","latency"};
        guidance+=event.why_explanation+" ";
        batch.push_back(std::move(event));
    }
    request.prompt=guidance+"Research alpha-aware 2x enlargement in DirectX 12. Direct reads four texels per pixel. "
        "Tiled loads 36 texels for 64 outputs in groupshared memory and requires a barrier. "
        "Which compute shader should we benchmark first? Reply with one word, Direct or Tiled.";
    Record note;
    std::string reply;
    const bool replied=provider.execute_local(request,{},material.evidence,reply,note.provenance);
    if(cancelled)return;
    auto trim=[](std::string& word){
        const auto start=word.find_first_not_of(" \t\r\n");
        if(start!=std::string::npos)word=word.substr(start,word.find_last_not_of(" \t\r\n")-start+1);
    };
    trim(reply);
    const bool tiled=replied&&(reply=="Tiled"||reply=="tiled");
    const bool direct=replied&&(reply=="Direct"||reply=="direct");
    const auto history=gpu_history(store,work.device);
    request.prompt=guidance+history.guidance()+"Choose the width of a DirectX compute thread group to test for 2x enlargement. "
        "The height is 8. Width 8 uses 36 shared texels for 64 outputs. "
        "Width 16 uses 60 shared texels for 128 outputs. Wider groups may reduce occupancy. "
        "Which width should we test to reduce texture reads per output? Reply with just 8 or 16.";
    std::string width,origin;
    const bool proposed=provider.execute_local(request,{},material.evidence,width,origin);
    if(cancelled)return;
    trim(width);
    gpu::Proposal proposal{tiled,proposed&&width=="16"?gpu::Layout::Wide:gpu::Layout::Square};
    note.algorithm_id="dx12-search";
    note.profile_name="GPU shader study";
    note.tags={"audit-only"};
    note.outcome=LearningOutcome::Partial;
    note.why_explanation=std::string("Unverified DX12 test order from model: ")+
        (tiled?"Tiled":direct?"Direct":replied?"unrecognized reply":"unavailable");
    if(!replied)note.provenance="built-in order";
    note.why_explanation+=proposed&&(width=="8"||width=="16")?
        ". Proposed tile "+width+"x8.":". Fallback tile 8x8.";
    if(proposed)note.provenance+="; layout="+origin;
    if(work.slowdown!=gpu::Method::Original){
        note.provenance+="; latency review=";
        note.provenance+=gpu::name(work.slowdown);
    }
    if(!(health.mask&gpu::stream_bit)||work.explicit_retest){
        const auto prior=live_advice(store,work.device);
        auto context=guidance;
        if(!prior.empty()){
            context+="Previous live upload observation (unverified): "+prior+". Recheck both methods. ";
            note.provenance+="; prior live preview="+prior;
        }
        request.prompt=context+"For real-time DirectX 12 sprites, compare Fresh vertex uploads with Stream "
            "which rewrites a completed buffer after its fence. Which should we benchmark first? "
            "Reply with one word: Fresh or Stream.";
        std::string order,source;
        const bool answered=provider.execute_local(request,{},material.evidence,order,source);
        if(cancelled)return;
        trim(order);
        proposal.stream_first=answered&&(order=="Stream"||order=="stream");
        const bool recognized=proposal.stream_first||(answered&&(order=="Fresh"||order=="fresh"));
        note.why_explanation+=proposal.stream_first?" Test Stream first.":recognized?
            " Test Fresh first.":" Default to Fresh first.";
        note.provenance+="; vertices="+(answered?source:"built-in order");
    }
    if(pressure.strikes>=2){
        note.provenance+="; prior memory pressure=repeated";
        note.why_explanation+=" Recent GPU memory pressure.";
    }
    if(health.mask)note.provenance+="; prior fault context="+health.status();
    material.annotate(note,replied);
    note.id="proposal:dx12-v2:"+learning_detail::hex64(
        learning_detail::fnv1a64(material.key+note.provenance+note.why_explanation));
    result.gpu_message=note.why_explanation;
    if(work.slowdown!=gpu::Method::Original)
        result.gpu_message="Automatic performance review after repeated slow jobs.\r\n"+result.gpu_message;
    batch.push_back(std::move(note));
    const auto reason=history.explore(proposal);
    health.route(proposal,work.explicit_retest);
    // A resize can fail while the model is answering.
    proposal.pressure=gpu::load_pressure(dir,work.device);
    if(!reason.empty())result.gpu_message+="\r\n"+reason;
    auto& study=result.shader;
    try{study=evaluate(proposal,cancelled);}
    catch(...){study.diagnostic="Device test interrupted.";}
    if(cancelled)return;
    result.gpu_message+="\r\n"+study.identity+" "+study.diagnostic;
    const auto expected=work.device+" / tile "+std::to_string(proposal.width())+"x8";
    if(study.device_lost){
        gpu::Incident event{gpu::Fault::DeviceLost,gpu::Method::Original,0,work.device};
        health.observe(event);
        study.filters.reset();
        if(event&&!work.gpu_event)batch.push_back(gpu_failure(event));
        result.health_message=health.status();
        result.gpu_message+="\r\n"+health.status();
        return;
    }
    if(study.memory_deferred||study.setup_failed){
        // Never count a partial benchmark as a successful retest. Keep any
        // hard failure already observed before the memory check interrupted it.
        study.filters.reset();
        if(study.identity==expected&&result.checked_gpu){
            for(auto* trial:{&study.area,&study.direct,&study.tiled,&study.half,&study.quad})
                if(!trial->passed&&trial->fault!=gpu::Fault::None)
                    health.observe({trial->fault,trial->method,proposal.width(),work.device});
            if(std::any_of(study.reuse.begin(),study.reuse.end(),[](const auto& r){return r.failed;}))
                health.observe({gpu::Fault::Reuse,gpu::Method::Original,0,work.device});
            if(study.vertices.failed)
                health.observe({gpu::Fault::VertexStream,gpu::Method::Original,0,work.device});
            // Count an actual allocation failure once. A low admission
            // reading alone must not continually extend the cooldown.
            result.study_pressure=study.allocation_failed;
            if(result.study_pressure)batch.push_back(study_shortage(work.device));
            result.retry_when_ready=study.memory_deferred&&study.uma_guarded&&!work.memory_retry&&!work.explicit_retest&&!health.paused();
        }
        result.health_message=health.status();
        if(study.memory_deferred)result.gpu_message+=result.retry_when_ready?
            "Will retry once after four healthy memory samples.":"Free memory and select Retest.";
        if(!result.health_message.empty())result.gpu_message+="\r\n"+result.health_message;
        return;
    }
    if(study.identity==expected&&result.checked_gpu){
        bool passed=false;
        for(auto* trial:{&study.area,&study.direct,&study.tiled,&study.half,&study.quad}){
            if(trial->method==gpu::Method::Original)continue;
            if(trial->passed){
                passed=true;
                if(work.explicit_retest)health.mask&=~gpu::key_bit(trial->method,proposal.width());
            }else if(trial->fault!=gpu::Fault::None){
                health.observe({trial->fault,trial->method,proposal.width(),work.device});
            }
        }
        const auto& vertices=study.vertices;
        if(vertices.failed){
            gpu::Incident fault{gpu::Fault::VertexStream,gpu::Method::Original,0,work.device};
            health.observe(fault);
            if(work.gpu_event.kind!=fault.kind)batch.push_back(gpu_failure(fault));
        }else if(!proposal.skip_stream&&vertices.complete()){
            if(work.explicit_retest)health.mask&=~gpu::stream_bit;
            const auto key="dx12-vertices:v1:"+learning_detail::hex64(learning_detail::fnv1a64(work.device));
            Record earlier;
            if(!store.lookup(key,earlier)){
                auto sample=measurement(key,"DX12 vertex uploads",{0,vertices.verified});
                sample.verified=true;
                sample.outcome=LearningOutcome::Succeeded;
                sample.profile_name="DX12 live preview";
                sample.hardware_backend=study.software?"WARP software":"DirectX 12";
                sample.hardware_vendor=study.adapter;
                sample.hardware_runtime_version=work.device;
                sample.metric_name="stream_over_fresh_cpu_upload_time";
                sample.metric_value=vertices.stream.median()/vertices.fresh.median();
                sample.why_explanation=vertices.report();
                sample.parameters_summary="16 GPU readbacks, one warmup pair, seven timed pairs";
                sample.provenance=work.device+" / generated vertex batches";
                sample.tags={"audit-only","gpu","preview"};
                sample.implementation_reference="Source/Core/dx12_vertex_study.hpp";
                batch.push_back(std::move(sample));
            }
        }
        const bool reuse_failed=std::any_of(study.reuse.begin(),study.reuse.end(),[](const auto& r){return r.failed;});
        const bool reuse_passed=std::all_of(study.reuse.begin(),study.reuse.end(),[](const auto& r){return r.complete();});
        if(reuse_failed){
            gpu::Incident fault{gpu::Fault::Reuse,gpu::Method::Original,0,work.device};
            health.observe(fault);
            if(work.gpu_event.kind!=gpu::Fault::Reuse)batch.push_back(gpu_failure(fault));
        }else if(work.explicit_retest&&reuse_passed)health.mask&=~gpu::reuse_bit;
        if(work.explicit_retest&&passed){
            health.mask&=~gpu::device_bit;
            health.damaged=false;
        }
    }else study.filters.reset();
    result.health_message=health.status();
    if(!result.health_message.empty())result.gpu_message+="\r\n"+result.health_message;
    if(work.explicit_retest&&(result.before.mask||result.before.damaged)&&
       !health.mask&&!health.damaged)result.gpu_message+="\r\nRetest passed. GPU restrictions cleared.";
    if(!proposal.skip_stream)result.gpu_message+="\r\n"+study.vertices.report();
    for(std::size_t i=0;i<study.races.size();++i){
        const auto& race=study.races[i];
        if(!race.shape.dw)continue;
        result.gpu_message+="\r\n"+race.report();
        if(!proposal.skip_reuse)result.gpu_message+="\r\n   "+study.reuse[i].report();
        if(!study.filters||race.winner==gpu::Method::Original)continue;
        const auto key="dx12-bench:v1:"+learning_detail::hex64(learning_detail::fnv1a64(
            study.identity+" / "+std::to_string(race.shape.dw)+"x"+std::to_string(race.shape.dh)));
        Record previous;
        if(store.lookup(key,previous))continue;
        for(const auto& entry:race.entries){
            if(entry.method!=race.winner||!entry.complete())continue;
            // Historical dispatch cost is audit data. Never activate a
            // pipeline from a previous device's reported performance.
            auto sample=measurement(key,gpu::name(race.winner),{0,1});
            sample.verified=true;
            sample.outcome=LearningOutcome::Succeeded;
            sample.profile_name="DX12 resize cost";
            sample.hardware_backend=study.software?"WARP software":"DirectX 12";
            sample.hardware_vendor=study.adapter;
            sample.hardware_architecture="Shader Model 5.0";
            sample.hardware_runtime_version=work.device;
            sample.metric_name="median_dispatch_us";
            sample.metric_value=entry.median();
            sample.parameters_summary="One warmup and seven interleaved rounds";
            sample.why_explanation=race.report()+" / "+study.reuse[i].report();
            if(study.reuse[i].complete())sample.parameters_summary+=". Full-job clock includes transfers and CPU wait.";
            sample.provenance=study.identity+" / D3D12 queue timestamps";
            sample.tags={"audit-only","gpu","dispatch"};
            sample.implementation_reference="Source/Shaders/verified_resize.hpp";
            batch.push_back(std::move(sample));
        }
    }
    for(const auto* t:{&study.area,&study.direct,&study.tiled,&study.half,&study.quad}){
        if(t->method==gpu::Method::Original)continue;
        const auto summary=gpu::summary(*t);
        result.gpu_message+="\r\n"+summary;
        const auto key=learning_detail::hex64(learning_detail::fnv1a64(study.identity+summary+t->manifest));
        auto record=measurement("dx12:v1:"+key,gpu::name(t->method),{t->after,t->channels});
        if(!t->passed){
            // A failed compilation or readback provides no complete score.
            // Never present zero completed channels as zero errors.
            record.benchmark_evidence=BenchmarkEvidenceKind::NotRecorded;
            record.metric_name.clear();
            record.metric_value=record.quality_score=0;
        }
        record.verified=t->passed;
        record.outcome=t->passed?LearningOutcome::Succeeded:LearningOutcome::Failed;
        record.profile_name="DX12 RGBA8 compute";
        record.hardware_backend=study.software?"WARP software":"DirectX 12";
        record.hardware_vendor=study.adapter;
        record.hardware_architecture="Shader Model 5.0";
        record.hardware_runtime_version=study.identity;
        record.parameters_summary="Generated RGBA8 tiles, seed 93017, independent reference and replay";
        record.implementation_reference="Source/Shaders/verified_resize.hpp";
        record.why_explanation=summary;
        record.tags={"audit-only","run-manifest","gpu","dx12"};
        record.provenance=study.identity+"\ninput, baseline, candidate fingerprints\n"+t->manifest;
        batch.push_back(std::move(record));
    }
    const auto& timing=study.timing;
    if(timing.pairs==7){
        std::ostringstream time;
        time<<"\r\nMedian dispatch (us)   Direct "<<timing.direct_us<<"   Tiled "<<timing.tiled_us
            <<"   Tiled wins "<<timing.tile_wins<<"/7";
        result.gpu_message+=time.str();
        if(!work.device.empty()&&study.direct.passed&&study.tiled.passed&&
           study.identity==work.device+" / tile "+std::to_string(proposal.width())+"x8"&&
           timing.direct_us>0&&timing.tiled_us>0&&std::isfinite(timing.tiled_us/timing.direct_us)&&
           !history.has(proposal.layout)){
            // Keep the first full comparison for each layout. No growing
            // log of tiny timing fluctuations on subsequent application starts.
            auto r=measurement(comparison_id(work.device,proposal.layout),"TiledCS",{0,1});
            r.verified=true;
            r.outcome=LearningOutcome::Succeeded;
            r.profile_name="DX12 dispatch comparison";
            r.hardware_backend=study.software?"WARP software":"DirectX 12";
            r.hardware_architecture="Shader Model 5.0";
            r.hardware_vendor=study.adapter;
            r.hardware_runtime_version=work.device;
            r.metric_name="tiled_over_direct_dispatch_time";
            r.metric_value=timing.tiled_us/timing.direct_us;
            r.parameters_summary="129x97 to 258x194, one warmup and seven alternating pairs";
            r.implementation_reference="Source/Shaders/verified_resize.hpp";
            r.why_explanation=time.str();
            r.provenance=study.identity+" / D3D12 queue timestamps";
            r.tags={"audit-only","gpu","dispatch"};
            batch.push_back(std::move(r));
        }
    }else result.gpu_message+="\r\nNo complete timing comparison.";
}

inline std::shared_ptr<Store> writable_snapshot(const fs::path& file) {
    auto snapshot=std::make_shared<Store>();
    std::error_code ec;
    if(fs::exists(file,ec)) return snapshot->load_from_file(file) ? snapshot : nullptr;
    // Do not overwrite a recovered store or silently start over.
    auto backup=file;
    backup+=".bak";
    if(ec || fs::exists(backup,ec) || ec) return {};
    return snapshot;
}

inline Result run(const fs::path& dir, const sim_make::AiPolicy& policy, LocalLlmProvider& provider,
                  const EnhancedKnowledgeBase* kb, const Request& request, const std::atomic<bool>& cancelled,
                  const render_research::Fetch& fetch=render_research::download) {
    Result result;
    auto fail=[](const char* message) {
        Result failed;
        failed.error=message;
        return failed;
    };
    if(!permitted(policy) || !enabled(dir) || cancelled)
        return fail("Automatic learning is off.");
    try {
        const auto path=dir/"learning.mtblearn";
        auto current=writable_snapshot(path);
        if(!current) return fail("Learning file needs recovery. No changes saved.");
        std::vector<Record> batch;
        for(auto event:request.events) batch.push_back(observation(event));
        if(request.gpu_event&&render_research::gpu_enabled(dir)){
            batch.push_back(gpu_failure(request.gpu_event));
            result.detail=request.gpu_event.summary();
        }
        if(request.live&&request.live->valid()&&!request.device.empty()&&request.options.apply&&
           render_research::options(dir).apply&&render_research::gpu_enabled(dir)){
            const auto health=gpu::Health::load(dir,request.device);
            Record earlier;
            if(!health.paused()&&!(health.mask&gpu::stream_bit)&&!current->lookup(live_id(request.device),earlier)){
                batch.push_back(live_sample(request.device,*request.live));
                result.detail="Saved live preview timings";
            }else result.detail="Live preview checked";
        }
        if(request.benchmark && provider.ready()) {
            const auto saved=render_research::options(dir);
            const bool online=request.options.online && saved.online && policy.online_enabled();
            const bool apply=request.options.apply && saved.apply;
            if(online)result.web=render_research::gather(dir,cancelled,request.repeat,fetch);
            if(cancelled || !enabled(dir))return fail("Learning cancelled.");
            auto cpu=result.web;
            render_research::Findings shader;
            if(!cpu.references.empty()&&cpu.references.back().entry.id.find("web:microsoft:")==0){
                shader.references.push_back(cpu.references.back());
                cpu.references.pop_back();
            }
            auto material=inputs("rgba downsampling alpha image resizing sprite area",suffix(),provider,kb,*current,cpu);
            if(!request.repeat && completed(*current) && current->has_proposal(material.key)) {
                result.cached=true;
                result.verified=true;
                result.detail="Verified resize test loaded";
            } else {
                auto generated=experiment(provider,material,result);
                for(auto& item:generated) batch.push_back(std::move(item));
            }
            if((apply||online) && !cancelled) {
                // A loaded win alone can never enable a render path. Replay
                // the compiled filter and measure fractional shapes afresh.
                result.checked_render=true;
                const bool integer_ok=result.verified && (!result.cached ||
                    lab::validate(lab::Filter::Coverage,lab::reduce).verified);
                const auto check=lab::validate_render();
                if(integer_ok && check.verified) {
                    auto record=measurement("render:"+suffix(),"Coverage",check.coverage);
                    record.verified=true;
                    record.outcome=LearningOutcome::Succeeded;
                    record.profile_name="CPU area reduction";
                    record.implementation_reference="Source/Core/area_resize.hpp area_resize";
                    record.parameters_summary="RGBA8, both axes shrink by at most 5x, seed 673201";
                    record.why_explanation="Area reduction, 12 shapes including fractional scales. Errors out of "+
                        std::to_string(check.coverage.channels)+" channels: Bilinear "+
                        std::to_string(check.baseline.errors)+", Area Box "+std::to_string(check.box.errors)+
                        ", Coverage "+std::to_string(check.coverage.errors)+". Exact replay.";
                    record.provenance+="; input, bilinear, box, coverage fingerprints\n"+check.manifest;
                    record.tags={"audit-only","run-manifest"};
                    result.render_message=record.why_explanation;
                    batch.push_back(std::move(record));
                    result.plan.coverage=apply;
                }else result.render_message="Coverage failed verification.";
                const auto enlarged=lab::validate_enlargement();
                if(enlarged.verified) {
                    auto record=measurement("render:alpha-linear-v1:"+suffix(),"AlphaLinear",enlarged.candidate);
                    record.verified=true;
                    record.outcome=LearningOutcome::Succeeded;
                    record.profile_name="CPU 2x enlargement";
                    record.implementation_reference="Source/Core/alpha_linear.hpp alpha_linear_2x";
                    record.parameters_summary="RGBA8, exactly 2x, seed 52972";
                    record.why_explanation="2x enlargement, 12 images. Bilinear missed "+
                        std::to_string(enlarged.baseline.errors)+" of "+std::to_string(enlarged.baseline.channels)+
                        " channels. AlphaLinear missed none. Opaque images and alpha matched the baseline.";
                    record.provenance+="; input, bilinear, AlphaLinear fingerprints\n"+enlarged.manifest;
                    record.tags={"audit-only","run-manifest"};
                    result.render_message+="\r\n"+record.why_explanation;
                    batch.push_back(std::move(record));
                    result.plan.alpha_linear=apply;
                }else result.render_message+="\r\nAlphaLinear failed verification.";
            }
            if(!cancelled&&render_research::gpu_enabled(dir)){
                const auto refs=inputs("dx12 compute shader groupshared alpha","dx12-v2",provider,kb,*current,shader);
                result.before=result.after=gpu::Health::load(dir,request.device);
                study_gpu(dir,provider,refs,request,*current,cancelled,result,batch);
                if(request.gpu_event)result.gpu_message=request.gpu_event.summary()+"\r\n"+result.gpu_message;
                if(!apply)result.shader.filters.reset();
            }
        }
        if(cancelled || !enabled(dir)) return fail("Learning cancelled.");
        if(request.memory && provider.ready()) {
            auto material=inputs("scanline streaming row buffer memory budget strip",strip_id(),provider,kb,*current);
            if(!request.repeat && stream_complete(*current) && current->has_proposal(material.key))
                result.stream_verified=true;
            else study_memory(provider,material,result,batch);
            if(result.stream_verified) {
                if(!result.detail.empty())result.detail+=" | ";
                result.detail+="RowStream verified";
            }
        }
        if(cancelled || !enabled(dir)) return fail("Learning cancelled.");
        if(!batch.empty()||result.checked_gpu) {
            // Do not hold the writer lock across model inference. Merge against
            // the latest disk snapshot, even if a second window learned first.
            Writer writer(dir/"automatic.lock");
            if(!writer.acquired()) return fail("Learning file busy. Retry the test.");
            if(cancelled || !enabled(dir)) return fail("Learning cancelled.");
            auto protected_state=result.before;
            if(result.checked_gpu&&!gpu::Health::load(dir,request.device).same(protected_state))
                return fail("GPU incident during testing. No shaders activated. Retest required.");
            // A full or unwritable learning store must not forget a new
            // device or shader fault. Persist only stricter limits first.
            // Keep prior exclusions until all retest observations commit.
            if(result.checked_gpu&&!protected_state.damaged&&(result.after.mask&~protected_state.mask)){
                if(cancelled||!enabled(dir)||!render_research::gpu_enabled(dir))
                    return fail("Learning cancelled.");
                protected_state.mask|=result.after.mask;
                ++protected_state.revision;
                if(!protected_state.save(dir,request.device))
                    return fail("Cannot save GPU health. No shaders activated.");
                result.after.revision=protected_state.revision;
            }
            current=writable_snapshot(path);
            if(!current) return fail("Learning file needs recovery. No observations saved.");
            if(cancelled || !enabled(dir)) return fail("Learning cancelled.");
            if(result.study_pressure){
                if(!render_research::gpu_enabled(dir)||cancelled)return fail("Learning cancelled.");
                if(!gpu::record_pressure(dir,request.device,gpu::PressureHistory::utc(),&result.retry_delay))
                    result.gpu_message+="\r\nCould not save GPU memory history.";
                if(result.retry_when_ready)
                    result.gpu_message+="\r\nMemory cooldown before checks: "+std::to_string(result.retry_delay)+" s.";
            }
            // A concurrent worker may have saved the first timing for
            // this layout while inference was in flight. Keep that sample.
            batch.erase(std::remove_if(batch.begin(),batch.end(),[&](const Record& r){
                Record saved;
                if(r.id.find("dx12-live:v1:")==0){
                    const auto h=gpu::Health::load(dir,request.device);
                    return !render_research::gpu_enabled(dir)||!render_research::options(dir).apply||
                        h.paused()||(h.mask&gpu::stream_bit)||current->lookup(r.id,saved);
                }
                return (r.id.find("gpu-study-memory:v1:")==0||r.id.find("dx12-time:v1:")==0||r.id.find("dx12-bench:v1:")==0||
                        r.id.find("dx12-vertices:v1:")==0)&&current->lookup(r.id,saved);
            }),batch.end());
            if(!batch.empty()&&!current->record_and_save(std::move(batch),path,result.changed,true))
                return fail("Learning update failed. Check space and file permissions.");
            if(result.checked_gpu&&!result.after.same(protected_state)){
                if(cancelled||!enabled(dir)||!render_research::gpu_enabled(dir))
                    return fail("Learning cancelled.");
                ++result.after.revision;
                if(!result.after.save(dir,request.device))
                    return fail("Cannot save GPU health. No shaders activated.");
            }
        }
        if(cancelled || !enabled(dir))return fail("Learning cancelled.");
        if(result.checked_render && !render_research::options(dir).apply)result.plan={};
        if(!render_research::options(dir).apply||!render_research::gpu_enabled(dir))result.shader.filters.reset();
        result.snapshot=std::move(current);
        if(result.detail.empty())
            result.detail=result.changed ? "Failure observation saved" : "No new observations";
        return result;
    } catch(...) {
        return fail("Local learning was interrupted. Check the learning file.");
    }
}

} // namespace mtb::ai::v2::automatic
