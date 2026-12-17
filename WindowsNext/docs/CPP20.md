# C++20 (owner request, 2026-12-14)

All WindowsNext targets build as C++20 (`CMAKE_CXX_STANDARD 20`, required,
no compiler extensions): the native runtime, every test and the Qt editor.

## The one rule that changed
In C++20 `path::u8string()` returns `std::u8string` and
`std::filesystem::u8path` is deprecated. Use `Source/Core/utf8_path.hpp`:

| Instead of | Use |
| --- | --- |
| `std::filesystem::u8path(s)` | `mtb::utf8_path(s)` |
| `p.u8string()` (as `std::string`) | `mtb::path_utf8(p)` |
| `p.generic_u8string()` | `mtb::path_generic_utf8(p)` |
| `u8"text"` stored in `std::string` | `"text"` (sources are UTF-8, MSVC builds with `/utf-8`) |

The helpers behave the same under C++17, so older branches can merge this.

## Verified
Before the switch every Core source and test (184 files that build outside
Windows) was compiled as both C++17 and C++20; the 10 that failed only under
C++20 all came from the u8string change above. Windows CI builds the native
runtime, all 196 tests and the editor with MSVC in C++20 mode.

## Using C++20 going forward
Fine to use: `std::span`, designated initialisers, `<=>`/defaulted
comparisons, concepts, `contains`, `starts_with`/`ends_with`,
`std::bit_cast`, `[[likely]]`. Check MSVC support before `std::format`
in hot paths or modules; no C++20 modules yet (CMake/MSVC tooling cost).
