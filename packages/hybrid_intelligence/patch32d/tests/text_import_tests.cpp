#include "mtbx/hi/text_import.hpp"
#include "mtbx/hi/knowledge_intake.hpp"
#include <cstdio>
#include <iostream>
#include <string>
using namespace mtbx::hi::knowledge;
int main() {
 const std::string doc="# XPBD Formula\r\ncompliance = 1 / (stiffness * dt * dt)\r\n"
  "Reference explanation.\r\n\r\n## Solver Algorithm\n"
  "Algorithm: project constraints iteratively.\nComplexity is workload dependent.\n";
 auto p=preview_txt("doc-001","upload://notes.txt",doc);
 if(p.status!=TextImportStatus::Ok||p.sections_found!=2||p.drafts.size()!=2) return 1;
 if(p.drafts[0].title!="XPBD Formula"||p.drafts[0].kind!=Kind::Formula||
    p.drafts[0].source_ref!="upload://notes.txt#section-1") return 2;
 if(p.drafts[1].title!="Solver Algorithm"||p.drafts[1].kind!=Kind::Algorithm||
    p.drafts[1].content.find("project constraints")==std::string::npos) return 3;
 const std::string path="mtb_hi_txt_import_test.db"; std::remove(path.c_str());
 if(approve_and_store(path,p.drafts[0],false).status!=IntakeStatus::ApprovalRequired) return 4;
 if(load_snapshot(path).status!=SnapshotStatus::OpenError) return 5;
 if(approve_and_store(path,p.drafts[0],true).status!=IntakeStatus::Saved) return 6;
 auto stored=load_snapshot(path);
 if(stored.status!=SnapshotStatus::Ok||stored.entries.size()!=1||
    stored.entries[0].trust!=Trust::Unverified||stored.entries[0].license!=LicenseState::Unknown) return 7;
 TextImportLimits tiny{}; tiny.maximum_document_bytes=4;
 if(preview_txt("doc","src","longer",tiny).status!=TextImportStatus::DocumentTooLarge) return 8;
 TextImportLimits line{}; line.maximum_line_bytes=3;
 if(preview_txt("doc","src","1234",line).status!=TextImportStatus::LineTooLarge) return 9;
 TextImportLimits count{}; count.maximum_lines=1;
 if(preview_txt("doc","src","a\nb",count).status!=TextImportStatus::TooManyLines) return 10;
 TextImportLimits sections{}; sections.maximum_sections=1;
 if(preview_txt("doc","src","# A\nx\n# B\ny",sections).status!=TextImportStatus::TooManySections) return 11;
 TextImportLimits section{}; section.maximum_section_bytes=4;
 if(preview_txt("doc","src","# A\nlong text",section).status!=TextImportStatus::SectionTooLarge) return 12;
 if(preview_txt("doc","src",std::string("bad\\xff",4)).status!=TextImportStatus::InvalidUtf8) return 13;
 if(preview_txt("doc","src",std::string("a\\0b",3)).status!=TextImportStatus::UnsupportedControl) return 14;
 if(preview_txt("doc","src"," \r\n\t").status!=TextImportStatus::EmptyDocument) return 15;
 if(preview_txt("","src","x").status!=TextImportStatus::InvalidInput) return 16;
 std::remove(path.c_str());
 std::cout<<"text_import_tests: 16 checks passed\\n";
 return 0;
}
