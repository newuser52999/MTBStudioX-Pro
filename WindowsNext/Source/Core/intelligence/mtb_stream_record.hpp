#pragma once
#include "direct_record.hpp"
#include <atomic>

namespace mtb::ai::direct {
// Read one physical JSONL record without materializing the encoded line.
class RecordInput {
    std::istream& in_;
    const std::atomic<bool>* cancel_;
    static void check(bool ok){if(!ok)throw std::runtime_error("Invalid JSONL reference");}
    char take(){
        char c;
        check(bool(in_.get(c))&&c!='\n');
        return c;
    }
    int peek(){
        int c=in_.peek();
        while(c==' '||c=='\t'||c=='\r'){
            check(!cancel_||!cancel_->load());
            take();
            c=in_.peek();
        }
        return c;
    }
    bool accept(char c){if(peek()!=c)return false;take();return true;}
    void escape(std::string& value){
        std::string encoded="\"\\";
        const char type=take();
        encoded+=type;
        if(type=='u'){
            for(int i=0;i<4;++i)encoded+=take();
            if((encoded[3]=='d'||encoded[3]=='D')&&std::string_view("89abAB").find(encoded[4])!=std::string_view::npos)
                for(int i=0;i<6;++i)encoded+=take();
        }
        encoded+='"';
        std::string decoded;
        check(JsonReader(encoded).read_string(decoded));
        value+=decoded;
    }
    std::string value(std::size_t limit,Record* row=nullptr,const Sink& save={}){
        check(accept('"'));
        std::string block;
        bool nonblank=false;
        auto flush=[&]{
            check(local_llm_detail::valid_utf8(block)&&clean(block,true));
            nonblank=nonblank||clean(block);
            if(!block.empty()){save(block);++row->parts;block.clear();}
        };
        for(;;){
            const auto c=static_cast<unsigned char>(take());
            if(c=='"')break;
            check(c>=32);
            if(c=='\\')escape(block);
            else block+=static_cast<char>(c);
            if(!row)check(block.size()<=limit);
            else if(block.size()>=32768||(block.size()>=24576&&c==' ')){
                check(!cancel_||!cancel_->load());
                // Finish a raw UTF-8 scalar before validating the block.
                for(int i=0;i<3&&(in_.peek()&192)==128;++i)block+=take();
                flush();
            }
        }
        if(row&&row->parts){
            flush();
            check(nonblank);
            return "[Chunked content, "+std::to_string(row->parts)+" blocks. Export for full text.]";
        }
        check(local_llm_detail::valid_utf8(block));
        return block;
    }
public:
    RecordInput(std::istream& in,const std::atomic<bool>* cancel):in_(in),cancel_(cancel){}
    bool next(Record& row,const Sink& save){
        check(!cancel_||!cancel_->load());
        if(in_.eof()||in_.peek()==std::char_traits<char>::eof()){
            check(in_.eof()&&!in_.bad());
            return false;
        }
        check(accept('{'));
        std::set<std::string> keys;
        do{
            auto key=value(16);
            check(keys.insert(key).second&&keys.size()<=9&&accept(':'));
            if(key=="tags"){
                check(accept('['));
                if(!accept(']')){
                    do{check(row.tags.size()<63);row.tags.push_back(value(128));}while(accept(','));
                    check(accept(']'));
                }
            }else row.fields[key]=value(4096,key=="content"?&row:nullptr,save);
        }while(accept(','));
        check(accept('}')&&keys.count("tags")&&Record{}.parse(row.json()));
        if(peek()=='\n')in_.get();
        else check(in_.eof()&&!in_.bad());
        return true;
    }
};
} // namespace mtb::ai::direct
