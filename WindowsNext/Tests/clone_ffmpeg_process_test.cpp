// Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
// Runs FfmpegVideoProvider's real Windows launch path (temporary job folder,
// job object, CreateProcess, timeout, output checks, cleanup) against
// Tests/support/fake_ffmpeg.cpp. Argument 1: path to the fake executable.
#include "../Source/Core/clone_ffmpeg_video_provider.hpp"

#include <array>
#include <chrono>
#include <cstdio>
#include <string>

using namespace mtb::clone;

namespace {
int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

std::vector<std::byte> input(const char* mode) {
    const std::array<unsigned char, 12> header{0, 0, 0, 12, 'f', 't', 'y', 'p', 'i', 's', 'o', 'm'};
    std::vector<std::byte> v;
    for (auto c : header) v.push_back(std::byte{c});
    for (const char* p = mode; *p; ++p) v.push_back(std::byte{static_cast<unsigned char>(*p)});
    return v;
}
std::size_t leftover_jobs() {
    std::error_code ec;
    const auto dir = std::filesystem::temp_directory_path(ec) / "MTBStudioX_FFmpeg";
    std::size_t n = 0;
    if (std::filesystem::is_directory(dir, ec))
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) { (void)e; ++n; }
    return n;
}
} // namespace

int main(int argc, char** argv) {
#ifndef _WIN32
    (void)argc; (void)argv;
    std::printf("clone_ffmpeg_process_test: Windows only\n");
    return 0;
#else
    if (argc < 2) { std::printf("usage: clone_ffmpeg_process_test <fake_ffmpeg.exe>\n"); return 2; }
    const std::filesystem::path fake = argv[1];
    const auto jobs_before = leftover_jobs();
    MediaProcessRequest request;
    request.kind = MediaProcessorKind::Video;

    FfmpegVideoProvider provider(fake, 20000U, 1024U);
    CHECK(provider.available());

    std::vector<std::byte> out;
    CHECK(provider.transform(request, input("OK"), out));
    CHECK(out.size() == 21U && out[4] == std::byte{'f'});                // header + "converted"
    CHECK(!provider.transform(request, input("FAIL"), out) && out.empty());
    CHECK(!provider.transform(request, input("BIG"), out) && out.empty());   // over max_output_bytes

    std::vector<FfmpegVideoProvider::ExtractedVideoFrame> frames;
    CHECK(provider.extract_frames(input("OK"), 10U, 100U, 1U << 20U, frames));
    CHECK(frames.size() == 3U);
    if (frames.size() == 3U) {
        CHECK(frames[0].frame_index == 0U && frames[2].frame_index == 2U);
        CHECK(frames[1].presentation_timestamp_ms == 100U && frames[2].presentation_timestamp_ms == 200U);
        CHECK(frames[0].jpeg_bytes.front() == std::byte{0xFF} && frames[0].jpeg_bytes.back() == std::byte{0xD9});
    }
    CHECK(provider.extract_frames(input("OK"), 10U, 2U, 1U << 20U, frames) && frames.size() == 2U);   // -frames:v limit
    CHECK(!provider.extract_frames(input("BADJPEG"), 10U, 100U, 1U << 20U, frames) && frames.empty());
    CHECK(!provider.extract_frames(input("OK"), 10U, 100U, 20U, frames) && frames.empty());          // total byte budget
    CHECK(!provider.extract_frames(input("FAIL"), 10U, 100U, 1U << 20U, frames) && frames.empty());

    // A process that never finishes is killed at the timeout.
    FfmpegVideoProvider quick(fake, 1500U, 1024U);
    const auto start = std::chrono::steady_clock::now();
    CHECK(!quick.transform(request, input("HANG"), out) && out.empty());
    const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    CHECK(waited >= 1400 && waited < 15000);
    CHECK(!quick.extract_frames(input("HANG"), 10U, 100U, 1U << 20U, frames) && frames.empty());

    // Every job folder is removed, success or failure.
    CHECK(leftover_jobs() == jobs_before);

    if (failures) { std::printf("%d check(s) failed\n", failures); return 1; }
    std::printf("clone_ffmpeg_process_test passed\n");
    return 0;
#endif
}
