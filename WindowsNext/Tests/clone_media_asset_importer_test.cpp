#include "../Source/Core/clone_media_asset_importer.hpp"
#include <filesystem>
#include <fstream>
using namespace mtb::clone;
int main(){
 const auto root=std::filesystem::temp_directory_path()/"mtb_clone_media_import_test";
 std::error_code ec;std::filesystem::remove_all(root,ec);
 CloneFolderLayout layout(root);std::filesystem::create_directories(layout.source_data(),ec);if(ec)return 1;
 {std::ofstream f(layout.source_data()/"clip.mp4",std::ios::binary);const char bytes[]="test-video-data";f.write(bytes,sizeof(bytes));if(!f)return 2;}
 {std::ofstream f(layout.source_data()/"still.png",std::ios::binary);const char bytes[]="test-image-data";f.write(bytes,sizeof(bytes));if(!f)return 3;}
 {std::ofstream f(layout.source_data()/"wrong.txt",std::ios::binary);f<<"bad";}
 mtb::sim_make::HybridProjectSession session;mtb::sim_make::ProjectSetup setup;setup.project_name="Clone import";
 if(!session.create(setup))return 4;
 std::uint64_t video=0,image=0;
 if(!CloneMediaAssetImporter::register_media(session,layout,mtb::sim_make::AssetKind::Video,"Clip","clip.mp4",1024,video)||video!=1)return 5;
 if(!CloneMediaAssetImporter::register_media(session,layout,mtb::sim_make::AssetKind::Image,"Still","still.png",1024,image)||image!=2)return 6;
 const auto* v=session.assets().find(video);const auto* im=session.assets().find(image);
 if(!v||v->kind!=mtb::sim_make::AssetKind::Video||v->state!=mtb::sim_make::AssetState::Imported||v->content_hash.empty())return 7;
 if(!im||im->kind!=mtb::sim_make::AssetKind::Image)return 8;
 std::uint64_t rejected=99;
 if(CloneMediaAssetImporter::register_media(session,layout,mtb::sim_make::AssetKind::Video,"Wrong","wrong.txt",1024,rejected)||rejected!=0)return 9;
 if(CloneMediaAssetImporter::register_media(session,layout,mtb::sim_make::AssetKind::Video,"Escape","../clip.mp4",1024,rejected))return 10;
 if(CloneMediaAssetImporter::register_media(session,layout,mtb::sim_make::AssetKind::Video,"Too big","clip.mp4",1,rejected))return 11;
 if(CloneMediaAssetImporter::register_media(session,layout,mtb::sim_make::AssetKind::Video,"Duplicate","clip.mp4",1024,rejected))return 12;
 if(session.assets().records().size()!=2U)return 13;
 std::filesystem::remove_all(root,ec);return ec?14:0;
}