// Project V9, C++20 standalone reference; not runtime wired.
#pragma once
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <algorithm>
namespace mtb::knowledge {
inline double bm25(std::uint64_t n, std::uint64_t df, std::uint64_t tf,
                   std::uint64_t length, double avg, double k=1.2, double b=0.75) {
    if (!n || df>n || tf>length || (tf && !df) ||
        !std::isfinite(avg) || avg<=0 || avg>1e12 ||
        !std::isfinite(k) || k<=0 || k>100 ||
        !(b>=0 && b<=1)) throw std::invalid_argument("BM25 inputs");
    if (!tf) return 0;
    const double idf=std::log1p((static_cast<double>(n-df)+0.5)/(static_cast<double>(df)+0.5));
    const double f=static_cast<double>(tf);
    return idf*f*(k+1)/(f+k*(1-b+b*static_cast<double>(length)/avg));
}
inline double cosine(std::span<const float> a, std::span<const float> b) {
    if (a.empty() || a.size()!=b.size() || a.size()>65536)
        throw std::invalid_argument("embedding dimensions");
    double dot=0, aa=0, bb=0;
    for (std::size_t i=0;i<a.size();++i) {
        const double x=a[i], y=b[i];
        if (!std::isfinite(x)||!std::isfinite(y))
            throw std::invalid_argument("nonfinite embedding");
        dot+=x*y; aa+=x*x; bb+=y*y;
    }
    if (aa==0 || bb==0) return 0;
    return std::clamp(dot/(std::sqrt(aa)*std::sqrt(bb)),-1.0,1.0);
}
}
