#pragma once
#include "strip_experiment.hpp"
#include <algorithm>
#include <initializer_list>
#include <optional>
#include <sstream>
#include <unordered_set>

namespace mtb::ai::v2::measurements {

enum class Field { ResizeName, StreamName, ErrorsBefore, ErrorsAfter, Channels,
                   BytesBefore, BytesAfter, Images };

// Only handle direct, single-fact questions about these two CPU studies.
// Requests for explanations, comparisons or unrelated metrics stay with the model.
inline std::optional<Field> question(const std::string& prompt) {
    if(prompt.empty()||prompt.size()>384||std::count(prompt.begin(),prompt.end(),'?')>1)
        return {};
    const auto normalized=learning_detail::normalize(prompt);
    std::istringstream input(normalized);
    std::unordered_set<std::string> words;
    for(std::string term;input>>term;)words.insert(term);
    auto any=[&](std::initializer_list<const char*> terms){
        for(auto term:terms)if(words.count(term))return true;
        return false;
    };
    if(!any({"what","which","name","identify","many","much"})||
       !any({"verified","tested","experiment","benchmark","trial","study","record"})||
       any({"why","explain","compare","difference","percent","percentage","ratio","saved",
            "faster","slower","time","speed","gpu","dx12","vram","ram","fps","code","write",
            "recommend","should","would","could","unverified","not","both","kib","mib","kb","mb",
            "project","artist","author","file","filename","version","license","timestamp","date",
            "accuracy","duration","latency","implementation","parameters","versus","vs"}))
        return {};
    const bool resize=any({"resize","resizing","reduction","sprite","bilinear","rgba8","coverage"});
    const bool stream=any({"rowstream","streaming","scanlines","buffer","rows","scanline"});
    if(resize==stream)return {};
    const bool before=any({"before","original","initial","baseline"});
    const bool after=any({"after","final","remained","remaining","improved"});
    if(before&&after)return {};
    if(any({"number","many","much","count","total","peak","bytes","errors"})&&
       !any({"name","identify"})){
        if(resize){
            if(any({"errors","error"})){
                if(before!=after)return before?Field::ErrorsBefore:Field::ErrorsAfter;
            }else if(any({"channels"})&&!before&&!after)return Field::Channels;
        }else{
            if(any({"bytes","storage","peak"})){
                if(before!=after)return before?Field::BytesBefore:Field::BytesAfter;
            }else if(any({"images","panels"})&&!before&&!after)return Field::Images;
        }
        return {};
    }
    if(before||after||!any({"algorithm","method","filter"}))return {};
    if(!any({"name","identify","which"})&&normalized.find("what is ")!=0&&
       normalized.find("what was ")!=0)return {};
    return resize?Field::ResizeName:Field::StreamName;
}

struct Answer { std::string value,unit; };

// Rebuild the typed measurements from the versioned fixtures, once on demand.
// The model, free-form explanations and the discovery failure record are not
// authoritative for the held-out baseline. Check the entire replay manifest.
inline std::optional<Answer> read(Field field,const AlgorithmLearningRecord& record) {
    namespace lab=resize_lab;
    if(!record.verified||record.outcome!=LearningOutcome::Succeeded||
       record.benchmark_evidence!=BenchmarkEvidenceKind::Measured||
       record.studio!=StudioDomain::Shared||record.hardware_backend!="CPU"||
       record.hardware_architecture!=lab::architecture()||
       record.hardware_runtime_version!=lab::toolchain())return {};
    const auto matches=[&](const std::string& audit){
        const auto& source=record.provenance;
        return !audit.empty()&&source.size()>=audit.size()&&
            source.compare(source.size()-audit.size(),audit.size(),audit)==0;
    };
    if(field==Field::ResizeName||field==Field::ErrorsBefore||
       field==Field::ErrorsAfter||field==Field::Channels){
        if(record.id!="verified:"+lab::study_key(lab::version)||
           record.algorithm_id!=lab::name(lab::Filter::Coverage)||record.metric_name!="channel_errors")return {};
        static const auto report=lab::validate(lab::Filter::Coverage,lab::reduce);
        if(!report.verified||record.metric_value!=report.candidate.errors||!matches(report.fingerprints))return {};
        if(field==Field::ResizeName)return Answer{record.algorithm_id,"sprite resize method"};
        if(field==Field::Channels)return Answer{std::to_string(report.candidate.channels),"held-out channels"};
        return field==Field::ErrorsBefore?
            Answer{std::to_string(report.baseline.errors),"Bilinear channel errors"}:
            Answer{std::to_string(report.candidate.errors),"Coverage channel errors"};
    }
    if(record.id!="verified:"+lab::study_key(strip_lab::version)||
       record.algorithm_id!="RowStream"||record.metric_name!="peak_output_pixel_bytes")return {};
    static const auto report=[]{
        std::string audit;
        const auto cap=strip_lab::tune(strip_lab::Panel({91,137,64,96},4004),1,audit);
        return strip_lab::validate(cap,[](const auto& panel,unsigned rows){return panel.evaluate(rows);});
    }();
    if(!report.verified||record.metric_value!=report.peak||!matches(report.audit))return {};
    if(field==Field::StreamName)return Answer{record.algorithm_id,"output buffer method"};
    if(field==Field::Images)return Answer{std::to_string(report.checks),"reference images"};
    return field==Field::BytesBefore?
        Answer{std::to_string(report.baseline_peak),"original peak output pixel bytes"}:
        Answer{std::to_string(report.peak),"RowStream peak output pixel bytes"};
}

} // namespace mtb::ai::v2::measurements
