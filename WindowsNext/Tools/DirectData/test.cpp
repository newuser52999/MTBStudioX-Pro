#include "../../Source/Core/intelligence/direct_data.hpp"
#include <chrono>
namespace ai=mtb::ai;
namespace dd=ai::direct;
namespace fs=std::filesystem;
#define CHECK(expr) do { if(!(expr)){std::cerr<<"Failed at "<<__LINE__<<" "<<#expr<<"\n";return 1;} } while(false)
int main(){
    const auto dir=fs::temp_directory_path()/("mtb-direct-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{dir};
    const auto path=dir/"knowledge.mtbknowledge";
    const std::string row=R"({"schema":"mtb.knowledge.1","kind":"formula","id":"a","title":"Zephyr interpolation","source_ref":"fixture","summary":"Check timing","content":"TICK-185\n\u03c0\r\nend","evidence_ref":"example","tags":["simulation"]})";
    auto put=[&](const std::string& input,std::string reply="y",std::string domain="game"){
        std::istringstream in(reply);
        std::ostringstream preview;
        return dd::import_batch(dir,domain,input,in,preview);
    };
    auto bytes=[&](){std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});};
    CHECK(!put(row,"n")&&!fs::exists(path));
    CHECK(!put(row+"\n{}")&&!put(row+"\n"+row));
    CHECK(!put(row.substr(0,row.size()-1)+",\"verified\":true}"));
    CHECK(!put(row.substr(0,row.size()-1)+",\"id\":\"b\"}"));
    CHECK(!put(row,"y","invalid")&&!put(std::string(dd::max_bytes+1,'x')));
    CHECK(!fs::exists(path));
    dd::Store before;
    CHECK(before.upsert({"manual:keep","shared","Existing","Retained",{},"local",true,90,1}));
    CHECK(before.save_to_file(path));
    auto original=bytes();
    CHECK(put(row+"\r\n"));
    dd::Store backup;
    CHECK(backup.load_from_file(dir/"knowledge.mtbknowledge.bak")&&backup.size()==1);
    auto saved=bytes();
    CHECK(saved!=original&&!put(row)&&saved==bytes());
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
    CHECK(connection.reference_count==2&&connection.lessons==ai::startup::StoreStatus::Missing);
    dd::Entry keep;
    CHECK(connection.knowledge->copy_by_id("manual:keep",keep)&&keep.verified);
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
    CHECK(!fs::exists(dir/"learning.mtblearn"));
    namespace native=ai::native_data;
    const auto index=dir/"mtb-native-v1.sqlite";
    CHECK(fs::is_regular_file(index));
    {
        dd::ImportLock held(dir/".mtb-native-writer");
        CHECK(held.held()&&!dd::ImportLock(dir/".mtb-native-writer").held());
    }
    CHECK(dd::ImportLock(dir/".mtb-native-writer").held());
    {
        native::Engine engine(dir,*connection.knowledge);
        CHECK(engine.indexed()&&engine.writes==0);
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
        CHECK(q.next()&&q.number(0)==1); // same content in two studio scopes
    }
    {
        native::Database transaction(index);
        transaction.exec("BEGIN IMMEDIATE");
        transaction.exec("DELETE FROM refs");
        // Deliberately close without COMMIT.
    }
    {
        native::Engine reopened(dir,*connection.knowledge);
        CHECK(reopened.indexed()&&reopened.writes==0&&reopened.get("b",out));
    }
    {
        native::Database db(index);
        db.exec("UPDATE objects SET packed=x'4C0000'");
        native::Engine damaged(dir,*connection.knowledge);
        CHECK(damaged.get("a",out)&&out==expected.json()&&damaged.fallbacks==1);
    }
    CHECK(fs::remove(index));
    {
        native::Engine rebuilt(dir,*connection.knowledge);
        CHECK(rebuilt.indexed()&&rebuilt.writes==2&&rebuilt.get("a",out));
    }
    dd::Record third=expected;
    third.fields["id"]="c";
    third.fields["title"]="Topaz";
    third.fields["content"]=std::string(5000,'r');
    CHECK(connection.knowledge->upsert(third.entry("game")));
    {
        native::Engine delta(dir,*connection.knowledge);
        CHECK(delta.indexed()&&delta.writes==1&&delta.get("c",out)&&out==third.json());
        CHECK(delta.search("Topaz","game")==std::vector<std::string>{"c"});
    }
    {
        native::Engine restored(dir,backup);
        CHECK(restored.indexed()&&restored.search("Topaz").empty()&&!restored.get("c",out));
    }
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
    std::ofstream(path,std::ios::binary)<<"corrupt";
    CHECK(!put(row)&&bytes()=="corrupt");
    connection.open(dir);
    CHECK(connection.references==ai::startup::StoreStatus::Recovered&&connection.reference_count==2);
    std::cout<<"Direct data startup, recall and preservation passed\n";
}
