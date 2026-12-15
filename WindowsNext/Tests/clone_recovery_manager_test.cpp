#include "../Source/Core/clone_recovery_manager.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
using namespace mtb::clone;
static bool make_jpeg(const std::filesystem::path& p){std::ofstream f(p,std::ios::binary);const unsigned char b[]={0xff,0xd8,0xff,0xd9};f.write(reinterpret_cast<const char*>(b),4);return bool(f);}
int main(){
 const auto root=std::filesystem::temp_directory_path()/"mtb_clone_recovery_test";
 std::error_code ec;std::filesystem::remove_all(root,ec);
 CloneFolderLayout layout(root);const auto seq=layout.working_data()/"Frames"/"good";
 std::filesystem::create_directories(seq,ec);if(ec)return 1;
 if(!make_jpeg(seq/"frame_00000000.jpg")||!make_jpeg(seq/"frame_00000001.jpg"))return 2;
 {std::ofstream f(seq/"frames.txt");f<<"MTB_FRAME_SEQUENCE 1\nFPS 2\nCOUNT 2\n0 0/2\n1 1/2\n";if(!f)return 3;}
 const auto vfr=layout.working_data()/"Frames"/"vfr";std::filesystem::create_directories(vfr,ec);if(ec)return 16;
 if(!make_jpeg(vfr/"frame_00000000.jpg")||!make_jpeg(vfr/"frame_00000001.jpg"))return 17;
 {std::ofstream f(vfr/"frames.txt");f<<"MTB_FRAME_SEQUENCE 2\\nFPS 2\\nCOUNT 2\\n0 0\\n1 500\\n";}
 const auto broken=layout.working_data()/"Frames"/"broken";std::filesystem::create_directories(broken,ec);if(ec)return 4;
 {std::ofstream f(broken/"frames.txt");f<<"MTB_FRAME_SEQUENCE 1\nFPS 2\nCOUNT 2\n0 0/2\n1 1/2\n";}
 if(!make_jpeg(broken/"frame_00000000.jpg"))return 5;
 const auto staging=layout.working_data()/"interrupted.staging";std::filesystem::create_directories(staging,ec);if(ec)return 6;
 if(!make_jpeg(staging/"frame_00000000.jpg"))return 13;
 auto scan=CloneRecoveryManager::scan(layout);
 if(!scan.completed||scan.valid_sequences!=2U||scan.findings.size()<2U)return 7;
 bool found_reusable=false;for(const auto& finding:scan.findings)if(finding.kind==RecoveryFindingKind::IncompleteFrameStaging&&finding.reusable_frames==1U)found_reusable=true;
 if(!found_reusable)return 14;
 if(!CloneRecoveryManager::write_report(layout,scan))return 8;
 if(!std::filesystem::is_regular_file(layout.reports()/"recovery_report.txt"))return 9;
 if(CloneRecoveryManager::write_report(layout,scan))return 10;
 // Read-only scan must preserve interrupted staging and source sequence files.
 if(!std::filesystem::is_directory(staging)||!std::filesystem::is_regular_file(seq/"frame_00000000.jpg"))return 11;
 std::filesystem::remove_all(root,ec);return ec?12:0;
}