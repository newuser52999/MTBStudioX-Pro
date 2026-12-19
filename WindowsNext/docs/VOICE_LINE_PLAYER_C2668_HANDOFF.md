# VoiceLinePlayer bind ambiguity repair — 2026-12-16

Owner-supplied Claude Free patch and test report, 2026-12-16; reconciled
against PR #63 head 47577de82a6e233a250b71986fa016254b6715b7.
Original header blob eb8f98f183802c00b3bf79ddf4b1bc821cce6e4d;
test blob cafff13691b36ccbaf4c37afffc5bbae8541198b.
Fourteen repository files were fetched and verified against Git blob hashes.

## Repair
The original two overloads accept either AudioClipView or an owning shared_ptr.
An untyped empty brace list can select either: the new test reproduced the
ambiguity in GCC before the fix. Claude proposed a C++20 constrained
forwarding template. WindowsNext currently sets C++17, including the existing
voice_line_player test target, so use equivalent C++17 enable_if/is_convertible
instead; also works under C++20. No CMake change needed. The body and ownership
semantics remain the same. The integration candidate already corrected check
15's expected 0.25 mix (0.5 sample * 0.5 Voice bus gain), so preserve it.
Checks 27–35 cover empty and full braced clips, null pointers, const/mutable/
rvalue shared pointers, invalid asset/gain/buffer, and playback after a rejected
bind. Existing lifetime and dialogue tests remain intact.

## Actual local result
GCC 14.2.0 Linux. Before: C++17 build of the expanded test failed with
"call of overloaded bind ... is ambiguous". After: voice_line_player,
audio_mixer and dialogue_track tests compiled and exited 0 under both C++17
and C++20 in Release-style builds. Flags:
-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror
-Wno-error=misleading-indentation. Two inherited catalog indentation warnings
remain on voice_line_player (lines 75 and 97); the other two suites produced
no warnings. C++20 ASan/UBSan voice_line_player test exited 0
with leak checks disabled.

    for standard in c++17 c++20; do
      for name in voice_line_player audio_mixer dialogue_track; do
        g++ -std=$standard -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -Wno-error=misleading-indentation WindowsNext/Tests/${name}_test.cpp -o /tmp/mtb_voice_test && /tmp/mtb_voice_test || exit 1
      done
    done
    g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer WindowsNext/Tests/voice_line_player_test.cpp -o /tmp/mtb_voice_san
    ASAN_OPTIONS=detect_leaks=0 /tmp/mtb_voice_san

Claude's independently reported original C++20 patch also passed GCC,
Clang and sanitizers, but that is not additional testing of this exact patch.

## Integration
Review and run native MSVC Windows smoke and full CTest on the continued
integration candidate and FPS branch before merging. No MSVC execution,
full hybrid engine test, full Windows release, or hardware playback claim.
No AppShell, Editor, CMake, CI, packaging or main changes. Coordinate with
Refresh 1 and Refresh 5; do not apply original patch over a newer voice
header. Existing registration can run the updated voice_line_player test.
