#include "../Source/Core/clone_recovery_workflow.hpp"
#include <filesystem>
#include <fstream>
using namespace mtb::clone;
static bool jpeg(const std::filesystem::path& p){std::ofstream f(p,std::ios::binary);const unsigned char b[]={0xff,0xd8,0xff,0xd9};f.write(reinterpret_cast<const char*>(b),4);return bool(f);}
int main(){
 const auto root=std::filesystem::temp_directory_path()/"mtb_clone_recovery_workflow_test";std::error_code ec;std::filesystem::remove_all(root,ec);
 CloneFolderLayout layout(root);const auto stage=layout.working_data()/"import.staging";std::filesystem::create_directories(stage,ec);if(ec)return 1;
 if(!jpeg(stage/"frame_00000000.jpg"))return 2;
 CloneRecoveryWorkflow workflow(layout);if(!workflow.refresh()||!workflow.scanned()||workflow.findings().findings.size()!=1U)return 3;
 const auto path=workflow.findings().findings.front().relative_path;
 if(!workflow.choose(path,RecoveryAction::ResumeStaging)||workflow.decisions().size()!=1U||workflow.decisions().front().expected_reusable_frames!=1U)return 4;
 if(workflow.choose("not-found",RecoveryAction::Dismiss))return 5;
 if(!workflow.save_review_report())return 6;
 if(workflow.save_review_report())return 7;
 if(!std::filesystem::is_directory(stage)||!std::filesystem::is_regular_file(stage/"frame_00000000.jpg"))return 8;
 std::vector<FfmpegVideoProvider::ExtractedVideoFrame> frames(2U);
 for(std::size_t i=0;i<frames.size();++i){frames[i].frame_index=i;frames[i].jpeg_bytes={std::byte{0xff},std::byte{0xd8},std::byte{0xff},std::byte{0xd9}};}
 const auto resumed=workflow.resume_frames(path,2U,frames);
 if(!resumed||resumed.frame_count!=2U)return 10;
 if(std::filesystem::exists(stage)||!std::filesystem::is_regular_file(layout.working_data()/resumed.relative_directory/"frames.txt"))return 11;
 std::filesystem::remove_all(root,ec);return ec?9:0;
}