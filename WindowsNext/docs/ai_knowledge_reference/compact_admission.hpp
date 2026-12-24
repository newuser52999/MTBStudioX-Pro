// Original C++20 reference, Project V9. Not runtime wired.
#pragma once
#include <cstdint>
#include <span>
#include <optional>
namespace mtb::knowledge {
enum class Mode { Native, LocalAI, Hybrid };
enum class Kind { Native, LocalModel, External };
struct Candidate {
    std::uint32_t id;
    Kind kind;
    std::uint64_t peak_bytes;
    std::uint32_t quality;
    std::uint32_t latency_ms;
    bool available;
};
struct Request {
    Mode mode;
    std::uint64_t free_bytes, reserve_bytes;
    std::uint32_t minimum_quality, max_latency_ms;
    bool internet, external_approved, disclosure_approved, cost_approved;
};
inline std::optional<Candidate> admit(std::span<const Candidate> candidates, const Request& r) {
    if (candidates.size()>256 || r.free_bytes<r.reserve_bytes) return {};
    const auto budget=r.free_bytes-r.reserve_bytes;
    std::optional<Candidate> best;
    for (const auto& c:candidates) {
        if (!c.available || c.quality<r.minimum_quality ||
            c.latency_ms>r.max_latency_ms || c.peak_bytes>budget) continue;
        if (r.mode==Mode::Native && c.kind!=Kind::Native) continue;
        if (r.mode==Mode::LocalAI && c.kind!=Kind::LocalModel) continue;
        if (c.kind==Kind::External && !(r.mode==Mode::Hybrid && r.internet &&
            r.external_approved && r.disclosure_approved && r.cost_approved)) continue;
        if (!best || c.kind<best->kind ||
            (c.kind==best->kind && (c.peak_bytes<best->peak_bytes ||
            (c.peak_bytes==best->peak_bytes && (c.latency_ms<best->latency_ms ||
            (c.latency_ms==best->latency_ms && c.id<best->id)))))) best=c;
    }
    return best;
}
}
