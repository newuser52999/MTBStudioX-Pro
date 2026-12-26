#include "../../Source/Core/intelligence/direct_data.hpp"
#include <chrono>
namespace ai=mtb::ai;
namespace dd=ai::direct;
namespace fs=std::filesystem;
#define CHECK(expr) do { if(!(expr)){std::cerr<<"Failed at "<<__LINE__<<" "<<#expr<<"\n";return 1;} } while(false)
#include "answer_quality.hpp"
int main(int argc,char** argv){
    const bool scale=argc>1&&std::string(argv[1])=="--scale";
    const auto dir=fs::temp_directory_path()/("mtb-direct-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{dir};
    if(argc>1&&std::string(argv[1])=="--live-quality"){
        CHECK(argc==4);
        return quality::run(dir,argv[2],argv[3]);
    }
    const auto path=dir/"knowledge.mtbknowledge";
    const std::string row=R"({"schema":"mtb.knowledge.1","kind":"formula","id":"a","title":"Zephyr interpolation","source_ref":"fixture","summary":"Check timing","content":"TICK-185\n\u03c0\r\nend","evidence_ref":"example","tags":["simulation"]})";
    auto put=[&](const std::string& input,std::string reply="y",std::string domain="game"){
        std::istringstream in(reply);
        std::ostringstream preview;
        std::istringstream source(input);
        return dd::import_batch(dir,domain,source,in,preview);
    };
    auto bytes=[&](){std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});};
    CHECK(!put(row,"n")&&!fs::exists(path));
    CHECK(!put(row+"\n{}")&&!put(row+"\n"+row));
    CHECK(!put(row.substr(0,row.size()-1)+",\"verified\":true}"));
    CHECK(!put(row.substr(0,row.size()-1)+",\"id\":\"b\"}"));
    CHECK(!put(row,"y","invalid")&&!put(std::string(1048577,'x')));
    CHECK(!fs::exists(path));
    dd::Store before;
    CHECK(before.upsert({"manual:keep","shared","Existing","Retained",{},"local",true,90,1}));
    dd::Record legacy;
    CHECK(legacy.parse(row));
    legacy.fields["id"]="legacy";
    legacy.fields["content"]="historic";
    legacy.fields["title"]="Historic";
    CHECK(before.upsert(legacy.entry("movie")));
    CHECK(before.save_to_file(path)&&before.save_to_file(path));
    const auto lessons=dir/"learning.mtblearn";
    ai::v2::EnhancedEpisodicMemoryStore memory;
    ai::v2::AlgorithmLearningRecord record;
    record.id="failure:orion";record.studio=ai::v2::StudioDomain::Game;record.algorithm_id="orion";
    record.outcome=ai::v2::LearningOutcome::Failed;record.why_explanation="texture too large";
    record.provenance="manual:test";record.licence="MIT";
    CHECK(memory.record(record)&&memory.save_to_file(lessons));
    auto read=[](const fs::path& p){std::ifstream f(p,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});};
    auto history=read(lessons);
    const auto index=dir/ai::native_data::filename;
    CHECK(!put(legacy.json())&&!fs::exists(index));
    CHECK(ai::native_data::Engine::browse(dir)->count()==2);
    auto original=bytes();
    CHECK(put(row+"\r\n"));
    dd::Store backup;
    CHECK(backup.load_from_file(dir/"knowledge.mtbknowledge.bak")&&backup.size()==2);
    auto saved=bytes();
    CHECK(saved==original&&!put(row)&&saved==bytes());
    std::string second=row;
    second.replace(second.find("\"a\""),3,"\"b\"");
    CHECK(!put(second+"\n"+row)&&saved==bytes());
    CHECK(fs::create_directory(dir/".direct-import.lock"));
    CHECK(!put(second)&&saved==bytes());
    fs::remove(dir/".direct-import.lock");
    std::string body;
    ai::startup::Preferences prefs{false,"http://127.0.0.1:18080","test",""};
    ai::startup::Connection connection(prefs,[&](const ai::LocalHttpRequest& req){
        if(req.method=="GET")return ai::LocalHttpResponse{200,R"({"data":[{"id":"test"}]})"};
        body=req.body;
        return ai::LocalHttpResponse{200,R"({"choices":[{"message":{"content":"ok"}}]})"};
    });
    connection.open(dir);
    CHECK(connection.reference_count==3&&connection.lesson_count==1);
    dd::Entry keep;
    CHECK(connection.knowledge->copy_by_id("manual:keep",keep)&&keep.verified&&keep.confidence==90&&keep.timestamp==1);
    CHECK(connection.knowledge->copy_by_id("direct:legacy",keep)&&keep.content==legacy.entry("movie").content);
    CHECK(connection.learning.recall("Zephyr",ai::StudioDomain::Movie,3).references.empty());
    const auto hit=connection.learning.recall("Zephyr",ai::StudioDomain::Game,3);
    CHECK(hit.references.size()==1&&!hit.references[0].entry.verified);
    ai::LocalAiRuntime runtime;
    runtime.learning()=connection.learning;
    ai::AiTaskRequest request;
    request.prompt="Zephyr interpolation";
    auto answer=connection.answer(runtime,request,ai::StudioDomain::Game);
    CHECK(answer.ok&&!answer.used_remote&&body.find("TICK-185")!=std::string::npos);
    CHECK(body.find("UNVERIFIED")!=std::string::npos);
    std::string out;
    CHECK(!dd::export_one(*connection.knowledge,"manual:keep",out));
    CHECK(dd::export_one(*connection.knowledge,"a",out));
    dd::Record expected;
    CHECK(expected.parse(row)&&expected.json()==out);
    CHECK(put(second,"y","shared"));
    connection.open(dir);
    for(auto studio:{ai::StudioDomain::Game,ai::StudioDomain::Asset3D,ai::StudioDomain::Animation,
                     ai::StudioDomain::Movie,ai::StudioDomain::Simulation})
        CHECK(!connection.learning.recall("Zephyr",studio,3).references.empty());
    CHECK(history==read(lessons));
    namespace native=ai::native_data;

    CHECK(fs::is_regular_file(index));
    {
        dd::ImportLock held(dir/".mtb-native-writer");
        CHECK(held.held()&&!dd::ImportLock(dir/".mtb-native-writer").held());
    }
    CHECK(dd::ImportLock(dir/".mtb-native-writer").held());
    {
        native::Engine engine(index);
        CHECK(engine.count()==4);
        CHECK(engine.search("Zephyr","game").size()==2);
        CHECK(engine.search("Zephyr","movie")==std::vector<std::string>{"b"});
        CHECK(engine.get("a",out)&&out==expected.json()&&engine.disk_reads==1);
        auto budget=engine.budget();
        CHECK(engine.get("a",out)&&engine.hits==1&&engine.budget()>budget);
        CHECK(!engine.get("manual:keep",out));
        std::cout<<"Native SQLite mapping window "<<engine.mapped_bytes<<" bytes\n";
    }
    {
        native::Database db(index);
        auto q=db.query("SELECT COUNT(*) FROM objects");
        CHECK(q.next()&&q.number(0)==3); // same content in two studio scopes
    }
    {
        native::Database transaction(index);
        transaction.exec("BEGIN IMMEDIATE");
        transaction.exec("DELETE FROM refs");
        // Deliberately close without COMMIT.
    }
    {
        native::Engine reopened(index);
        CHECK(reopened.count()==4&&reopened.get("b",out));
    }
    {
        native::Database db(index);
        db.exec("BEGIN IMMEDIATE");
        db.exec("UPDATE objects SET packed=x'4C0000'");
        db.exec("COMMIT");
        native::Engine damaged(index);
        CHECK(damaged.get("a",out)&&out==expected.json()&&damaged.fallbacks==1);
    }
    {
        native::Database db(index);
        db.exec("UPDATE objects SET packed=(SELECT packed FROM recovery WHERE recovery.oid=objects.oid)");
        // Prove subsequent imports do not rewrite prior rows.
        for(const auto* table:{"refs","terms","objects"}){
            for(const auto* op:{"DELETE","UPDATE"}){
                const auto sql=std::string("CREATE TRIGGER protect_")+table+op+" BEFORE "+op+
                    " ON "+table+" BEGIN SELECT RAISE(ABORT,'prior row modified'); END";
                db.exec(sql.c_str());
            }
        }
    }
    dd::Record third=expected;
    third.fields["id"]="c";
    third.fields["title"]="Topaz";
    third.fields["content"]=std::string(5000,'r');
    CHECK(!put(third.json()+"\n"+second)&&connection.knowledge->size()==4);
    CHECK(put(third.json())&&connection.knowledge->size()==5);
    CHECK(connection.learning.recall("Topaz",ai::StudioDomain::Game,3).references.size()==1);
    CHECK(bytes()==original&&read(dir/"knowledge.mtbknowledge.bak")==original&&read(lessons)==history);
    // A late duplicate in the input, a conflict with an old ID and cancellation
    // must all preserve the pre-existing database, including its record count.
    const auto large=dir/"stream.jsonl";
    {
        std::ofstream file(large,std::ios::binary);
        auto next=third;
        next.fields["content"]=std::string(16000,'r');
        for(int i=0;i<300;++i){
            next.fields["id"]="extra-"+std::to_string(i);
            file<<next.json()<<"\r\n";
        }
    }
    CHECK(fs::file_size(large)>4194304);
    {
        std::ifstream input(large,std::ios::binary);
        auto review=dd::Review::stage(input);
        CHECK(review&&review->size()==300&&review->page(8).find("extra-8")!=std::string::npos);
        std::atomic<bool> cancel{true};
        CHECK(!dd::save_reviewed(dir,"game",*review,&cancel));
        cancel=false;
        bool interrupted=false;
        try{
            native::Engine db(index);
            db.append(dir,"game",[&](auto emit){
                review->replay([&](const dd::Record& r){emit(r);cancel=true;},&cancel);
            });
        }catch(const std::exception&){interrupted=true;}
        CHECK(interrupted&&connection.knowledge->size()==5);
    }
    auto tail=[&](const std::string& last){
        const auto n=fs::file_size(large);
        std::ofstream(large,std::ios::app|std::ios::binary)<<last;
        std::ifstream input(large,std::ios::binary);
        auto review=dd::Review::stage(input);
        input.close();
        fs::resize_file(large,n);
        return review;
    };
    CHECK(!tail("{}"));
    auto repeat=third;
    repeat.fields["id"]="extra-0";
    CHECK(!tail(repeat.json()));
    auto conflict=tail(expected.json());
    CHECK(conflict&&conflict->size()==301&&!dd::save_reviewed(dir,"game",*conflict));
    CHECK(connection.knowledge->size()==5&&!connection.knowledge->copy_by_id("direct:extra-0",keep));
    CHECK(bytes()==original&&read(lessons)==history);
    std::cout<<"PASS streaming late invalid, duplicate, ID conflict and cancellation rollback\n";
    if(scale){
        std::uint32_t state=123;
        std::size_t total=0;
        std::ofstream stream(large,std::ios::binary);
        for(int batch=0;batch<33;++batch){
            for(int i=0;i<256;++i){
                auto r=third;
                r.fields["id"]="bulk-"+std::to_string(batch*256+i);
                auto& body=r.fields["content"];
                for(char& c:body){
                    state=state*1664525u+1013904223u;
                    c=static_cast<char>('a'+((state>>24)%26));
                }
                total+=body.size();
                if(i==255&&batch==32)r.fields["title"]="Lastvolume";
                stream<<r.json()<<"\n";
            }
        }
        stream.close();
        CHECK(stream.good());
        std::ifstream input(large,std::ios::binary);
        auto review=dd::Review::stage(input);
        CHECK(review&&review->size()==8448&&dd::save_reviewed(dir,"game",*review));
        CHECK(total>32*1024*1024&&fs::file_size(index)>32*1024*1024);
        connection.open(dir);
        CHECK(connection.reference_count==8453&&connection.lesson_count==1);
        CHECK(connection.learning.recall("Lastvolume",ai::StudioDomain::Game,3).references.size()==1);
        CHECK(dd::export_one(*connection.knowledge,"a",out)&&out==expected.json());
        native::Engine paged(index);
        std::string cursor;
        std::size_t seen=0;
        for(;;){
            auto page=paged.page(cursor);
            if(page.empty())break;
            CHECK(page.size()<=101&&page.front()>cursor);
            if(page.size()==101)page.pop_back();
            cursor=page.back();seen+=page.size();
        }
        CHECK(seen==8452);
        std::cout<<"PASS "<<total<<" payload bytes, 8453 references, bounded pages and restart\n";
    }
#ifdef _WIN32
    DWORD handles_before=0,handles_after=0;
    CHECK(GetProcessHandleCount(GetCurrentProcess(),&handles_before));
#endif
    for(int i=0;i<50;++i){
        native::Engine cycle(index);
        CHECK(cycle.get("c",out)&&out==third.json()&&cycle.get("c",out));
        CHECK(cycle.search("Topaz","game").size()>=1);
        CHECK(!cycle.get("missing",out));
    }
#ifdef _WIN32
    CHECK(GetProcessHandleCount(GetCurrentProcess(),&handles_after));
    std::cout<<"Windows handles before/after 50 sessions "<<handles_before<<"/"<<handles_after<<"\n";
    CHECK(handles_after<=handles_before);
#endif
    for(const auto& data:{std::string("small"),std::string(65536,'A'),
                          std::string("abcdeabcdeabcdeabcdeabcdeabcdeabcdeabcdeabcde")}){
        const auto packed=native::codec::pack(data);
        CHECK(native::codec::unpack(packed,data.size())==data);
        bool rejected=false;
        try{native::codec::unpack(packed.substr(0,packed.size()-1),data.size());}
        catch(const std::runtime_error&){rejected=true;}
        CHECK(rejected);
    }
    CHECK(native::codec::pack(std::string(65536,'A'))[0]=='Z');
    CHECK(native::codec::pack("abcdeabcdeabcdeabcdeabcdeabcdeabcdeabcdeabcde")[0]=='L');
    std::cout<<"MTB Native Data Engine offline storage, delta, dedup, recovery and routing passed\n";
    {
        const auto folder=dir/"chunk-test";
        const auto source=dir/"large.jsonl",copy=dir/"copy.jsonl";
        const std::string prefix=R"({"content":")";
        const std::string suffix=std::string(12000,'.')+R"( sharedsignal tailneedle exactpayload","evidence_ref":"","id":"large","kind":"formula","schema":"mtb.knowledge.1","source_ref":"local","summary":"retain","title":"Stream","tags":[]})";
        {
            std::ofstream file(source,std::ios::binary);
            file<<prefix<<std::string(32750,'.')<<"sharedsignal crossboundary "<<R"(\ud83d\ude80\n)";
            for(int i=0;i<40;++i)file<<std::string(32767,'x')<<"\xc3\xa9";
            file<<suffix;
        }
        std::istringstream old(row);
        auto initial=dd::Review::stage(old);
        CHECK(initial&&dd::save_reviewed(folder,"game",*initial));
        std::ifstream file(source,std::ios::binary);
        auto large=dd::Review::stage(file);
        CHECK(large&&large->size()==1&&large->preview_size()>32);
        CHECK(large->page(8).find("Content block")!=std::string::npos);
        {
            native::Database db(folder/native::filename);
            db.exec("CREATE TABLE chunks(id BLOB,part INTEGER,oid INTEGER,digest BLOB,PRIMARY KEY(id,part)) WITHOUT ROWID");
            db.exec("CREATE TRIGGER stop_chunk BEFORE INSERT ON chunks WHEN NEW.part=9 BEGIN SELECT RAISE(ABORT,'test'); END");
            CHECK(!dd::save_reviewed(folder,"game",*large));
            CHECK(native::Engine::browse(folder)->count()==1);
            auto remaining=db.query("SELECT COUNT(*) FROM chunks");
            CHECK(remaining.next()&&remaining.number(0)==0);
        }
        {
            native::Database db(folder/native::filename);
            db.exec("DROP TRIGGER stop_chunk");
        }
        CHECK(dd::save_reviewed(folder,"game",*large));
        CHECK(!dd::save_reviewed(folder,"game",*large));
        auto reader=native::Engine::browse(folder);
        std::string json;
        CHECK(reader->count()==2&&reader->get("a",json)&&!reader->get("large",json));
        CHECK(reader->search("tailneedle","game")==std::vector<std::string>{"large"});
        CHECK(reader->search("crossboundary","game").size()==1);
        CHECK(!reader->recall("crossboundary",ai::v2::StudioDomain::Game,true,1,false).empty());
        CHECK(!reader->recall("tailneedle",ai::v2::StudioDomain::Game,true,1,false).empty());
        connection.open(folder);
        runtime.learning()=connection.learning;
        request.prompt="sharedsignal tailneedle";
        body.clear();
        auto late=connection.answer(runtime,request,ai::StudioDomain::Game);
        CHECK(late.ok&&!late.used_remote&&body.find("exactpayload")!=std::string::npos);
        CHECK(body.find("UNVERIFIED")!=std::string::npos&&body.size()<8192);
        request.prompt="For Northlake, what is the sharedsignal?";
        body.clear();
        CHECK(connection.answer(runtime,request,ai::StudioDomain::Game).ok);
        CHECK(body.find("direct:large")==std::string::npos);
        request.prompt="Regarding Stream, what is the sharedsignal?";
        body.clear();
        CHECK(connection.answer(runtime,request,ai::StudioDomain::Game).ok);
        CHECK(body.find("direct:large")!=std::string::npos);
        CHECK(ai::local_llm_detail::excerpt_identifier("Site ABC-123.").compare("ABC-123")==0);
        CHECK(ai::local_llm_detail::excerpt_identifier("ABC-123 or DEF-456").empty());
        CHECK(ai::local_llm_detail::excerpt_identifier("ordinary sentence").empty());
        std::string unicode;
        for(int i=0;i<500;++i)unicode+="\xf0\x9f\x9a\x80";
        const auto dense=ai::local_llm_detail::reference_excerpt(
            "clock "+unicode+" Clocks and timing near centre "+unicode,"clock timing");
        CHECK(dense.size()<=768&&ai::local_llm_detail::valid_utf8(dense));
        const auto padded=std::string(500,'.')+"Willowarch code LEV-294"+std::string(500,'-');
        CHECK(ai::local_llm_detail::reference_excerpt(padded,"Willowarch")==" ... Willowarch code LEV-294 ... ");
        CHECK(dense.find("near centre")!=std::string::npos);
        CHECK(ai::local_llm_detail::reference_excerpt("small","missing")=="small");
        CHECK(ai::local_llm_detail::reference_excerpt("start "+unicode,"missing").find("start")==0);
        std::cout<<"PASS local model request contains late matching evidence within prompt budget\n";
        {
            native::Database db(folder/native::filename);
            db.exec("UPDATE objects SET packed=x'00' WHERE oid IN (SELECT oid FROM chunks WHERE part=2)");
        }
        CHECK(dd::export_file(*reader,"large",copy)==0&&dd::export_file(*reader,"large",copy)!=0);
        CHECK(reader->fallbacks>0);
        {
            native::Database db(folder/native::filename);
            db.exec("UPDATE recovery SET packed=x'00' WHERE oid IN (SELECT oid FROM chunks WHERE part=2)");
        }
        CHECK(dd::export_file(*reader,"large",dir/"partial")==6&&!fs::exists(dir/"partial"));
        std::ifstream result(copy,std::ios::binary);
        auto match=[&](const std::string& expected){
            std::string chunk(expected.size(),' ');
            return result.read(chunk.data(),static_cast<std::streamsize>(chunk.size()))&&chunk==expected;
        };
        CHECK(match(prefix+std::string(32750,'.')+"sharedsignal crossboundary \xf0\x9f\x9a\x80\\n"));
        for(int i=0;i<40;++i)CHECK(match(std::string(32767,'x')+"\xc3\xa9"));
        CHECK(match(suffix+"\n")&&result.peek()==EOF);
        file.close();
        std::ofstream(source,std::ios::app|std::ios::binary)<<"\n"<<prefix<<std::string(65536,'y')<<"\\ud800"<<suffix;
        std::ifstream invalid(source,std::ios::binary);
        CHECK(!dd::Review::stage(invalid)&&reader->count()==2);
        std::cout<<"PASS chunked record over 1 MiB, UTF-8, cross-block recall, restart and exact export\n";
    }
    const auto broken=dir/"broken";
    CHECK(fs::create_directory(broken));
    CHECK(backup.save_to_file(broken/"knowledge.mtbknowledge.bak"));
    std::ofstream(broken/"knowledge.mtbknowledge",std::ios::binary)<<"corrupt";
    std::istringstream single(row);
    auto staged=dd::Review::stage(single);
    CHECK(staged&&!dd::save_reviewed(broken,"game",*staged)&&!fs::exists(broken/native::filename));
    connection.open(broken);
    CHECK(connection.references==ai::startup::StoreStatus::Recovered&&connection.reference_count==2);
    CHECK(bytes()==original&&read(lessons)==history);
    std::cout<<"Direct data startup, recall and preservation passed\n";
}
