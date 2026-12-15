#pragma once
#include "clone_source_importer.hpp"
#include <span>
#include <functional>
#include <cstddef>
#include <cstdint>

namespace mtb::clone {
// Streaming boundary for archive adapters. No filesystem writes are performed
// here; the sink must own an isolated, unpublished staging transaction.
enum class StageError { None, InvalidPlan, InvalidEntry, SizeExceeded,
                        SizeMismatch, SinkFailed, Incomplete };
class StagingBudget {
public:
    explicit StagingBudget(const ImportPlan& plan) : plan_(plan) {
        if (!plan_) error_ = StageError::InvalidPlan;
    }
    [[nodiscard]] StageError begin(std::string_view path) {
        if (error_ != StageError::None) return error_;
        if (active_ || index_ >= plan_.files.size() ||
            path != plan_.files[index_].relative_path)
            return fail(StageError::InvalidEntry);
        active_ = true;
        written_ = 0;
        return error_;
    }
    [[nodiscard]] StageError write(
        std::span<const std::byte> bytes,
        const std::function<bool(std::span<const std::byte>)>& sink) {
        if (error_ != StageError::None) return error_;
        if (!active_) return fail(StageError::InvalidEntry);
        if (bytes.size() > plan_.files[index_].size_bytes - written_)
            return fail(StageError::SizeExceeded);
        try {
            if (!sink || !sink(bytes)) return fail(StageError::SinkFailed);
        } catch (...) { return fail(StageError::SinkFailed); }
        written_ += static_cast<std::uint64_t>(bytes.size());
        return error_;
    }
    [[nodiscard]] StageError end() {
        if (error_ != StageError::None) return error_;
        if (!active_) return fail(StageError::InvalidEntry);
        if (written_ != plan_.files[index_].size_bytes)
            return fail(StageError::SizeMismatch);
        active_ = false;
        ++index_;
        return error_;
    }
    [[nodiscard]] StageError finish() {
        if (error_ != StageError::None) return error_;
        if (active_ || index_ != plan_.files.size())
            return fail(StageError::Incomplete);
        return error_;
    }
private:
    StageError fail(StageError e) noexcept { error_ = e; return e; }
    const ImportPlan plan_;
    std::size_t index_ = 0;
    std::uint64_t written_ = 0;
    bool active_ = false;
    StageError error_ = StageError::None;
};
} // namespace mtb::clone
