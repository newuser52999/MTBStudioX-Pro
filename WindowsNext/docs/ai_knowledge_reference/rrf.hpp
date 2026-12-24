// Project V9. Original standalone reference; not runtime wired.
// Copyright (c) 2026 MTBSTUDIOX — MTBSTUDIOX PRO.
#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <span>
#include <stdexcept>
#include <vector>
namespace mtb::knowledge {
struct Ranked { std::uint64_t id; double score; };
inline std::vector<Ranked> fuse(
    std::span<const std::vector<std::uint64_t>> lists,
    std::size_t limit, double c = 60.0) {
    if (!(c >= 1.0 && c <= 1000000.0) || lists.size() > 16 || limit > 4096)
        throw std::invalid_argument("fusion bounds");
    std::map<std::uint64_t, double> scores;
    for (const auto& list : lists) {
        if (list.size() > 4096) throw std::invalid_argument("rank bounds");
        std::map<std::uint64_t, bool> seen;
        for (std::size_t i = 0; i < list.size(); ++i) {
            if (seen.emplace(list[i], true).second)
                scores[list[i]] += 1.0 / (c + static_cast<double>(i + 1));
        }
    }
    std::vector<Ranked> out;
    out.reserve(scores.size());
    for (const auto& [id, score] : scores) out.push_back({id, score});
    std::sort(out.begin(), out.end(), [](const Ranked& a, const Ranked& b) {
        return a.score == b.score ? a.id < b.id : a.score > b.score;
    });
    if (out.size() > limit) out.resize(limit);
    return out;
}
}
