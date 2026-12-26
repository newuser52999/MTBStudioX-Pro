#include "../../Source/Core/intelligence/direct_data.hpp"
#include <cstdio>
namespace fs=std::filesystem;
namespace dd=mtb::ai::direct;
#ifdef _WIN32
int wmain(int argc,wchar_t** argv)
#else
int main(int argc,char** argv)
#endif
try {
    if(argc!=5) {
        std::cerr<<"mtb_direct_data import <AI-directory> <studio> <input.jsonl>\n"
                   "mtb_direct_data export <AI-directory> <original-id> <new.jsonl>\n";
        std::cerr<<"mtb_direct_data search <AI-directory> <studio> <query>\n";
        return 1;
    }
    const auto command=fs::path(argv[1]).u8string();
    const fs::path directory(argv[2]),file(argv[4]);
    const auto key=fs::path(argv[3]).u8string();
    if(command=="import") {
        std::ifstream input(file,std::ios::binary);
        if(!input) return 2;
        if(!dd::import_batch(directory,key,input,std::cin,std::cout)) {
            std::cerr<<"No import. Check approval, schema, studio, ID conflicts, lock and store integrity.\n";
            return 3;
        }
        std::cout<<"Saved. Reconnect Local AI to reload references.\n";
        return 0;
    }
    if(command=="search"){
        auto engine=mtb::ai::native_data::Engine::browse(directory);
        for(const auto& id:engine->search(file.u8string(),key)){
            if(!engine->stream_json(id,[](const std::string& bytes){std::cout<<bytes;}))return 4;
            if(!(std::cout<<"\n"))return 6;
        }
        return 0;
    }
    if(command=="export") {
        auto engine=mtb::ai::native_data::Engine::browse(directory);
        return dd::export_file(*engine,key,file);
    }
    return 1;
} catch(const std::exception&) {
    std::cerr<<"Local exchange failed. Check paths and permissions.\n";
    return 7;
}
