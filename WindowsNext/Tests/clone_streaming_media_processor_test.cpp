#include "../Source/Core/clone_streaming_media_processor.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

using namespace mtb::clone;
int main() {
    StreamingMediaProcessor processor(1024U, 2048U);
    if (!processor.register_provider(MediaProcessorKind::Video,
        [](const StreamingMediaRequest& request, const MediaChunkReadFn& read,
           const MediaChunkWriteFn& write) {
            std::vector<std::byte> chunk(request.chunk_bytes);
            std::size_t count = 0U;
            while (true) {
                if (!read(chunk, count)) return false;
                if (count == 0U) break;
                if (!write(std::span<const std::byte>(chunk.data(), count))) return false;
            }
            const std::array<std::byte, 1> suffix{{std::byte{'!'}}};
            return write(suffix);
        })) return 1;

    const std::array<std::byte, 4> input{{std::byte{'t'},std::byte{'e'},std::byte{'s'},std::byte{'t'}}};
    std::size_t offset = 0U;
    const auto reader = [&](std::span<std::byte> target, std::size_t& count) {
        count = std::min(target.size(), input.size() - offset);
        if (count) std::memcpy(target.data(), input.data() + offset, count);
        offset += count;
        return true;
    };
    std::vector<std::byte> output;
    const auto writer = [&](std::span<const std::byte> chunk) {
        output.insert(output.end(), chunk.begin(), chunk.end());
        return true;
    };
    StreamingMediaRequest request{{MediaProcessorKind::Video, "video/a.mp4"}, 4U, 5U, 2U};
    if (processor.process(request, reader, writer) != StreamingMediaError::None) return 2;
    if (output.size() != 5U || output.back() != std::byte{'!'}) return 3;

    StreamingMediaProcessor limited(4U, 4U);
    if (!limited.register_provider(MediaProcessorKind::Video,
        [](const StreamingMediaRequest&, const MediaChunkReadFn&,
           const MediaChunkWriteFn& write) {
            const std::array<std::byte, 5> too_large{};
            return write(too_large);
        })) return 4;
    std::size_t consumed = 0U;
    const auto empty_reader = [&](std::span<std::byte>, std::size_t& count) {
        count = 0U; ++consumed; return true;
    };
    std::vector<std::byte> discarded;
    const auto discard = [&](std::span<const std::byte> chunk) {
        discarded.insert(discarded.end(), chunk.begin(), chunk.end()); return true;
    };
    StreamingMediaRequest oversized{{MediaProcessorKind::Video, "video/b.mp4"}, 0U, 5U, 4U};
    if (limited.process(oversized, empty_reader, discard) != StreamingMediaError::OutputLimitFailed) return 5;
    return 0;
}
