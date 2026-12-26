#pragma once
#include "resize_experiment.hpp"

// Bounded CPU study for a row consumer (e.g. an encoder). Count only live
// output pixel bytes. Source, reference, allocator and driver memory are
// deliberately excluded. This does not change the editor's memory guard.
namespace mtb::ai::v2::strip_lab {
using resize_lab::Bytes;
inline constexpr unsigned budget=4096, trials=12;
inline constexpr char version[]="row-stream-v1";
struct Shape { unsigned w,h,dw,dh; };

struct Measurement {
    unsigned bytes=0, strips=0;
    bool exact=false;
    std::string fingerprint;
};

inline unsigned fitting_rows(unsigned width) {
    return width ? (budget/4)/width : 0;
}

// Experimental sink writes whole rows, always sampling at global output
// coordinates. Compare each strip before discarding it. This catches seams
// as well as numerical differences, including at the final partial strip.
inline Measurement stream(const Shape& shape, const Bytes& source, const Bytes& reference,
                          unsigned rows) {
    const auto [w,h,dw,dh]=shape;
    if(!w||!h||!dw||!dh||w>256||h>256||dw>256||dh>256||!rows||rows>256||
       source.size()!=w*h*4u||reference.size()!=dw*dh*4u)
        throw std::invalid_argument("invalid streaming test input");
    rows=std::min(rows,dh);
    Bytes buffer(rows*dw*4u);
    Measurement result{static_cast<unsigned>(buffer.size()),0,true,{}};
    for(unsigned start=0;start<dh;start+=rows) {
        const unsigned count=std::min(rows,dh-start);
        for(unsigned line=0;line<count;++line) {
            const auto sy=std::clamp((start+line+0.5)*h/dh-0.5,0.0,double(h-1));
            const auto y=unsigned(sy), next_y=std::min(y+1,h-1);
            const double fy=sy-y;
            for(unsigned col=0;col<dw;++col) {
                const auto sx=std::clamp((col+0.5)*w/dw-0.5,0.0,double(w-1));
                const auto x=unsigned(sx), next_x=std::min(x+1,w-1);
                const double fx=sx-x;
                for(unsigned c=0;c<4;++c) {
                    auto sample=[&,width=w](unsigned row) {
                        const auto offset=row*width*4u+c;
                        return source[offset+4*x]*(1-fx)+source[offset+4*next_x]*fx;
                    };
                    buffer[4*(line*dw+col)+c]=static_cast<std::uint8_t>(
                        std::lround(sample(y)*(1-fy)+sample(next_y)*fy));
                }
            }
        }
        const auto size=count*dw*4u;
        if(!std::equal(buffer.begin(),buffer.begin()+size,reference.begin()+start*dw*4u))
            result.exact=false;
        ++result.strips;
    }
    if(result.exact)result.fingerprint=resize_lab::fingerprint(reference);
    return result;
}

struct Panel {
    Shape shape;
    Bytes input,reference;
    Panel(Shape s,unsigned seed):shape(s) {
        if(!s.w||!s.h||!s.dw||!s.dh||s.w>256||s.h>256||s.dw>256||s.dh>256)
            throw std::invalid_argument("invalid streaming dimensions");
        input.resize(4u*s.w*s.h);
        std::mt19937 rng(seed);
        for(auto& value:input)value=static_cast<std::uint8_t>(rng());
        if(!upscale::resize_rgba(input,s.w,s.h,s.dw,s.dh,reference))
            throw std::runtime_error("streaming baseline unavailable");
    }
    Measurement evaluate(unsigned rows) const { return stream(shape,input,reference,rows); }
};

struct Report {
    bool verified=false;
    unsigned peak=0,baseline_peak=0;
    unsigned checks=0;
    std::string audit;
    double minimum_reduction=1;
};

// Synthesize a row count from a bounded numeric proposal. Adjust
// the proposal until the largest whole-row buffer within budget is found.
// The method is then frozen and tested on twelve different shapes.
inline unsigned tune(const Panel& panel,unsigned proposal,std::string& audit) {
    if(!proposal||proposal>64)return 0;
    unsigned low=1,high=panel.shape.dh,best=0;
    auto current=std::min(proposal,high);
    while(low<=high) {
        const auto measured=panel.evaluate(current);
        audit+=std::to_string(current)+"rows/"+std::to_string(measured.bytes)+"B ";
        if(!measured.exact)return 0;
        if(measured.bytes>budget)high=current-1;
        else {best=current;low=current+1;}
        current=low+(high>=low ? (high-low)/2 : 0);
    }
    return best;
}

template<class Routine>
inline Report validate(unsigned cap,Routine routine) {
    Report r;
    if(!cap||cap>64)return r;
    for(unsigned i=0;i<trials;++i) {
        const Shape s{i==0 ? 1u : 18u+i*17u,i==1 ? 1u : 157u-i*9u,37u+13u*i,55u+7u*i};
        const Panel test(s,11897+i);
        const auto rows=std::min(cap,fitting_rows(s.dw));
        const auto baseline=static_cast<unsigned>(test.reference.size());
        const auto result=routine(test,rows);
        const auto repeat=routine(test,rows);
        if(!result.exact||!repeat.exact||result.fingerprint!=repeat.fingerprint||
           !result.bytes||result.bytes!=repeat.bytes||result.bytes>budget||
           result.bytes!=rows*s.dw*4u||result.strips!=(s.dh+rows-1)/rows||
           result.bytes>=baseline)return r;
        r.peak=std::max(r.peak,result.bytes);
        r.baseline_peak=std::max(r.baseline_peak,baseline);
        r.minimum_reduction=std::min(r.minimum_reduction,1.0-double(result.bytes)/baseline);
        ++r.checks;
        r.audit+=std::to_string(i)+" "+resize_lab::fingerprint(test.input)+" "+result.fingerprint+
            " "+std::to_string(rows)+" "+std::to_string(baseline)+" "+std::to_string(result.bytes)+"\n";
    }
    r.verified=r.checks==trials && r.minimum_reduction>=0.25;
    return r;
}
} // namespace mtb::ai::v2::strip_lab
