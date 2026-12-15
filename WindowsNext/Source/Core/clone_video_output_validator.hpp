#pragma once
#include "clone_source_importer.hpp"
#include <cstddef>
#include <span>
namespace mtb::clone {
enum class VideoValidationError { None, UnsupportedExtension, TruncatedHeader, InvalidContainer };
class CloneVideoOutputValidator final {
public:
 static VideoValidationError validate(std::string_view path, std::span<const std::byte> bytes) noexcept {
  if (bytes.size() < 12U) return VideoValidationError::TruncatedHeader;
  const auto is = [&](std::size_t i, char c) { return bytes[i] == static_cast<std::byte>(static_cast<unsigned char>(c)); };
  const auto ext_pos = path.find_last_of('.');
  if (ext_pos == std::string_view::npos) return VideoValidationError::UnsupportedExtension;
  const auto ext = path.substr(ext_pos);
  if (ext == ".mp4" || ext == ".MP4" || ext == ".mov" || ext == ".MOV" || ext == ".m4v" || ext == ".M4V") {
   if (!(is(4,'f') && is(5,'t') && is(6,'y') && is(7,'p'))) return VideoValidationError::InvalidContainer;
   const auto declared = (std::to_integer<unsigned>(bytes[0]) << 24U) |
    (std::to_integer<unsigned>(bytes[1]) << 16U) |
    (std::to_integer<unsigned>(bytes[2]) << 8U) | std::to_integer<unsigned>(bytes[3]);
   if (declared < 8U || declared > bytes.size()) return VideoValidationError::InvalidContainer;
   return VideoValidationError::None;
  }
  if (ext == ".mkv" || ext == ".MKV" || ext == ".webm" || ext == ".WEBM") {
   return is(0,static_cast<char>(0x1A)) && is(1,static_cast<char>(0x45)) &&
    is(2,static_cast<char>(0xDF)) && is(3,static_cast<char>(0xA3))
    ? VideoValidationError::None : VideoValidationError::InvalidContainer;
  }
  if (ext == ".avi" || ext == ".AVI") {
   return is(0,'R') && is(1,'I') && is(2,'F') && is(3,'F') &&
    is(8,'A') && is(9,'V') && is(10,'I') && is(11,' ')
    ? VideoValidationError::None : VideoValidationError::InvalidContainer;
  }
  return VideoValidationError::UnsupportedExtension;
 }
};
} // namespace mtb::clone
