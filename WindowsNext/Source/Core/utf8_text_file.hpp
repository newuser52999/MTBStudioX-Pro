#pragma once
// UTF-8 text files for wide-string config readers and writers.
// Replaces std::codecvt_utf8_utf16 (deprecated in C++17, removed in C++26).
// Reading strips a UTF-8 byte order mark (Notepad adds one) and turns invalid
// or truncated bytes into U+FFFD instead of failing the whole stream.
// Writing never emits a BOM; lone UTF-16 surrogates become U+FFFD.
// Works for 16-bit wchar_t (Windows, UTF-16) and 32-bit wchar_t (UTF-32).
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace mtb::text {

inline constexpr char32_t replacement_char = 0xFFFD;

inline void append_code_point(std::wstring& out, char32_t cp) {
  if constexpr (sizeof(wchar_t) == 2) {
    if (cp >= 0x10000) {
      cp -= 0x10000;
      out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
      out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
      return;
    }
  }
  out.push_back(static_cast<wchar_t>(cp));
}

inline std::wstring utf8_to_wide(std::string_view in) {
  if (in.size() >= 3 && static_cast<unsigned char>(in[0]) == 0xEF &&
      static_cast<unsigned char>(in[1]) == 0xBB && static_cast<unsigned char>(in[2]) == 0xBF)
    in.remove_prefix(3);
  std::wstring out;
  out.reserve(in.size());
  std::size_t i = 0;
  while (i < in.size()) {
    const unsigned char b = static_cast<unsigned char>(in[i]);
    if (b < 0x80) { out.push_back(static_cast<wchar_t>(b)); ++i; continue; }
    std::size_t len = 0;
    char32_t cp = 0, min = 0;
    if (b >= 0xC2 && b <= 0xDF) { len = 2; cp = b & 0x1F; min = 0x80; }
    else if (b >= 0xE0 && b <= 0xEF) { len = 3; cp = b & 0x0F; min = 0x800; }
    else if (b >= 0xF0 && b <= 0xF4) { len = 4; cp = b & 0x07; min = 0x10000; }
    else { append_code_point(out, replacement_char); ++i; continue; }  // stray continuation, C0/C1, F5+
    std::size_t k = 1;
    for (; k < len && i + k < in.size(); ++k) {
      const unsigned char c = static_cast<unsigned char>(in[i + k]);
      if ((c & 0xC0) != 0x80) break;
      cp = (cp << 6) | (c & 0x3F);
    }
    if (k < len) { append_code_point(out, replacement_char); i += k; continue; }  // truncated: resync at the bad byte
    i += len;
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = replacement_char;  // overlong, out of range, surrogate
    append_code_point(out, cp);
  }
  return out;
}

inline void append_utf8(std::string& out, char32_t cp) {
  if (cp < 0x80) out.push_back(static_cast<char>(cp));
  else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

inline std::string wide_to_utf8(std::wstring_view in) {
  std::string out;
  out.reserve(in.size());
  for (std::size_t i = 0; i < in.size(); ++i) {
    char32_t cp = static_cast<char32_t>(static_cast<std::make_unsigned_t<wchar_t>>(in[i]));
    if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < in.size()) {
      const char32_t low = static_cast<char32_t>(static_cast<std::make_unsigned_t<wchar_t>>(in[i + 1]));
      if (low >= 0xDC00 && low <= 0xDFFF) { cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00); ++i; }
    }
    if ((cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) cp = replacement_char;
    append_utf8(out, cp);
  }
  return out;
}

// Reads the whole file. False if it cannot be opened or read.
inline bool read_utf8_file(const std::filesystem::path& path, std::wstring& text) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (in.bad()) return false;
  text = utf8_to_wide(bytes);
  return true;
}

// Creates or truncates the file. False on any open, write or close failure.
inline bool write_utf8_file(const std::filesystem::path& path, std::wstring_view text) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  const std::string bytes = wide_to_utf8(text);
  out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  out.close();
  return bool(out);
}

}  // namespace mtb::text
