# Speech probe fallback repair — 17 December 2026 (Perth)

Base: PR #67, commit 3ac790b7a72b52d491670ca76ff12a579f609031.
21 source/test/link inputs fetched from that exact commit and verified by Git blob SHA.
No changes to existing dependency files, main, AppShell, Editor, CMake, CI or packaging.

A provider throwing from available() or kind() formerly escaped the local
route and prevented an otherwise authorized LocalFirst fallback. Isolate
discovery failures to the provider. LocalOnly remains local; unapproved
online access remains denied; online discovery failures do not dispatch.
Request validation now also executes within the noexcept exception boundary.

Test record: GCC 14.2.0, Linux. Original code plus extended test compiled
and linked, then exited 23 (approved local discovery failure skipped fallback).
Initial link attempt lacked optional codec definitions; corrected by linking
the original unchanged audio_optional_codec_decoder.cpp and its existing
dr_flac/stb_vorbis dependencies. After patch: C++17 and C++20 both exit 0.
Test TU strict warnings are errors; codec TU compiled without those flags
because it includes third-party implementations.

    for std in c++17 c++20; do
      g++ -std=$std -O2 -DNDEBUG -c WindowsNext/Source/Core/audio_optional_codec_decoder.cpp -o /tmp/mtb_codec_$std.o
      g++ -std=$std -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/speech_generation_service_test.cpp /tmp/mtb_codec_$std.o -o /tmp/mtb_speech_probe_$std
      /tmp/mtb_speech_probe_$std
    done

Mock provider test only; no actual speech service/network calls, Windows
MSVC, native full build or installer verification. Existing provider
lifetime and host synchronization contract unchanged. Preserve prior
routing policy PR #21 and #67 ancestry. Handoff patch is the source/test
diff, with no dependency or build script edits.
