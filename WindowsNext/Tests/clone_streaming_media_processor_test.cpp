#include "../Source/Core/clone_streaming_media_processor.hpp"
#include "../Source/Core/clone_working_file_store.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>
#include <chrono>
#include <filesystem>
#include <string>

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
    const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = std::filesystem::temp_directory_path() / ("mtb_stream_store_" + suffix);
    std::error_code ec;
    if (!std::filesystem::create_directory(root, ec) || ec) return 6;
    const CloneFolderLayout layout(root);
    const CloneWorkingFileStore store(layout);
    StreamingMediaProcessor file_processor(1024U, 1024U);
    if (!file_processor.register_provider(MediaProcessorKind::Audio,
        [](const StreamingMediaRequest& req, const MediaChunkReadFn& read,
           const MediaChunkWriteFn& write) {
            std::vector<std::byte> chunk(req.chunk_bytes);
            std::size_t count = 0U;
            while (true) {
                if (!read(chunk, count)) return false;
                if (count == 0U) break;
                if (!write(std::span<const std::byte>(chunk.data(), count))) return false;
            }
            return true;
        })) return 7;
    const std::array<std::byte, 4> file_input{{std::byte{'w'},std::byte{'a'},std::byte{'v'},std::byte{'e'}}};
    std::size_t file_offset = 0U;
    const auto file_reader = [&](std::span<std::byte> target, std::size_t& count) {
        count = std::min(target.size(), file_input.size() - file_offset);
        if (count) std::memcpy(target.data(), file_input.data() + file_offset, count);
        file_offset += count;
        return true;
    };
    const auto store_error = store.write_stream("audio/out.wav", 4U,
        [&](const auto& sink) {
            const auto stream_request = StreamingMediaRequest{
                {MediaProcessorKind::Audio, "audio/out.wav"}, 4U, 4U, 2U};
            return file_processor.process(stream_request, file_reader, sink) ==
                StreamingMediaError::None;
        });
    if (store_error != StageFileError::None) return 8;
    const auto stored = layout.working_data() / "audio/out.wav";
    if (!std::filesystem::is_regular_file(stored) ||
        std::filesystem::file_size(stored, ec) != 4U || ec) return 9;
    std::filesystem::remove_all(root, ec);
    if (ec) return 10;
    StreamingMediaProcessor input_limited(4U, 8U);
    if (!input_limited.register_provider(MediaProcessorKind::Video,
        [](const StreamingMediaRequest&, const MediaChunkReadFn&,
           const MediaChunkWriteFn&) { return true; })) return 11;
    StreamingMediaRequest too_much_input{
        {MediaProcessorKind::Video, "video/large.mp4"}, 5U, 0U, 2U};
    if (input_limited.process(too_much_input, empty_reader, discard) !=
        StreamingMediaError::InvalidRequest) return 12;

    StreamingMediaProcessor short_input(8U, 8U);
    if (!short_input.register_provider(MediaProcessorKind::Audio,
        [](const StreamingMediaRequest&, const MediaChunkReadFn& read,
           const MediaChunkWriteFn&) {
            std::array<std::byte, 2> part{};
            std::size_t count = 0U;
            return read(part, count) && count == 0U;
        })) return 13;
    StreamingMediaRequest missing_bytes{
        {MediaProcessorKind::Audio, "audio/short.wav"}, 2U, 0U, 2U};
    if (short_input.process(missing_bytes, empty_reader, discard) !=
        StreamingMediaError::Incomplete) return 14;

    // A failed transform must not poison later requests on the same processor.
    StreamingMediaProcessor reusable(16U, 32U);
    if (!reusable.register_provider(MediaProcessorKind::Video,
        [](const StreamingMediaRequest& req, const MediaChunkReadFn& read,
           const MediaChunkWriteFn& write) {
            if (req.media.relative_path == "video/fail.mp4") return false;
            std::array<std::byte, 4> data{}; // no larger than one chunk
            std::size_t count = 0U;
            if (!read(data, count) || count != 3U) return false;
            return write(std::span<const std::byte>(data.data(), count));
        })) return 15;
    const std::array<std::byte, 3> retry_input{{std::byte{'o'},std::byte{'k'},std::byte{'!'}}};
    std::size_t retry_offset = 0U;
    const auto retry_reader = [&](std::span<std::byte> target, std::size_t& count) {
        count = std::min(target.size(), retry_input.size() - retry_offset);
        if (count) std::memcpy(target.data(), retry_input.data() + retry_offset, count);
        retry_offset += count;
        return true;
    };
    const auto retry_writer = [](std::span<const std::byte>) { return true; };
    StreamingMediaRequest failed_request{{MediaProcessorKind::Video,"video/fail.mp4"},0U,0U,4U};
    if (reusable.process(failed_request, retry_reader, retry_writer) != StreamingMediaError::ProviderFailed) return 16;
    retry_offset = 0U;
    StreamingMediaRequest valid_request{{MediaProcessorKind::Video,"video/retry.mp4"},3U,3U,4U};
    if (reusable.process(valid_request, retry_reader, retry_writer) != StreamingMediaError::None) return 17;
    return 0;
}
