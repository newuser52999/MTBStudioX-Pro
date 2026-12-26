#pragma once

// MTBStudioX Pro — durable Hybrid Intelligence knowledge and algorithm-learning store.
// C++17, standard library only. Knowledge is reference data, not executable code.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <limits>
#include <mutex>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <thread>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::ai::v2 {

enum class StudioDomain : std::uint8_t { Shared, Game, Asset3D, Animation, Movie, Simulation };
enum class LearningOutcome : std::uint8_t { Succeeded, Partial, Failed };
// Provenance class for numeric benchmark evidence; never infer this from `verified`.
enum class BenchmarkEvidenceKind : std::uint8_t {
  NotRecorded, Estimated, Simulated, Measured, IndependentlyReproduced,
  LegacyUnclassified
};
// Controls whether recall returns candidate implementations or learning lessons.
enum class RecallPurpose : std::uint8_t {
  CandidateAlgorithms,
  FailureLessons,
  AllEvidence,
  ReviewedResearch
};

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
    if (word.size() > 3 && word.compare(word.size()-3,3,"ies")==0) word.replace(word.size()-3,3,"y");
    else if (word.size() > 4 && word.compare(word.size()-3,3,"ing")==0) word.erase(word.size()-3);
    else if (word.size() > 3 && word.back()=='s') word.pop_back();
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
inline constexpr std::uintmax_t kMaxStoreBytes = 32ull * 1024ull * 1024ull;

inline bool replace_staged(const std::filesystem::path& from, const std::filesystem::path& to) {
#if defined(_WIN32)
  return MoveFileExW(from.c_str(), to.c_str(),
      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
#else
  std::error_code ec;
  std::filesystem::rename(from, to, ec);
  return !ec;
#endif
}

inline bool atomic_write(const std::filesystem::path& path, std::string_view bytes,
                         const std::function<bool(const std::filesystem::path&)>& valid_backup = {}) {
  if (path.empty() || bytes.size() > kMaxStoreBytes || bytes.size() > static_cast<std::size_t>(
      std::numeric_limits<std::streamsize>::max())) return false;

  // Serialise writers in this process. Unique staging names prevent unrelated
  // store instances from truncating one another's temporary file.
  static std::mutex writer_mutex;
  static std::atomic<std::uint64_t> sequence{0};
  std::lock_guard<std::mutex> writer_lock(writer_mutex);

  std::error_code ec;
  if (!path.parent_path().empty()) {
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;
  }

  auto tmp = path;
  tmp += ".tmp." + std::to_string(
      static_cast<std::uint64_t>(std::hash<std::thread::id>{}(std::this_thread::get_id()))) +
      "." + std::to_string(sequence.fetch_add(1, std::memory_order_relaxed));
  auto bak = path;
  bak += ".bak";

  auto staged_backup = tmp;
  staged_backup += ".bak";
  const auto cleanup_tmp = [&]() noexcept {
    std::error_code ignored;
    std::filesystem::remove(tmp, ignored);
    std::filesystem::remove(staged_backup, ignored);
  };

  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) {
      cleanup_tmp();
      return false;
    }
  }

  const bool destination_exists = std::filesystem::exists(path, ec);
  if (ec) {
    cleanup_tmp();
    return false;
  }
  if (destination_exists) {
    // Never rotate a damaged primary over the only usable recovery copy.
    if (!std::filesystem::is_regular_file(path, ec) || ec) {
      cleanup_tmp();
      return false;
    }
    const auto previous_size = std::filesystem::file_size(path, ec);
    if (ec || previous_size > kMaxStoreBytes ||
        !std::filesystem::copy_file(path, staged_backup, ec)) {
      cleanup_tmp();
      return false;
    }
    if (valid_backup && !valid_backup(staged_backup)) {
      std::filesystem::remove(staged_backup, ec);
      if (ec) {
        cleanup_tmp();
        return false;
      }
    } else if (!replace_staged(staged_backup, bak)) {
      cleanup_tmp();
      return false;
    }
  }
  if (!replace_staged(tmp, path)) {
    cleanup_tmp();
    return false;
  }
  return true;
}
inline bool read_checked(const std::filesystem::path& path, std::string_view magic,
                         std::string& payload, std::uintmax_t max_bytes = learning_detail::kMaxStoreBytes) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec) || ec) return false;
  const auto size = std::filesystem::file_size(path, ec);
  if (ec || size < magic.size() || size > max_bytes ||
      size > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max())) return false;
  std::ifstream in(path, std::ios::binary);
  // Read exactly the inspected size, even if another process replaces the file.
  std::string candidate(static_cast<std::size_t>(size), '\0');
  if (!in.read(candidate.data(), static_cast<std::streamsize>(size)) ||
      in.peek() != std::char_traits<char>::eof() || in.bad()) return false;
  const std::string prefix = std::string(magic) + " 1 ";
  const auto newline = prefix.size() + 16;
  if (candidate.size() <= newline || candidate.compare(0, prefix.size(), prefix) != 0 ||
      candidate[newline] != '\n') return false;
  const auto checksum = candidate.substr(prefix.size(), 16);
  candidate.erase(0, newline + 1);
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

// Paged readers serve immutable references. A snapshot save must never truncate them.
struct KnowledgeReader {
  virtual ~KnowledgeReader()=default;
  virtual std::size_t count()=0;
  virtual bool lookup(std::string_view,KnowledgeEntry&)=0;
  virtual std::vector<KnowledgeMatch> recall(std::string_view,StudioDomain,bool,std::size_t,bool)=0;
};

class EnhancedKnowledgeBase final {
  std::shared_ptr<KnowledgeReader> reader_;
  mutable std::mutex mutex_;
  std::vector<KnowledgeEntry> entries_;
  static constexpr std::size_t kMaxEntries = 8192;

  static bool valid(const KnowledgeEntry& e) {
    const bool known_domain = e.domain == "shared" || e.domain == "game" ||
        e.domain == "asset3d" || e.domain == "animation" ||
        e.domain == "movie" || e.domain == "simulation";
    if (e.id.empty() || e.id.size() > 192 || !known_domain ||
        e.title.empty() || e.title.size() > 512 || e.content.empty() ||
        e.content.size() > 65536 || e.source.size() > 2048 ||
        e.confidence > 100 || e.tags.size() > 64)
      return false;
    for (const auto& t : e.tags) if (t.empty() || t.size() > 128) return false;
    return true;
  }
public:
  EnhancedKnowledgeBase()=default;
  explicit EnhancedKnowledgeBase(std::shared_ptr<KnowledgeReader> reader):reader_(std::move(reader)){}
  static bool accepts(const KnowledgeEntry& e){return valid(e);}
  template<class Visitor> void visit_snapshot(Visitor visit) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for(const auto& e:entries_)visit(e);
  }

  bool copy_by_id(std::string_view id, KnowledgeEntry& result) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if(reader_)return reader_->lookup(id,result);
    for (const auto& entry : entries_) {
      if (entry.id == id) { result = entry; return true; }
    }
    return false;
  }

  bool upsert(const KnowledgeEntry& e) {
    if (reader_||!valid(e)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& current : entries_) {
      if (current.id != e.id) continue;

      const bool unchanged =
          current.domain == e.domain && current.title == e.title &&
          current.content == e.content && current.tags == e.tags &&
          current.source == e.source && current.verified == e.verified &&
          current.confidence == e.confidence && current.timestamp == e.timestamp;
      if (unchanged) return true;

      // An ID is a stable knowledge identity, not permission to overwrite
      // stronger evidence. Verification outranks confidence; within the same
      // verification tier, confidence then timestamp must strictly improve.
      if (current.verified && !e.verified) return false;
      if (current.verified == e.verified) {
        if (e.confidence < current.confidence) return false;
        if (e.confidence == current.confidence &&
            e.timestamp <= current.timestamp) return false;
      }

      current = e;
      return true;
    }
    if (entries_.size() >= kMaxEntries) return false;
    entries_.push_back(e);
    return true;
  }

  std::size_t size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return reader_?reader_->count():entries_.size();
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
    if(reader_)return reader_->recall(query,target,strict_domain,limit,verified_only);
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
    if(reader_)return false;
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
    return learning_detail::atomic_write(path, learning_detail::wrap("MTBKNOWLEDGE", body),
        [](const auto& old) { return EnhancedKnowledgeBase{}.load_from_file(old); });
  }

  bool load_from_file(const std::filesystem::path& path,
                      std::uintmax_t max_bytes = learning_detail::kMaxStoreBytes) {
    std::string payload;
    if (reader_||!learning_detail::read_checked(path, "MTBKNOWLEDGE", payload, max_bytes)) return false;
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
                      std::uintmax_t max_bytes = learning_detail::kMaxStoreBytes) {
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
  BenchmarkEvidenceKind benchmark_evidence = BenchmarkEvidenceKind::NotRecorded;
  std::string hardware_backend;
  std::string hardware_vendor;
  std::string hardware_architecture;
  std::string hardware_driver_version;
  std::string hardware_runtime_version;
  std::uint64_t hardware_memory_bytes = 0;
  double quality_score = 0.0;
  std::uint64_t tick = 0;
  bool verified = false;
  std::string formula;
  std::string implementation_reference;
  std::string provenance;
  std::string licence;
  std::vector<std::string> tags;
};

// Exact hardware constraints for benchmark-aware candidate retrieval.
struct HardwareBenchmarkTarget {
  std::string vendor;
  std::string architecture;
  std::string driver_version;
  std::string runtime_version;
  std::uint64_t minimum_memory_bytes = 0;
};

class EnhancedEpisodicMemoryStore final {
  mutable std::mutex mutex_;
  std::vector<AlgorithmLearningRecord> records_;
  std::size_t retired_ = 0;
  std::size_t capacity_;
  static constexpr std::size_t kMaxField = 65536;

  // Only the lexical data is cached. Trust, ranking and hardware filters are
  // always evaluated on the current records while holding the store mutex.
  struct TermCounts {
    std::vector<std::pair<std::string,std::size_t>> counts;
    std::size_t length = 0;
    std::size_t bytes = 0;
    std::size_t frequency(const std::string& word) const {
      const auto it = std::lower_bound(counts.begin(), counts.end(), word,
          [](const auto& pair, const auto& key) { return pair.first < key; });
      return it != counts.end() && it->first == word ? it->second : 0;
    }
  };
  static constexpr std::size_t kTermCacheBytes = 16u * 1024u * 1024u;
  mutable std::vector<TermCounts> term_cache_;
  mutable std::size_t term_cache_bytes_ = 0;
  void invalidate_terms() {
    term_cache_.clear();
    term_cache_bytes_ = 0;
  }
  static TermCounts build_terms(const AlgorithmLearningRecord& r) {
    // Automatic tests opt into a focused index. Incidental phrases such
    // as "from the reference" and run hashes must not create matches.
    const bool focused = std::find(r.tags.begin(),r.tags.end(),"topic-index")!=r.tags.end();
    std::string corpus = focused ? (r.algorithm_id + " " + r.profile_name) :
      r.content_id + " " + r.algorithm_id + " " +
      r.profile_name + " " + r.parameters_summary + " " + r.root_cause + " " +
      r.why_explanation + " " + r.metric_name + " " + r.hardware_backend + " " +
      r.formula + " " + r.implementation_reference + " " + r.provenance + " " +
      r.licence;
    for (const auto& tag : r.tags)
      if (tag!="topic-index" && tag!="run-manifest") corpus += " " + tag;
    auto words = learning_detail::terms(corpus);
    std::sort(words.begin(), words.end());
    TermCounts result;
    result.length = words.size();
    for (auto& word : words) {
      if (result.counts.empty() || result.counts.back().first != word) {
        result.bytes += word.capacity() + 1;
        result.counts.emplace_back(std::move(word), 1);
      } else ++result.counts.back().second;
    }
    result.bytes += result.counts.capacity() * sizeof(result.counts.front());
    return result;
  }

  static std::string canonical(const AlgorithmLearningRecord& r) {
    std::ostringstream s;
    s << static_cast<unsigned>(r.studio) << '|' << r.algorithm_id << '|'
      << r.profile_name << '|' << r.parameters_summary << '|'
      << static_cast<unsigned>(r.outcome) << '|' << r.root_cause << '|'
      << r.why_explanation << '|' << r.metric_name << '|'
      << std::setprecision(17) << r.metric_value << '|' << r.hardware_backend << '|'
      << r.hardware_vendor << '|' << r.hardware_architecture << '|'
      << r.hardware_driver_version << '|' << r.hardware_runtime_version << '|'
      << r.hardware_memory_bytes << '|'
      << r.formula << '|' << r.implementation_reference << '|' << r.provenance << '|' << r.licence;
    for (const auto& tag : r.tags) s << '|' << tag;
    return s.str();
  }
  static std::string canonical_legacy(const AlgorithmLearningRecord& r) {
    std::ostringstream s;
    s << static_cast<unsigned>(r.studio) << '|' << r.algorithm_id << '|'
      << r.profile_name << '|' << r.parameters_summary << '|'
      << static_cast<unsigned>(r.outcome) << '|' << r.root_cause << '|'
      << r.why_explanation << '|' << r.metric_name << '|'
      << std::setprecision(17) << r.metric_value << '|' << r.hardware_backend << '|'
      << r.formula << '|' << r.implementation_reference << '|' << r.provenance << '|' << r.licence;
    for (const auto& tag : r.tags) s << '|' << tag;
    return s.str();
  }
  static bool valid(const AlgorithmLearningRecord& r) {
    const auto fields = {r.id.size(), r.algorithm_id.size(), r.profile_name.size(),
      r.parameters_summary.size(), r.root_cause.size(), r.why_explanation.size(),
      r.metric_name.size(), r.hardware_backend.size(), r.hardware_vendor.size(),
      r.hardware_architecture.size(), r.hardware_driver_version.size(),
      r.hardware_runtime_version.size(), r.formula.size(),
      r.implementation_reference.size(), r.provenance.size(), r.licence.size()};
    if (r.id.empty() || r.id.size() > 192 || r.algorithm_id.empty() ||
        static_cast<unsigned>(r.studio) > static_cast<unsigned>(StudioDomain::Simulation) ||
        static_cast<unsigned>(r.outcome) > static_cast<unsigned>(LearningOutcome::Failed) ||
        !std::isfinite(r.metric_value) || !std::isfinite(r.quality_score) ||
        r.quality_score < 0.0 || r.quality_score > 1.0 ||
        static_cast<unsigned>(r.benchmark_evidence) >
          static_cast<unsigned>(BenchmarkEvidenceKind::LegacyUnclassified) ||
        (r.metric_name.empty() &&
          r.benchmark_evidence != BenchmarkEvidenceKind::NotRecorded) ||
        (!r.metric_name.empty() &&
          r.benchmark_evidence == BenchmarkEvidenceKind::NotRecorded) ||
        ((r.benchmark_evidence == BenchmarkEvidenceKind::Measured ||
          r.benchmark_evidence == BenchmarkEvidenceKind::IndependentlyReproduced) &&
         (r.hardware_backend.empty() || r.hardware_vendor.empty() ||
          r.hardware_architecture.empty())) ||
        r.tags.size() > 64)
      return false;
    for (auto n : fields) if (n > kMaxField) return false;
    for (const auto& t : r.tags) if (t.empty() || t.size() > 128) return false;
    return true;
  }
  static std::string serialise(const std::vector<AlgorithmLearningRecord>& records,
                               std::size_t retired) {
    std::ostringstream out;
    // V2 adds explicit benchmark evidence classification. The loader still
    // accepts the legacy unversioned record payload as V1.
    out << "V3 " << records.size() << ' ' << retired << '\n';
    for (const auto& r : records) {
      out << std::quoted(r.id) << ' ' << std::quoted(r.content_id) << ' '
          << static_cast<unsigned>(r.studio) << ' ' << std::quoted(r.algorithm_id) << ' '
          << std::quoted(r.profile_name) << ' ' << std::quoted(r.parameters_summary) << ' '
          << static_cast<unsigned>(r.outcome) << ' ' << std::quoted(r.root_cause) << ' '
          << std::quoted(r.why_explanation) << ' ' << std::quoted(r.metric_name) << ' '
          << std::setprecision(17) << r.metric_value << ' '
          << static_cast<unsigned>(r.benchmark_evidence) << ' '
          << std::quoted(r.hardware_backend) << ' '
          << std::quoted(r.hardware_vendor) << ' '
          << std::quoted(r.hardware_architecture) << ' '
          << std::quoted(r.hardware_driver_version) << ' '
          << std::quoted(r.hardware_runtime_version) << ' '
          << r.hardware_memory_bytes << ' '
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
    std::string payload_version;
    if (!(in >> payload_version)) return false;
    const bool version2 = payload_version == "V2" || payload_version == "V3";
    const bool version3 = payload_version == "V3";
    if (version2) {
      if (!(in >> count >> retired)) return false;
    } else {
      std::istringstream legacy_count(payload_version);
      if (!(legacy_count >> count)) return false;
      legacy_count >> std::ws;
      if (!legacy_count.eof() || !(in >> retired)) return false;
    }
    if (count > cap) return false;
    std::vector<AlgorithmLearningRecord> next;
    next.reserve(count);
    std::unordered_set<std::string> ids, hashes;
    for (std::size_t i=0; i<count; ++i) {
      AlgorithmLearningRecord r;
      unsigned studio = 0, outcome = 0, benchmark_evidence = 0;
      int verified = 0;
      std::size_t tag_count = 0;
      if (!(in >> std::quoted(r.id) >> std::quoted(r.content_id) >> studio >>
        std::quoted(r.algorithm_id) >> std::quoted(r.profile_name) >>
        std::quoted(r.parameters_summary) >> outcome >> std::quoted(r.root_cause) >>
        std::quoted(r.why_explanation) >> std::quoted(r.metric_name) >> r.metric_value))
        return false;
      if (version2 && !(in >> benchmark_evidence)) return false;
      if (!(in >> std::quoted(r.hardware_backend))) return false;
      if (version3 && !(in >> std::quoted(r.hardware_vendor) >>
          std::quoted(r.hardware_architecture) >>
          std::quoted(r.hardware_driver_version) >>
          std::quoted(r.hardware_runtime_version) >> r.hardware_memory_bytes))
        return false;
      if (!(in >> r.quality_score >> r.tick >> verified >>
        std::quoted(r.formula) >> std::quoted(r.implementation_reference) >>
        std::quoted(r.provenance) >> std::quoted(r.licence) >> tag_count) ||
        studio > static_cast<unsigned>(StudioDomain::Simulation) ||
        outcome > static_cast<unsigned>(LearningOutcome::Failed) ||
        benchmark_evidence >
          static_cast<unsigned>(BenchmarkEvidenceKind::LegacyUnclassified) ||
        (verified != 0 && verified != 1) || tag_count > 64) return false;
      r.studio = static_cast<StudioDomain>(studio);
      r.outcome = static_cast<LearningOutcome>(outcome);
      r.benchmark_evidence = version2
          ? static_cast<BenchmarkEvidenceKind>(benchmark_evidence)
          : (r.metric_name.empty() ? BenchmarkEvidenceKind::NotRecorded
                                   : BenchmarkEvidenceKind::LegacyUnclassified);
      r.verified = verified != 0;
      r.tags.resize(tag_count);
      for (auto& t : r.tags) if (!(in >> std::quoted(t))) return false;
      // Legacy V1/V2 records did not carry device identity. Downgrade their
      // measured provenance before V3 validation requires hardware identity.
      // Preserve estimates/simulations as such, but never infer measured
      // device compatibility from an old record.
      if (!version3 &&
          (r.benchmark_evidence == BenchmarkEvidenceKind::Measured ||
           r.benchmark_evidence == BenchmarkEvidenceKind::IndependentlyReproduced))
        r.benchmark_evidence = BenchmarkEvidenceKind::LegacyUnclassified;
      if (!version2 && !r.metric_name.empty())
        r.benchmark_evidence = BenchmarkEvidenceKind::LegacyUnclassified;
      if (!valid(r) || !ids.insert(r.id).second) return false;
      const auto stored_hash = learning_detail::hex64(
          learning_detail::fnv1a64(version3 ? canonical(r) : canonical_legacy(r)));
      if (r.content_id != stored_hash) return false;
      // V1/V2 records did not include device identity in their content key.
      // Re-key them during migration so benchmarks from different devices can
      // coexist without collapsing into one evidence record.
      if (!version3) {
        r.content_id = learning_detail::hex64(
            learning_detail::fnv1a64(canonical(r)));
      }
      if (!hashes.insert(r.content_id).second) return false;
      next.push_back(std::move(r));
    }
    in >> std::ws;
    if (!in.eof()) return false;
    out = std::move(next);
    return true;
  }

public:
  explicit EnhancedEpisodicMemoryStore(std::size_t capacity = 4096)
      : capacity_(std::max<std::size_t>(1, capacity)) {}

  bool record(AlgorithmLearningRecord r, bool* deduped = nullptr) {
    if (deduped) *deduped = false;
    if (!valid(r)) return false;
    const auto canonical_text = canonical(r);
    const auto hash = learning_detail::hex64(learning_detail::fnv1a64(canonical_text));
    if (r.content_id.empty()) r.content_id = hash;
    else if (r.content_id != hash) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    // Reject an ID collision before any matching-content promotion can occur.
    for (const auto& old : records_)
      if (old.id == r.id && old.content_id != r.content_id) return false;
    for (auto& current : records_) {
      if (current.content_id == r.content_id) {
        if (deduped) *deduped = true;

        // The content hash identifies the implementation/lesson, while
        // verification, quality and observation tick are evolving evidence.
        // Promote an existing record when stronger evidence arrives instead
        // of discarding that update as a duplicate.
        const auto evidence_rank = [](BenchmarkEvidenceKind kind) {
          switch (kind) {
            case BenchmarkEvidenceKind::Estimated: return 1;
            case BenchmarkEvidenceKind::Simulated: return 2;
            case BenchmarkEvidenceKind::Measured: return 3;
            case BenchmarkEvidenceKind::IndependentlyReproduced: return 4;
            case BenchmarkEvidenceKind::NotRecorded:
            case BenchmarkEvidenceKind::LegacyUnclassified: return 0;
          }
          return 0;
        };
        const bool evidence_improved =
            evidence_rank(r.benchmark_evidence) >
            evidence_rank(current.benchmark_evidence);
        const bool improved =
            (r.verified && !current.verified) || evidence_improved ||
            r.quality_score > current.quality_score || r.tick > current.tick;
        if (!improved) return false;

        current.verified = current.verified || r.verified;
        if (evidence_improved) current.benchmark_evidence = r.benchmark_evidence;
        current.quality_score = std::max(current.quality_score, r.quality_score);
        current.tick = std::max(current.tick, r.tick);
        return true;
      }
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
      const auto lower_priority = [&](const AlgorithmLearningRecord& a,
                                      const AlgorithmLearningRecord& b) {
        const int rank_a = rank(a);
        const int rank_b = rank(b);
        if (rank_a != rank_b) return rank_a < rank_b;
        if (a.quality_score != b.quality_score)
          return a.quality_score < b.quality_score;
        return a.tick < b.tick;
      };
      auto victim = std::min_element(records_.begin(), records_.end(),
          lower_priority);

      // Capacity pressure is not permission to discard better evidence.
      // The incoming record must strictly outrank the selected victim on
      // outcome/verification tier, then measured quality, then recency.
      // Verified failures are retained as durable negative-learning evidence.
      if (victim == records_.end() || rank(*victim) == 4 ||
          !lower_priority(*victim, r)) return false;

      records_.erase(victim);
      invalidate_terms();
      ++retired_;
    }
    records_.push_back(std::move(r));
    return true;
  }

  // Commit a reviewed batch to disk before making it visible to inference.
  // An unchanged record is idempotent only when its durable identity agrees.
  bool record_and_save(std::vector<AlgorithmLearningRecord> batch,
                       const std::filesystem::path& path, std::size_t& changed,
                       bool preserve_existing = false) {
    changed = 0;
    if (batch.empty() || batch.size() > capacity_ || path.empty()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    EnhancedEpisodicMemoryStore next(capacity_);
    next.records_ = records_;
    next.retired_ = retired_;
    std::unordered_set<std::string> required;
    std::size_t updates = 0;
    for (auto& r : batch) {
      if (!required.insert(r.id).second) return false;
      bool duplicate = false;
      if (next.record(std::move(r), &duplicate)) ++updates;
      else if (!duplicate) return false;
    }
    // Capacity eviction must not silently discard another item in this batch.
    for (const auto& item : next.records_) required.erase(item.id);
    if (!required.empty() || (preserve_existing && next.retired_ != retired_)) return false;
    if (preserve_existing && !updates) return true;
    if (!next.save_to_file(path)) return false;
    records_.swap(next.records_);
    invalidate_terms();
    retired_ = next.retired_;
    changed = updates;
    return true;
  }

  std::size_t size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return records_.size();
  }
  bool has_proposal(std::string_view key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& r : records_) {
      if (r.outcome==LearningOutcome::Partial && !r.verified && r.id.find("proposal:")==0 &&
          std::find(r.tags.begin(),r.tags.end(),key)!=r.tags.end()) return true;
    }
    return false;
  }
  bool lookup(std::string_view id, AlgorithmLearningRecord& result) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& record : records_) {
      if (record.id == id) { result = record; return true; }
    }
    return false;
  }
  std::size_t retired_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return retired_;
  }
private:
  std::vector<AlgorithmLearningRecord> recall_impl(std::string_view query,
      StudioDomain studio, std::size_t limit, bool verified_only,
      RecallPurpose purpose, const HardwareBenchmarkTarget* target) const {
    if (limit == 0 || !learning_detail::valid_domain(studio) ||
        static_cast<unsigned>(purpose) >
          static_cast<unsigned>(RecallPurpose::ReviewedResearch)) return {};
    // Deduplicate query terms: repeating a word must not increase its weight.
    const auto q = learning_detail::unique_terms(query);
    std::lock_guard<std::mutex> lock(mutex_);

    struct Doc {
      const AlgorithmLearningRecord* record = nullptr;
      double length = 0.0;
      std::vector<std::pair<std::size_t,std::size_t>> matches;
    };
    std::vector<Doc> docs;
    docs.reserve(records_.size());
    std::vector<std::size_t> df(q.size(), 0);
    double avg_len = 0.0;
    term_cache_.resize(records_.size());
    for (std::size_t i = 0; i < records_.size(); ++i) {
      const auto& r = records_[i];
      if (verified_only && !r.verified) continue;
      // Retain raw experiment proposals for audit without presenting them
      // as candidate solutions or failure advice in future model requests.
      if (purpose != RecallPurpose::AllEvidence &&
          std::find(r.tags.begin(),r.tags.end(),"audit-only")!=r.tags.end()) continue;
      if (purpose == RecallPurpose::ReviewedResearch &&
          (r.outcome != LearningOutcome::Partial || r.verified || r.provenance.empty() ||
           r.licence.empty() || r.id.find("research:") != 0 ||
           std::find(r.tags.begin(),r.tags.end(),"research-approved")==r.tags.end())) continue;
      if (purpose == RecallPurpose::CandidateAlgorithms &&
          r.outcome == LearningOutcome::Failed) continue;
      if (purpose == RecallPurpose::FailureLessons &&
          r.outcome != LearningOutcome::Failed) continue;
      if (r.studio != studio && r.studio != StudioDomain::Shared) continue;

      auto& cached = term_cache_[i];
      TermCounts temporary;
      if (!cached.bytes && !q.empty()) {
        temporary = build_terms(r);
        if (temporary.bytes <= kTermCacheBytes - term_cache_bytes_) {
          term_cache_bytes_ += temporary.bytes;
          cached = std::move(temporary);
        }
      }
      const auto& terms = cached.bytes ? cached : temporary;
      Doc doc;
      doc.record = &r;
      doc.length = static_cast<double>(terms.length);
      avg_len += doc.length;
      for (std::size_t j = 0; j < q.size(); ++j) {
        const auto tf = terms.frequency(q[j]);
        if (tf) {
          ++df[j];
          doc.matches.emplace_back(j, tf);
        }
      }
      docs.push_back(std::move(doc));
    }
    const double document_count = static_cast<double>(docs.size());
    avg_len = document_count > 0.0 ? avg_len / document_count : 1.0;

    struct Item { const AlgorithmLearningRecord* record; double score; };
    std::vector<Item> ranked;
    ranked.reserve(docs.size());
    for (const auto& doc : docs) {
      const auto& r = *doc.record;
      if (target && !matches_hardware(r, *target)) continue;
      double score = 0.0;
      if (!q.empty()) {
        for (const auto& match : doc.matches) {
          const auto j = match.first;
          const double tf = static_cast<double>(match.second);
          const double frequency = static_cast<double>(df[j]);
          const double idf = std::log(1.0 + (document_count - frequency + 0.5) /
                                                (frequency + 0.5));
          constexpr double k1 = 1.5;
          constexpr double b = 0.75;
          const double denominator = tf + k1 * (1.0 - b +
              b * doc.length / std::max(1.0, avg_len));
          score += idf * (tf * (k1 + 1.0)) / denominator;
        }
        if (score <= 0.0) continue;
      }

      // Evidence modifies relevance modestly; it cannot make an unrelated
      // record match. Exact-studio evidence outranks otherwise equal Shared data.
      if (r.verified) score += 0.10;
      score += 0.05 * r.quality_score;
      // Failure lessons are deliberately not boosted in candidate selection.
      if (purpose == RecallPurpose::FailureLessons &&
          r.outcome == LearningOutcome::Failed) score += 0.05;
      if (r.studio == StudioDomain::Shared && studio != StudioDomain::Shared)
        score *= 0.90;
      ranked.push_back({&r, score});
    }
    const auto count = std::min(limit, ranked.size());
    std::partial_sort(ranked.begin(), ranked.begin() + count, ranked.end(),
        [](const auto& a, const auto& b) {
      if (a.score != b.score) return a.score > b.score;
      if (a.record->tick != b.record->tick) return a.record->tick > b.record->tick;
      return a.record->id < b.record->id;
    });
    std::vector<AlgorithmLearningRecord> result;
    result.reserve(count);
    for (std::size_t i = 0; i < count; ++i) result.push_back(*ranked[i].record);
    return result;
  }

  static bool matches_hardware(const AlgorithmLearningRecord& r,
                               const HardwareBenchmarkTarget& target) {
    if (r.benchmark_evidence != BenchmarkEvidenceKind::Measured &&
        r.benchmark_evidence != BenchmarkEvidenceKind::IndependentlyReproduced)
      return false;
    const auto same = [](std::string_view a, std::string_view b) {
      const auto normalized = learning_detail::normalize(a);
      return !normalized.empty() && normalized == learning_detail::normalize(b);
    };
    return same(r.hardware_vendor, target.vendor) &&
        same(r.hardware_architecture, target.architecture) &&
        (target.driver_version.empty() || same(r.hardware_driver_version, target.driver_version)) &&
        (target.runtime_version.empty() || same(r.hardware_runtime_version, target.runtime_version)) &&
        r.hardware_memory_bytes >= target.minimum_memory_bytes;
  }

public:
  std::vector<AlgorithmLearningRecord> recall(std::string_view query,
      StudioDomain studio, std::size_t limit, bool verified_only,
      RecallPurpose purpose = RecallPurpose::CandidateAlgorithms) const {
    return recall_impl(query, studio, limit, verified_only, purpose, nullptr);
  }

  std::vector<AlgorithmLearningRecord> recall_for_hardware(
      std::string_view query, StudioDomain studio, std::size_t limit,
      bool verified_only, RecallPurpose purpose,
      const HardwareBenchmarkTarget& target) const {
    if (target.vendor.empty() || target.architecture.empty()) return {};
    return recall_impl(query, studio, limit, verified_only, purpose, &target);
  }

  bool save_to_file(const std::filesystem::path& path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& r : records_) if (!valid(r)) return false;
    const auto payload = serialise(records_, retired_);
    return learning_detail::atomic_write(path, learning_detail::wrap("MTBLEARN", payload),
        [this](const auto& old) { return EnhancedEpisodicMemoryStore(capacity_).load_from_file(old); });
  }
  bool load_from_file(const std::filesystem::path& path,
                      std::uintmax_t max_bytes = learning_detail::kMaxStoreBytes) {
    std::string payload;
    if (!learning_detail::read_checked(path, "MTBLEARN", payload, max_bytes)) return false;
    std::vector<AlgorithmLearningRecord> next;
    std::size_t retired = 0;
    if (!deserialise(payload, next, retired, capacity_)) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    records_ = std::move(next);
    invalidate_terms();
    retired_ = retired;
    return true;
  }
  bool load_from_file_with_backup(const std::filesystem::path& path,
                      std::uintmax_t max_bytes = learning_detail::kMaxStoreBytes) {
    if (load_from_file(path, max_bytes)) return true;
    auto backup = path; backup += ".bak";
    return load_from_file(backup, max_bytes);
  }
};

} // namespace mtb::ai::v2
