#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>

namespace mtb::clone {

enum class MediaBudgetError : std::uint8_t {
    None, InvalidLimits, InvalidEntry, FileLimitExceeded,
    TotalLimitExceeded, SizeMismatch, SinkFailed, Incomplete
};

// Independent output budget: transformed media may be larger or smaller than
// the imported source. The caller must declare each output size before writing.
class MediaOutputBudget final {
public:
    MediaOutputBudget(std::uint64_t max_file_bytes,
                      std::uint64_t max_total_bytes) noexcept
        : max_file_bytes_(max_file_bytes),
          max_total_bytes_(max_total_bytes)
    {
        if (max_file_bytes_ == 0U || max_total_bytes_ == 0U ||
            max_file_bytes_ > max_total_bytes_)
            error_ = MediaBudgetError::InvalidLimits;
    }

    [[nodiscard]] MediaBudgetError begin(
        std::string_view path, std::uint64_t expected_output_bytes) noexcept
    {
        if (error_ != MediaBudgetError::None) return error_;
        if (active_ || path.empty()) return fail(MediaBudgetError::InvalidEntry);
        if (expected_output_bytes > max_file_bytes_)
            return fail(MediaBudgetError::FileLimitExceeded);
        if (expected_output_bytes > max_total_bytes_ - total_written_)
            return fail(MediaBudgetError::TotalLimitExceeded);
        active_ = true;
        path_ = path;
        expected_ = expected_output_bytes;
        written_ = 0U;
        return error_;
    }

    [[nodiscard]] MediaBudgetError write(
        std::span<const std::byte> chunk,
        const std::function<bool(std::span<const std::byte>)>& sink)
    {
        if (error_ != MediaBudgetError::None) return error_;
        if (!active_) return fail(MediaBudgetError::InvalidEntry);
        if (chunk.size() > expected_ - written_)
            return fail(MediaBudgetError::SizeMismatch);
        try {
            if (!sink || !sink(chunk)) return fail(MediaBudgetError::SinkFailed);
        } catch (...) {
            return fail(MediaBudgetError::SinkFailed);
        }
        written_ += static_cast<std::uint64_t>(chunk.size());
        return error_;
    }

    [[nodiscard]] MediaBudgetError end() noexcept {
        if (error_ != MediaBudgetError::None) return error_;
        if (!active_) return fail(MediaBudgetError::InvalidEntry);
        if (written_ != expected_) return fail(MediaBudgetError::SizeMismatch);
        total_written_ += written_;
        active_ = false;
        path_ = {};
        return error_;
    }

    [[nodiscard]] MediaBudgetError finish() noexcept {
        if (error_ != MediaBudgetError::None) return error_;
        if (active_) return fail(MediaBudgetError::Incomplete);
        return error_;
    }

    [[nodiscard]] std::uint64_t total_written() const noexcept {
        return total_written_;
    }

private:
    [[nodiscard]] MediaBudgetError fail(MediaBudgetError error) noexcept {
        error_ = error;
        return error_;
    }

    std::uint64_t max_file_bytes_ = 0U;
    std::uint64_t max_total_bytes_ = 0U;
    std::uint64_t total_written_ = 0U;
    std::uint64_t expected_ = 0U;
    std::uint64_t written_ = 0U;
    std::string_view path_{};
    bool active_ = false;
    MediaBudgetError error_ = MediaBudgetError::None;
};

} // namespace mtb::clone
