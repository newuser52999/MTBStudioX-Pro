#pragma once
#include "mtbx/hi/knowledge_intake.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::knowledge {
struct TextImportLimits {
 std::size_t maximum_document_bytes{4u*1024u*1024u};
 std::size_t maximum_line_bytes{16u*1024u};
 std::size_t maximum_lines{100000u};
 std::size_t maximum_sections{256u};
 std::size_t maximum_section_bytes{256u*1024u};
};
enum class TextImportStatus : std::uint8_t {
 Ok, InvalidInput, InvalidUtf8, UnsupportedControl, DocumentTooLarge,
 LineTooLarge, TooManyLines, TooManySections, SectionTooLarge, EmptyDocument
};
struct TextImportPreview {
 TextImportStatus status{TextImportStatus::InvalidInput};
 std::string document_id;
 std::vector<IntakeDraft> drafts;
 std::size_t lines_read{0};
 std::size_t sections_found{0};
 std::string message;
};
// Structural preview only. Each draft needs separate approve_and_store consent.
[[nodiscard]] TextImportPreview preview_txt(const std::string& document_id,
 const std::string& source_ref,const std::string& utf8_text,TextImportLimits limits = {});
[[nodiscard]] const char* text_import_status_name(TextImportStatus) noexcept;
}
