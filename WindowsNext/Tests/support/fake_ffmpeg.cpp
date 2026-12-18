// Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
// Stand-in for ffmpeg.exe used by clone_ffmpeg_process_test. It understands
// exactly the two command lines FfmpegVideoProvider builds:
//   ... -i <input.mp4> ... -c:v libx264 ... <output.mp4>     (transform)
//   ... -i <input.mp4> ... -frames:v N -c:v mjpeg ... <frame_%08d.jpg>
// What it does is chosen by a word stored after the 12-byte MP4 header of the
// input, so the test can drive every outcome through the real launch path:
//   OK      write a valid result
//   FAIL    exit with code 1
//   HANG    sleep for a minute (the provider must kill it on timeout)
//   BIG     write an output larger than the provider allows
//   BADJPEG write a frame that is not a JPEG
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    std::string input, output, frames_arg;
    bool mjpeg = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "-i" && i + 1 < argc) input = argv[++i];
        else if (a == "-frames:v" && i + 1 < argc) frames_arg = argv[++i];
        else if (a == "mjpeg") mjpeg = true;
    }
    output = argv[argc - 1];
    std::ifstream in(input, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!in.good() && !in.eof()) return 10;
    const std::string mode = bytes.size() > 12 ? bytes.substr(12) : std::string();
    auto starts = [&](const char* m) { return mode.rfind(m, 0) == 0; };

    if (starts("FAIL")) return 1;
    if (starts("HANG")) { std::this_thread::sleep_for(std::chrono::seconds(60)); return 0; }

    if (!mjpeg) {
        std::ofstream o(output, std::ios::binary);
        o << bytes.substr(0, 12) << "converted";
        if (starts("BIG")) o << std::string(4096, 'x');
        return o ? 0 : 11;
    }
    const unsigned limit = frames_arg.empty() ? 1U : static_cast<unsigned>(std::stoul(frames_arg));
    const unsigned count = limit < 3U ? limit : 3U;
    for (unsigned n = 1; n <= count; ++n) {
        char name[64];
        std::snprintf(name, sizeof(name), "%08u", n);
        std::string path = output;
        const auto at = path.find("%08d");
        if (at == std::string::npos) return 12;
        path.replace(at, 4, name);
        std::ofstream o(path, std::ios::binary);
        if (starts("BADJPEG")) o << "not a jpeg";
        else o << '\xFF' << '\xD8' << "frame" << n << '\xFF' << '\xD9';
        if (!o) return 13;
    }
    return 0;
}
