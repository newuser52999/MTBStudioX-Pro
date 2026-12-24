#pragma once

// MTBStudioX Pro — durable Hybrid Intelligence knowledge and algorithm-learning store.
// C++20, standard library only. Knowledge is reference data, not executable code.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iomanip>
#include <limits>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <vector>

namespace mtb::ai::v2 {

enum class StudioDomain : std::uint8_t { Shared, Game, Asset3D, Animation, Movie, Simulation };
enum class LearningOutcome : std::uint8_t { Succeeded, Partial, Failed };

namespace learning_detail {
inline std::uint64_t fnv1a64(std::string_view s) noexcept {
  std::uint64_t h = 14695981039346656037ull;
  for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
  return h;
}
inline std::string hex64(std::uint64_t value) {
  std::ostringstream out;
  out << std::hex << std::setfill('0') << std::setw(16) << value;
  return out.str();
}
inline std::string normalize(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (unsigned char c : input) {
    if (c >= 'A' && c <= 'Z') out.push_back(static_cast<char>(c - 'A' + 'a'));
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out.push_back(static_cast<char>(c));
    else if (!out.empty() && out.back() != ' ') out.push_back(' ');
  }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}
inline std::vector<std::string> terms(std::string_view text) {
  std::vector<std::string> out;
  std::istringstream in(normalize(text));
  std::string word;
  while (in >> word) {
    if (word.size() > 3 && word.ends_with("ies")) word.replace(word.size()-3,3,"y");
    else if (word.size() > 4 && word.ends_with("ing")) word.erase(word.size()-3);
    else if (word.size() > 3 && word.ends_with('s')) word.pop_back();
    if (word.size() < 2) continue;
    // Preserve every occurrence: BM25 needs true within-document term frequency.
    out.push_back(std::move(word));
  }
  return out;
}
inline std::vector<std::string> unique_terms(std::string_view text) {
  auto all = terms(text);
  std::vector<std::string> unique;
  unique.reserve(all.size());
  for (auto& term : all) {
    if (std::find(unique.begin(), unique.end(), term) == unique.end())
      unique.push_back(std::move(term));
  }
  return unique;
}
inline bool valid_domain(StudioDomain d) noexcept {
  return static_cast<unsigned>(d) <= static_cast<unsigned>(StudioDomain::Simulation);
}
inline bool atomic_write(const std::filesystem::path& path, std::string_view bytes) {
  if (path.empty()) return false;
  std::error_code ec;
  if (!path.parent_path().empty()) {
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;
  }
  auto tmp = path; tmp += ".tmp";
  auto bak = path; bak += ".bak";
  std::filesystem::remove(tmp, ec); ec.clear();
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.flush();
    if (!out) { out.close(); std::filesystem::remove(tmp, ec); return false; }
  }
  if (std::filesystem::exists(path, ec) && !ec) {
    std::filesystem::copy_file(path, bak, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) { std::filesystem::remove(tmp, ec); return false; }
  }
#ifdef _WIN32
  // Replace the destination atomically; never delete the previous primary first.
  // The .bak copy above remains available for recovery if replacement fails.
  if (!::MoveFileExW(tmp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    std::filesystem::remove(tmp, ec);
    return false;
  }
  return true;
#else
  std::filesystem::rename(tmp, path, ec);
  if (ec) {
    std::filesystem::remove(tmp, ec);
    return false; // Existing primary remains untouched on failure.
  }
  return true;
#endif
}
inline bool read_checked(const std::filesystem::path& path, std::string_view magic,
                         std::string& payload, std::uintmax_t max_bytes = 32ull*1024ull*1024ull) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec) || ec) return false;
  const auto size = std::filesystem::file_size(path, ec);
  if (ec || size < magic.size() || size > max_bytes) return false;
  std::ifstream in(path, std::ios::binary);
  std::string header_magic, checksum;
  unsigned version = 0;
  if (!(in >> header_magic >> version >> checksum) || header_magic != magic ||
      version != 1 || checksum.size() != 16) return false;
  std::string ignored;
  std::getline(in, ignored);
  std::ostringstream rest; rest << in.rdbuf();
  auto candidate = rest.str();
  if (hex64(fnv1a64(candidate)) != checksum) return false;
  payload = std::move(candidate);
  return true;
}
inline std::string wrap(std::string_view magic, std::string_view payload) {
  return std::string(magic) + " 1 " + hex64(fnv1a64(payload)) + "\n" + std::string(payload);
}
} // namespace learning_detail

struct KnowledgeEntry {
  std::string id;
  std::string domain;
  std::string title;
  std::string content;
  std::vector<std::string> tags;
  std::string source;
  bool verified = false;
  std::uint32_t confidence = 0;
  std::uint64_t timestamp = 0;
};

struct KnowledgeMatch {
  KnowledgeEntry entry;
  double score = 0.0;
  std::string match_explanation;
};

class EnhancedKnowledgeBase final {
  mutable std::mutex mutex_;
  std::vector<KnowledgeEntry> entries_;
  static constexpr std::size_t kMaxEntries = 8192;

  static bool valid(const KnowledgeEntry& e) {
    if (e.id.empty() || e.id.size() > 192 || e.domain.size() > 64 ||
        e.title.empty() || e.title.size() > 512 || e.content.empty() ||
        e.content.size() > 65536 || e.source.size() > 2048 || e.tags.size() > 64)
      return false;
    for (const auto& t : e.tags) if (t.empty() || t.size() > 128) return false;
    return true;
  }
public:
  bool upsert(const KnowledgeEntry& e) {
    if (!valid(e)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& current : entries_) if (current.id == e.id) { current = e; return true; }
    if (entries_.size() >= kMaxEntries) return false;
    entries_.push_back(e);
    return true;
  }

  std::size_t size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_.size();
  }

  void seed_defaults() {
    (void)upsert({"builtin:bm25", "shared", "BM25 retrieval",
      "Use BM25 term-frequency saturation and document-length normalization for lexical retrieval. "
      "Evaluate with a fixed query set and compare ranking quality against the previous retriever.",
      {"retrieval","bm25","search","ranking"}, "builtin:mtb-ai", true, 100, 1});
    (void)upsert({"builtin:learning-evidence", "shared", "Evidence-based algorithm learning",
      "Store algorithm formulas, provenance, licence, parameter ranges, benchmark metrics, hardware, "
      "limitations and failure root causes separately from executable implementations.",
      {"learning","algorithms","provenance","benchmark","failure"}, "builtin:mtb-ai", true, 100, 1});
  }

  std::vector<KnowledgeMatch> search_bm25(
      std::string_view query, StudioDomain target, bool strict_domain,
      std::size_t limit, bool verified_only) const {
    if (limit == 0) return {};
    const auto q = learning_detail::unique_terms(query);
    if (q.empty()) return {};
    std::lock_guard<std::mutex> lock(mutex_);
    struct Doc { std::vector<std::string> terms; double length = 0; };
    std::vector<Doc> docs(entries_.size());
    std::vector<std::size_t> df(q.size(), 0);
    double avg_len = 0.0;
    for (std::size_t i=0; i<entries_.size(); ++i) {
      std::string text = entries_[i].title + " " + entries_[i].content;
      for (const auto& tag : entries_[i].tags) text += " " + tag;
      docs[i].terms = learning_detail::terms(text);
      docs[i].length = static_cast<double>(docs[i].terms.size());
      avg_len += docs[i].length;
      for (std::size_t j=0; j<q.size(); ++j)
        if (std::find(docs[i].terms.begin(), docs[i].terms.end(), q[j]) != docs[i].terms.end()) ++df[j];
    }
    const double n = static_cast<double>(entries_.size());
    avg_len = n > 0 ? avg_len/n : 1.0;
    std::vector<KnowledgeMatch> hits;
    for (std::size_t i=0; i<entries_.size(); ++i) {
      const auto& e = entries_[i];
      if (verified_only && !e.verified) continue;
      if (strict_domain && e.domain != "shared") {
        const char* wanted = target == StudioDomain::Game ? "game" :
          target == StudioDomain::Asset3D ? "asset3d" :
          target == StudioDomain::Animation ? "animation" :
          target == StudioDomain::Movie ? "movie" :
          target == StudioDomain::Simulation ? "simulation" : "shared";
        if (e.domain != wanted) continue;
      }
      double score = 0.0;
      std::vector<std::string> matched;
      for (std::size_t j=0; j<q.size(); ++j) {
        const auto tf = static_cast<double>(std::count(docs[i].terms.begin(), docs[i].terms.end(), q[j]));
        if (tf <= 0) continue;
        const double idf = std::log(1.0 + (n - static_cast<double>(df[j]) + 0.5) /
                                           (static_cast<double>(df[j]) + 0.5));
        constexpr double k1 = 1.5, b = 0.75;
        const double denom = tf + k1 * (1.0 - b + b * docs[i].length / std::max(1.0, avg_len));
        score += idf * (tf * (k1 + 1.0)) / denom;
        matched.push_back(q[j]);
      }
      if (score <= 0.0) continue;
      // Title matches are deliberately weighted above body-only matches.
      const auto title_terms = learning_detail::terms(e.title);
      for (const auto& term : matched)
        if (std::find(title_terms.begin(), title_terms.end(), term) != title_terms.end()) score += 0.35;
      if (e.verified) score *= 1.05;
      const double affinity = e.domain == "shared" ? 1.0 :
        ((target == StudioDomain::Game && e.domain == "game") ||
         (target == StudioDomain::Asset3D && e.domain == "asset3d") ||
         (target == StudioDomain::Animation && e.domain == "animation") ||
         (target == StudioDomain::Movie && e.domain == "movie") ||
         (target == StudioDomain::Simulation && e.domain == "simulation")) ? 1.0 : 0.85;
      score *= affinity;
      std::string why = "BM25 matched ";
      for (std::size_t j=0; j<matched.size(); ++j) {
        if (j) why += ", ";
        why += matched[j];
      }
      why += "; title weighting=";
      why += std::any_of(matched.begin(), matched.end(), [&](const auto& t) {
        return std::find(title_terms.begin(), title_terms.end(), t) != title_terms.end();
      }) ? "applied" : "not applied";
      hits.push_back({e, score, std::move(why)});
    }
    std::sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) {
      if (a.score != b.score) return a.score > b.score;
      return a.entry.id < b.entry.id;
    });
    if (hits.size() > limit) hits.resize(limit);
    return hits;
  }

  bool save_to_file(const std::filesystem::path& path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ostringstream payload;
    payload << entries_.size() << '\n';
    for (const auto& e : entries_) {
      if (!valid(e)) return false;
      payload << std::quoted(e.id) << ' ' << std::quoted(e.domain) << ' '
        << std::quoted(e.title) << ' ' << std::quoted(e.content) << ' '
        << std::quoted(e.source) << ' ' << static_cast<int>(e.verified) << ' '
        << e.confidence << ' ' << e.timestamp << ' ' << e.tags.size() << '\n';
      for (const auto& tag : e.tags) payload << std::quoted(tag) << ' ';
      payload << '\n';
    }
    const auto body = payload.str();
    return learning_detail::atomic_write(path, learning_detail::wrap("MTBKNOWLEDGE", body));
  }

  bool load_from_file(const std::filesystem::path& path,
                      std::uintmax_t max_bytes = 32ull*1024ull*1024ull) {
    std::string payload;
    if (!learning_detail::read_checked(path, "MTBKNOWLEDGE", payload, max_bytes)) return false;
    std::istringstream in(payload);
    std::size_t count = 0;
    if (!(in >> count) || count > kMaxEntries) return false;
    std::vector<KnowledgeEntry> next;
    next.reserve(count);
    std::unordered_set<std::string> ids;
    for (std::size_t i = 0; i < count; ++i) {
      KnowledgeEntry e;
      int verified = 0;
      std::size_t tags = 0;
      if (!(in >> std::quoted(e.id) >> std::quoted(e.domain) >>
        std::quoted(e.title) >> std::quoted(e.content) >> std::quoted(e.source) >>
        verified >> e.confidence >> e.timestamp >> tags) ||
        (verified != 0 && verified != 1) || tags > 64) return false;
      e.verified = verified != 0;
      e.tags.resize(tags);
      for (auto& tag : e.tags) if (!(in >> std::quoted(tag))) return false;
      if (!valid(e) || !ids.insert(e.id).second) return false;
      next.push_back(std::move(e));
    }
    in >> std::ws;
    if (!in.eof()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    entries_ = std::move(next);
    return true;
  }

  bool load_from_file_with_backup(const std::filesystem::path& path,
                      std::uintmax_t max_bytes = 32ull*1024ull*1024ull) {
    if (load_from_file(path, max_bytes)) return true;
    auto backup = path; backup += ".bak";
    return load_from_file(backup, max_bytes);
  }
};

struct AlgorithmLearningRecord {
  std::string id;
  std::string content_id;
  StudioDomain studio = StudioDomain::Shared;
  std::string algorithm_id;
  std::string profile_name;
  std::string parameters_summary;
  LearningOutcome outcome = LearningOutcome::Partial;
  std::string root_cause;
  std::string why_explanation;
  std::string metric_name;
  double metric_value = 0.0;
  std::string hardware_backend;
  double quality_score = 0.0;
  std::uint64_t tick = 0;
  bool verified = false;
  std::string formula;
  std::string implementation_reference;
  std::string provenance;
  std::string licence;
  std::vector<std::string> tags;
};

class EnhancedEpisodicMemoryStore final {
public:
  using ApprovalVerifier = std::function<bool(
      const AlgorithmLearningRecord&, std::string_view, std::string_view, std::uint64_t)>;

private:
  mutable std::mutex mutex_;
  std::vector<AlgorithmLearningRecord> records_;
  std::size_t retired_ = 0;
  std::size_t capacity_;
  // Supplied only by the trusted application host; absent means promotion is denied.
  ApprovalVerifier approval_verifier_;
  static constexpr std::size_t kMaxField = 65536;

  static std::string canonical(const AlgorithmLearningRecord& r) {
    // Length-prefix every variable-width field. Delimiter joining is ambiguous
    // because legitimate source text, formulas and tags may contain separators.
    std::string out;
    const auto append = [&out](std::string_view value) {
      out += std::to_string(value.size());
      out.push_back(':');
      out.append(value.data(), value.size());
    };
    const auto append_number = [&append](auto value) {
      append(std::to_string(value));
    };
    append_number(static_cast<unsigned>(r.studio));
    append(r.algorithm_id);
    append(r.profile_name);
    append(r.parameters_summary);
    append_number(static_cast<unsigned>(r.outcome));
    append(r.root_cause);
    append(r.why_explanation);
    append(r.metric_name);
    std::ostringstream metric;
    metric << std::setprecision(17) << r.metric_value;
    append(metric.str());
    append(r.hardware_backend);
    append(r.formula);
    append(r.implementation_reference);
    append(r.provenance);
    append(r.licence);
    append_number(r.tags.size());
    for (const auto& tag : r.tags) append(tag);
    return out;
  }
  static bool valid(const AlgorithmLearningRecord& r) {
    const auto fields = {r.id.size(), r.algorithm_id.size(), r.profile_name.size(),
      r.parameters_summary.size(), r.root_cause.size(), r.why_explanation.size(),
      r.metric_name.size(), r.hardware_backend.size(), r.formula.size(),
      r.implementation_reference.size(), r.provenance.size(), r.licence.size()};
    if (r.id.empty() || r.id.size() > 192 || r.algorithm_id.empty() ||
        static_cast<unsigned>(r.studio) > static_cast<unsigned>(StudioDomain::Simulation) ||
        static_cast<unsigned>(r.outcome) > static_cast<unsigned>(LearningOutcome::Failed) ||
        !std::isfinite(r.metric_value) || !std::isfinite(r.quality_score) ||
        r.quality_score < 0.0 || r.quality_score > 1.0 || r.tags.size() > 64)
      return false;
    for (auto n : fields) if (n > kMaxField) return false;
    for (const auto& t : r.tags) if (t.empty() || t.size() > 128) return false;
    return true;
  }
  static std::string serialise(const std::vector<AlgorithmLearningRecord>& records,
                               std::size_t retired) {
    std::ostringstream out;
    out << records.size() << ' ' << retired << '\n';
    for (const auto& r : records) {
      out << std::quoted(r.id) << ' ' << std::quoted(r.content_id) << ' '
          << static_cast<unsigned>(r.studio) << ' ' << std::quoted(r.algorithm_id) << ' '
          << std::quoted(r.profile_name) << ' ' << std::quoted(r.parameters_summary) << ' '
          << static_cast<unsigned>(r.outcome) << ' ' << std::quoted(r.root_cause) << ' '
          << std::quoted(r.why_explanation) << ' ' << std::quoted(r.metric_name) << ' '
          << std::setprecision(17) << r.metric_value << ' ' << std::quoted(r.hardware_backend) << ' '
          << r.quality_score << ' ' << r.tick << ' ' << static_cast<int>(r.verified) << ' '
          << std::quoted(r.formula) << ' ' << std::quoted(r.implementation_reference) << ' '
          << std::quoted(r.provenance) << ' ' << std::quoted(r.licence) << ' ' << r.tags.size() << '\n';
      for (const auto& t : r.tags) out << std::quoted(t) << ' ';
      out << '\n';
    }
    return out.str();
  }
  static bool deserialise(std::string_view payload, std::vector<AlgorithmLearningRecord>& out,
                          std::size_t& retired, std::size_t cap) {
    std::istringstream in{std::string(payload)};
    std::size_t count = 0;
    if (!(in >> count >> retired) || count > cap) return false;
    std::vector<AlgorithmLearningRecord> next;
    next.reserve(count);
    std::unordered_set<std::string> ids, hashes;
    for (std::size_t i=0; i<count; ++i) {
      AlgorithmLearningRecord r;
      unsigned studio = 0, outcome = 0;
      int verified = 0;
      std::size_t tag_count = 0;
      if (!(in >> std::quoted(r.id) >> std::quoted(r.content_id) >> studio >>
        std::quoted(r.algorithm_id) >> std::quoted(r.profile_name) >>
        std::quoted(r.parameters_summary) >> outcome >> std::quoted(r.root_cause) >>
        std::quoted(r.why_explanation) >> std::quoted(r.metric_name) >> r.metric_value >>
        std::quoted(r.hardware_backend) >> r.quality_score >> r.tick >> verified >>
        std::quoted(r.formula) >> std::quoted(r.implementation_reference) >>
        std::quoted(r.provenance) >> std::quoted(r.licence) >> tag_count) ||
        studio > static_cast<unsigned>(StudioDomain::Simulation) ||
        outcome > static_cast<unsigned>(LearningOutcome::Failed) ||
        (verified != 0 && verified != 1) || tag_count > 64) return false;
      r.studio = static_cast<StudioDomain>(studio);
      r.outcome = static_cast<LearningOutcome>(outcome);
      r.verified = verified != 0;
      r.tags.resize(tag_count);
      for (auto& t : r.tags) if (!(in >> std::quoted(t))) return false;
      if (!valid(r) || !ids.insert(r.id).second) return false;
      const auto hash = learning_detail::hex64(learning_detail::fnv1a64(canonical(r)));
      if (!hashes.insert(hash).second) return false;
      if (r.content_id != hash) return false;
      next.push_back(std::move(r));
    }
    in >> std::ws;
    if (!in.eof()) return false;
    out = std::move(next);
    return true;
  }

public:
  explicit EnhancedEpisodicMemoryStore(
      std::size_t capacity = 4096, ApprovalVerifier approval_verifier = {})
      : capacity_(std::max<std::size_t>(1, capacity)),
        approval_verifier_(std::move(approval_verifier)) {}

  bool record(AlgorithmLearningRecord r, bool* deduped = nullptr) {
    if (deduped) *deduped = false;
    if (!valid(r)) return false;
    const auto canonical_text = canonical(r);
    const auto hash = learning_detail::hex64(learning_detail::fnv1a64(canonical_text));
    if (r.content_id.empty()) r.content_id = hash;
    else if (r.content_id != hash) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& current : records_) {
      if (current.content_id == r.content_id) {
        if (deduped) *deduped = true;
        return false;
      }
      if (current.id == r.id) return false;
    }
    if (records_.size() >= capacity_) {
      // Keep verified failures preferentially. Retire the lowest-value record:
      // unverified successes first, then partials, then verified successes;
      // verified failures are protected unless every candidate is a failure.
      auto rank = [](const AlgorithmLearningRecord& x) {
        if (x.outcome == LearningOutcome::Failed && x.verified) return 4;
        if (x.outcome == LearningOutcome::Failed) return 3;
        if (x.outcome == LearningOutcome::Succeeded && x.verified) return 2;
        if (x.outcome == LearningOutcome::Partial) return 1;
        return 0;
      };
      auto victim = std::min_element(records_.begin(), records_.end(),
        [&](const auto& a, const auto& b) {
          const int ra = rank(a), rb = rank(b);
          if (ra != rb) return ra < rb;
          if (a.quality_score != b.quality_score) return a.quality_score < b.quality_score;
          return a.tick < b.tick;
        });
      if (victim == records_.end()) return false;

      // Never let a lower-ranked incoming record displace stronger evidence.
      // Within the same evidence tier, prefer higher quality and then newer data.
      const int incoming_rank = rank(r);
      const int victim_rank = rank(*victim);
      if (incoming_rank < victim_rank) return false;
      if (incoming_rank == victim_rank) {
        if (r.quality_score < victim->quality_score) return false;
        if (r.quality_score == victim->quality_score && r.tick <= victim->tick)
          return false;
      }
      records_.erase(victim);
      ++retired_;
    }
    records_.push_back(std::move(r));
    return true;
  }

  std::size_t size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return records_.size();
  }
  std::size_t retired_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return retired_;
  }
  std::vector<AlgorithmLearningRecord> recall(std::string_view query,
      StudioDomain studio, std::size_t limit, bool verified_only) const {
    // Query repetition must not overweight one concept in episodic recall.
    const auto q = learning_detail::unique_terms(query);
    std::lock_guard<std::mutex> lock(mutex_);
    struct Item { AlgorithmLearningRecord record; double score; };
    std::vector<Item> ranked;
    for (const auto& r : records_) {
      if (verified_only && !r.verified) continue;
      if (r.studio != studio && r.studio != StudioDomain::Shared) continue;
      std::string corpus = r.algorithm_id + " " + r.profile_name + " " +
        r.parameters_summary + " " + r.root_cause + " " + r.why_explanation + " " +
        r.metric_name + " " + r.formula;
      for (const auto& t : r.tags) corpus += " " + t;
      const auto terms = learning_detail::terms(corpus);
      std::size_t hits = 0;
      for (const auto& term : q)
        if (std::find(terms.begin(), terms.end(), term) != terms.end()) ++hits;
      if (hits == 0 && !q.empty()) continue;
      double score = q.empty() ? 0.0 : static_cast<double>(hits)/static_cast<double>(q.size());
      if (r.verified) score += 0.2;
      if (r.outcome == LearningOutcome::Failed) score += 0.1; // preserve failure lessons in recall
      ranked.push_back({r, score});
    }
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
      if (a.score != b.score) return a.score > b.score;
      if (a.record.tick != b.record.tick) return a.record.tick > b.record.tick;
      return a.record.id < b.record.id;
    });
    std::vector<AlgorithmLearningRecord> result;
    for (std::size_t i=0; i<std::min(limit, ranked.size()); ++i)
      result.push_back(std::move(ranked[i].record));
    return result;
  }

  // Explicit reviewer-driven upgrade for an existing unverified record.
  // Model submissions cannot call this safely without a trusted human-review UI.
  bool promote_verified(std::string_view id, std::string reviewer,
                        std::string evidence, std::uint64_t verified_tick) {
    if (id.empty() || reviewer.empty() || reviewer.size() > 128 ||
        evidence.empty() || evidence.size() > 8192 || verified_tick == 0 ||
        !approval_verifier_)
      return false;

    // Snapshot first, then ask the host's trusted reviewer/authentication layer.
    // The verifier sees the exact candidate content that is about to be promoted.
    AlgorithmLearningRecord upgraded;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      auto it = std::find_if(records_.begin(), records_.end(),
        [&](const auto& r) { return r.id == id; });
      if (it == records_.end() || it->verified) return false;
      upgraded = *it;
    }
    try {
      if (!approval_verifier_(upgraded, reviewer, evidence, verified_tick)) return false;
    } catch (...) {
      return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(records_.begin(), records_.end(),
      [&](const auto& r) { return r.id == id; });
    if (it == records_.end() || it->verified ||
        it->id != upgraded.id ||
        it->content_id != upgraded.content_id ||
        canonical(*it) != canonical(upgraded) ||
        it->quality_score != upgraded.quality_score ||
        it->tick != upgraded.tick ||
        it->verified != upgraded.verified) return false;
    const std::string audit = "\n[VERIFICATION] reviewer=" + reviewer +
      "; tick=" + std::to_string(verified_tick) + "; evidence=" + evidence;
    if (upgraded.provenance.size() + audit.size() > kMaxField) return false;
    upgraded.provenance += audit;
    upgraded.verified = true;
    upgraded.tick = verified_tick;
    upgraded.content_id = learning_detail::hex64(
      learning_detail::fnv1a64(canonical(upgraded)));
    if (!valid(upgraded)) return false;
    for (auto other = records_.begin(); other != records_.end(); ++other) {
      if (other != it && (other->content_id == upgraded.content_id ||
                          other->id == upgraded.id))
        return false;
    }
    *it = std::move(upgraded);
    return true;
  }

  bool save_to_file(const std::filesystem::path& path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& r : records_) if (!valid(r)) return false;
    const auto payload = serialise(records_, retired_);
    return learning_detail::atomic_write(path, learning_detail::wrap("MTBLEARN", payload));
  }
  bool load_from_file(const std::filesystem::path& path,
                      std::uintmax_t max_bytes = 32ull*1024ull*1024ull) {
    std::string payload;
    if (!learning_detail::read_checked(path, "MTBLEARN", payload, max_bytes)) return false;
    std::vector<AlgorithmLearningRecord> next;
    std::size_t retired = 0;
    if (!deserialise(payload, next, retired, capacity_)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    records_ = std::move(next);
    retired_ = retired;
    return true;
  }
  bool load_from_file_with_backup(const std::filesystem::path& path,
                      std::uintmax_t max_bytes = 32ull*1024ull*1024ull) {
    if (load_from_file(path, max_bytes)) return true;
    auto backup = path; backup += ".bak";
    return load_from_file(backup, max_bytes);
  }
};

} // namespace mtb::ai::v2
