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
        std::string bytes(dd::max_bytes+1,'\0');
        input.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        if(input.bad()||!input.eof()) return 2;
        bytes.resize(static_cast<std::size_t>(input.gcount()));
        if(!dd::import_batch(directory,key,bytes,std::cin,std::cout)) {
            std::cerr<<"No import. Check approval, schema, studio, ID conflicts, lock and store integrity.\n";
            return 3;
        }
        std::cout<<"Saved. Reconnect Local AI to reload references.\n";
        return 0;
    }
    if(command=="search"){
        dd::Store db;
        if(!db.load_from_file(directory/"knowledge.mtbknowledge"))return 4;
        mtb::ai::native_data::Engine engine(directory,db);
        if(!engine.indexed())return 8;
        for(const auto& id:engine.search(file.u8string(),key)){
            std::string json;
            if(!engine.get(id,json))return 4;
            std::cout<<json<<"\n";
        }
        return 0;
    }
    if(command=="export") {
        dd::Store db;
        std::string json;
        if(!db.load_from_file(directory/"knowledge.mtbknowledge") ) return 4;
        mtb::ai::native_data::Engine engine(directory,db);
        if(!engine.get(key,json))return 4;
        json+='\n';
#ifdef _WIN32
        FILE* out=nullptr;
        if(_wfopen_s(&out,file.c_str(),L"wbx")!=0) return 5;
#else
        FILE* out=std::fopen(file.c_str(),"wbx");
        if(!out) return 5;
#endif
        const auto written=std::fwrite(json.data(),1,json.size(),out);
        return std::fclose(out)==0&&written==json.size()?0:6;
    }
    return 1;
} catch(const std::exception&) {
    std::cerr<<"Local exchange failed. Check paths and permissions.\n";
    return 7;
}
