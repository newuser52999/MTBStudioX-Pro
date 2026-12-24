#pragma once
// Reproduce image reduction failures on generated inputs only. Neither the
// model nor the evidence store can supply executable code or file paths.
#include "../area_resize.hpp"
#include "../mtb_ai_creative_experiment_ledger.hpp"
#include "ai_knowledge_learning.hpp"
#include <array>
#include <random>
#include <stdexcept>

namespace mtb::ai::v2::resize_lab {

using Bytes = std::vector<std::uint8_t>;
enum class Filter { Baseline, Point, Box, Mask, Coverage };
inline constexpr std::array<Filter,4> candidates{
    Filter::Point, Filter::Box, Filter::Mask, Filter::Coverage};
inline constexpr char task[] = "sprite-rgba-reduction";
inline constexpr char version[] = "rgba-area-v2";
inline constexpr unsigned samples = 12;
inline constexpr unsigned discovery_seed = 4253, validation_seed = 79031;

inline const char* name(Filter filter) {
    switch(filter) {
    case Filter::Point: return "Point";
    case Filter::Box: return "Box";
    case Filter::Mask: return "Mask";
    case Filter::Coverage: return "Coverage";
    default: return "Bilinear";
    }
}

inline std::string toolchain() {
#if defined(_MSC_VER)
    return "MSVC-" + std::to_string(_MSC_FULL_VER);
#elif defined(__VERSION__)
    return __VERSION__;
#else
    return "C++17";
#endif
}

inline std::string architecture() {
#if defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#else
    return "other-cpu";
#endif
}

inline std::string study_key(const std::string& version_name) {
    return version_name+":"+learning_detail::hex64(
        learning_detail::fnv1a64(architecture()+"/"+toolchain()));
}

struct Tile {
    unsigned width, height, factor; // output size and integer reduction ratio
    Bytes pixels;
};

// Every sample contains both opaque detail and hidden RGB at an alpha edge.
// Only validation uses the larger ratios, non-square rows.
inline std::vector<Tile> corpus(unsigned seed, unsigned index) {
    std::mt19937 rng(seed + index);
    std::vector<Tile> result;
    for(unsigned kind=0; kind<5; ++kind) {
        const bool held = seed == validation_seed;
        Tile t{held ? 5u : 3u, 3u, 2u + (index+kind)%(held ? 4u : 2u), {}};
        const auto w = t.width*t.factor, h = t.height*t.factor;
        for(unsigned y=0; y<h; ++y) for(unsigned x=0; x<w; ++x) {
            const unsigned alpha = kind==0 ? 255u : kind==1 ? ((x+y)%2)*255u :
                kind==2 ? 0u : kind==3 ? (rng()%256u) : 255u;
            for(unsigned c=0; c<3; ++c)
                t.pixels.push_back(static_cast<std::uint8_t>(kind==4 ? 50u+c : rng()%256u));
            t.pixels.push_back(static_cast<std::uint8_t>(alpha));
        }
        result.push_back(std::move(t));
    }
    return result;
}

// Exercise the shipping kernels on small, reproducible fixtures.
inline Bytes reduce(const Tile& t, Filter filter) {
    const auto f=t.factor, w=t.width*f, h=t.height*f;
    if(!t.width || !t.height || t.width>32 || t.height>32 || f<2 || f>5 ||
       t.pixels.size()!=w*h*4u) throw std::invalid_argument("invalid test tile");
    Bytes out;
    if(filter==Filter::Baseline) {
        if(!upscale::resize_rgba(t.pixels,w,h,t.width,t.height,out))
            throw std::runtime_error("CPU baseline unavailable");
        return out;
    }
    if(filter==Filter::Coverage || filter==Filter::Box) {
        if(!upscale::area_resize(t.pixels,w,h,t.width,t.height,out,filter==Filter::Coverage))
            throw std::runtime_error("Area kernel unavailable");
        return out;
    }
    for(unsigned y=0; y<t.height; ++y) for(unsigned x=0; x<t.width; ++x) {
        unsigned sum[3]{}, weights=0, opacity=0;
        for(unsigned j=0; j<f; ++j) for(unsigned i=0; i<f; ++i) {
            if(filter==Filter::Point && (j!=f/2 || i!=f/2)) continue;
            const auto p=4*((y*f+j)*w+x*f+i);
            const unsigned a=t.pixels[p+3];
            const unsigned weight=filter==Filter::Mask ? unsigned(a!=0) : 1u;
            for(unsigned c=0; c<3; ++c) sum[c]+=weight*t.pixels[p+c];
            weights+=weight;
            opacity+=a;
        }
        for(auto s:sum) out.push_back(static_cast<std::uint8_t>(weights ? (s+weights/2)/weights : 0));
        const unsigned count=filter==Filter::Point ? 1u : f*f;
        out.push_back(static_cast<std::uint8_t>((opacity+count/2)/count));
    }
    return out;
}

struct Score {
    unsigned errors=0, channels=0;
    double accuracy() const { return channels ? 1.0-double(errors)/channels : 0.0; }
};

// Independent conservation checks, accumulated in source scan order. Check
// the rounding interval of the reported result instead of calling a filter
// to derive the expected image. Hidden color is zero for empty footprints.
inline Score check(const Tile& t, const Bytes& out) {
    if(out.size()!=4*t.width*t.height) throw std::runtime_error("wrong output shape");
    std::vector<std::array<int,4>> totals(t.width*t.height);
    for(std::size_t p=0; p<t.pixels.size()/4; ++p) {
        const auto row=p/(t.width*t.factor), col=p%(t.width*t.factor);
        auto& block=totals[(row/t.factor)*t.width+col/t.factor];
        const int a=t.pixels[4*p+3];
        block[3]+=a;
        for(unsigned c=0;c<3;++c) block[c]+=t.pixels[4*p+c]*a;
    }
    Score score;
    for(std::size_t i=0;i<out.size();++i) {
        const auto& block=totals[i/4];
        const int divisor=i%4==3 ? int(t.factor*t.factor) : block[3];
        const int delta=2*(block[i%4]-out[i]*divisor);
        if(divisor ? (delta < -divisor || delta >= divisor) : out[i]!=0) ++score.errors;
        ++score.channels;
    }
    return score;
}

inline std::string fingerprint(const Bytes& bytes) {
    return learning_detail::hex64(learning_detail::fnv1a64(
        std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size())));
}

struct Trial {
    Score score;
    std::string input, output;
};

template<class Kernel>
inline Trial measure(const std::vector<Tile>& tiles, Filter f, Kernel kernel) {
    Trial result;
    for(const auto& tile:tiles) {
        const auto pixels=kernel(tile,f);
        const auto observed=check(tile,pixels);
        result.score.errors+=observed.errors;
        result.score.channels+=observed.channels;
        result.input+=fingerprint(tile.pixels);
        result.output+=fingerprint(pixels);
    }
    return result;
}

struct Search {
    Trial baseline;
    Filter winner=Filter::Baseline;
    std::vector<std::pair<Filter,Trial>> attempts;
};

// A proposal only sets the first experiment. Search the finite neighborhood
// and retain the lowest observed error. No validation data enters selection.
inline Search search(Filter first) {
    const auto discovery=corpus(discovery_seed,0);
    Search result;
    result.baseline=measure(discovery,Filter::Baseline,reduce);
    unsigned lowest=result.baseline.score.errors;
    auto order=candidates;
    const auto it=std::find(order.begin(),order.end(),first);
    if(it!=order.end()) std::rotate(order.begin(),it,order.end());
    for(auto f:order) {
        auto trial=measure(discovery,f,reduce);
        if(trial.score.errors<lowest) {
            result.winner=f;
            lowest=trial.score.errors;
        }
        result.attempts.emplace_back(f,std::move(trial));
    }
    return result;
}

struct Validation {
    creative::CreativeExperimentLedger ledger;
    creative::ExperimentComparison comparison;
    Score baseline, candidate;
    bool verified=false;
    std::string reason;
    std::string fingerprints;
};

inline void add_run(creative::CreativeExperimentLedger& ledger, const Trial& run,
                    Filter filter, unsigned index, const std::string& corpus_id) {
    creative::ExperimentRecord record;
    record.algorithm_id=name(filter);
    record.experiment_id=record.algorithm_id+"-"+std::to_string(index);
    record.task_fingerprint=task;
    record.algorithm_version=version;
    record.benchmark_version=version;
    record.source_revision=filter==Filter::Baseline ? "cpu_upscale.hpp:resize_rgba-v1" :
        (filter==Filter::Coverage || filter==Filter::Box ? "area_resize.hpp:area_resize-v1" :
         "resize_experiment.hpp:reduce-v1");
    record.hardware_profile="CPU/"+architecture();
    record.runtime_configuration="scalar RGBA8, integer reduction";
    record.input_fingerprint=corpus_id;
    record.random_seed=validation_seed;
    record.toolchain_fingerprint=toolchain();
    record.measurement_protocol="one disjoint panel per index, channel conservation, nearest half up";
    record.output_hash=run.output;
    record.evidence_reference="generated/"+std::string(version)+"/"+std::to_string(index)+"/"+run.input;
    // A completed measurement may have poor accuracy. Never discard one.
    record.outcome=creative::ExperimentOutcome::Succeeded;
    record.quality.visual_quality=run.score.accuracy();
    record.quality.structural_quality=1.0; // check() rejected any malformed output
    record.quality.functional_quality=run.score.errors ? 0.0 : 1.0;
    // No claims about performance or resource usage.
    if(!ledger.add(record)) throw std::runtime_error("benchmark ledger rejected a sample");
}

template<class Kernel>
inline Validation validate(Filter proposed, Kernel kernel) {
    Validation result;
    if(std::find(candidates.begin(),candidates.end(),proposed)==candidates.end()) {
        result.reason="No improvement on discovery inputs.";
        return result;
    }
    std::array<std::pair<Trial,Trial>,samples> runs;
    std::string corpus_id;
    for(unsigned i=0;i<samples;++i) {
        const auto tiles=corpus(validation_seed,i);
        auto& pair=runs[i];
        pair.first=measure(tiles,Filter::Baseline,reduce);
        pair.second=measure(tiles,proposed,kernel);
        const auto replay=measure(tiles,proposed,kernel);
        if(replay.output!=pair.second.output || pair.second.input!=pair.first.input) {
            result.reason="Replay or paired input mismatch.";
            return result;
        }
        corpus_id+=pair.first.input;
    }
    corpus_id=learning_detail::hex64(learning_detail::fnv1a64(corpus_id));
    for(unsigned i=0;i<samples;++i) {
        const auto& a=runs[i].first;
        const auto& b=runs[i].second;
        add_run(result.ledger,a,Filter::Baseline,i,corpus_id);
        add_run(result.ledger,b,proposed,i,corpus_id);
        result.fingerprints+=std::to_string(i)+" "+a.input+" "+a.output+" "+b.output+
            " "+std::to_string(a.score.errors)+" "+std::to_string(b.score.errors)+"\n";
        result.baseline.errors+=a.score.errors;
        result.baseline.channels+=a.score.channels;
        result.candidate.errors+=b.score.errors;
        result.candidate.channels+=b.score.channels;
    }
    creative::ExperimentPolicy policy;
    policy.minimum_samples=samples;
    policy.minimum_improvement=0.02;
    policy.maximum_failure_rate=0;
    result.comparison=result.ledger.compare(name(proposed),name(Filter::Baseline),task,version);
    const bool eligible=result.ledger.eligible_for_review(name(proposed),name(Filter::Baseline),
        task,version,policy,&result.reason);
    result.verified=eligible && !result.candidate.errors && result.baseline.errors>0 &&
        result.baseline.channels==result.candidate.channels && result.candidate.channels>0;
    if(result.candidate.errors) result.reason="Candidate violated a held-out conservation check.";
    return result;
}

} // namespace mtb::ai::v2::resize_lab
