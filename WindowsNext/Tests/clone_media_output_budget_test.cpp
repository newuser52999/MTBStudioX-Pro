#include "../Source/Core/clone_media_output_budget.hpp"
#include <array>

using namespace mtb::clone;
int main() {
    MediaOutputBudget budget(16U, 24U);
    const std::array<std::byte, 5> larger{{std::byte{'a'},std::byte{'b'},std::byte{'c'},std::byte{'d'},std::byte{'e'}}};
    if (budget.begin("video/out.mp4", 5U) != MediaBudgetError::None) return 1;
    std::uint64_t received = 0U;
    const auto sink = [&](std::span<const std::byte> bytes) { received += bytes.size(); return true; };
    if (budget.write(larger, sink) != MediaBudgetError::None) return 2;
    if (budget.end() != MediaBudgetError::None || received != 5U) return 3;
    if (budget.begin("voice/out.wav", 17U) != MediaBudgetError::FileLimitExceeded) return 4;

    MediaOutputBudget total(16U, 6U);
    if (total.begin("a.bin", 4U) != MediaBudgetError::None) return 5;
    if (total.write(std::span<const std::byte>(larger.data(), 4U), sink) != MediaBudgetError::None) return 6;
    if (total.end() != MediaBudgetError::None) return 7;
    if (total.begin("b.bin", 3U) != MediaBudgetError::TotalLimitExceeded) return 8;

    MediaOutputBudget short_write(8U, 8U);
    if (short_write.begin("short.bin", 4U) != MediaBudgetError::None) return 9;
    if (short_write.write(std::span<const std::byte>(larger.data(), 3U), sink) != MediaBudgetError::None) return 10;
    if (short_write.end() != MediaBudgetError::SizeMismatch) return 11;
    return 0;
}
