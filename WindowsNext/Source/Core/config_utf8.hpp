#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>
#include <string>

namespace mtb::config_utf8 {
// Stage files have at most 64 paths of 32767 UTF-16 units each.
inline constexpr int max_bytes = 16 * 1024 * 1024;

template<class Parse, class Config>
bool read(const std::filesystem::path& path, Parse parse, Config& value) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return false;
    const std::streamoff length = file.tellg();
    if (length <= 0 || length > max_bytes) return false;
    std::string bytes(static_cast<std::size_t>(length), '\0');
    file.seekg(0);
    if (!file.read(bytes.data(), length) || file.peek() != std::char_traits<char>::eof() || file.bad())
        return false;
    const int size = static_cast<int>(length);
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    if (!count) return false;
    std::wstring text(static_cast<std::size_t>(count), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, text.data(), count) != count)
        return false;
    if (text.front() == L'\uFEFF') text.erase(0, 1);
    std::wistringstream input(text);
    input.imbue(std::locale::classic());
    return parse(input, value);
}

template<class Serialize, class Config>
bool write(const std::filesystem::path& path, Serialize serialize, const Config& value) {
    std::wostringstream output;
    output.imbue(std::locale::classic());
    if (!serialize(output, value) || !output) return false;
    const auto text = output.str();
    if (text.empty() || text.size() > static_cast<std::size_t>(max_bytes)) return false;
    const int size = static_cast<int>(text.size());
    const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size, nullptr, 0, nullptr, nullptr);
    if (!count || count > max_bytes) return false;
    std::string bytes(static_cast<std::size_t>(count), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size, bytes.data(), count, nullptr, nullptr) != count)
        return false;
    // Finish validation before opening the destination. Preserve Windows text line endings.
    std::ofstream file(path);
    if (!file) return false;
    file.write(bytes.data(), count);
    file.close();
    return static_cast<bool>(file);
}
} // namespace mtb::config_utf8
