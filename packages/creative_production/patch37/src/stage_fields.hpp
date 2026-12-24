#pragma once
#include <string_view>

namespace mtbx::production::detail {
// These fields are identifiers or references, not free-form comments.
// Keep internal spaces and UTF-8 bytes. Reject empty, space-only and
// control-containing values without a process-global locale dependency.
inline bool stage_reference(std::string_view text) noexcept {
 bool visible=false;
 for(char c:text) {
  const auto byte=static_cast<unsigned char>(c);
  if(byte<32U||byte==127U) return false;
  if(byte!=32U) visible=true;
 }
 return visible;
}
inline bool stage_digest(std::string_view text) noexcept {
 return text.size()==71U&&text.starts_with("sha256:")&&
        text.find_first_not_of("0123456789abcdef",7U)==std::string_view::npos;
}
} // namespace mtbx::production::detail
