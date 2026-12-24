#include "mtbx/hi/local_inference_runtime.hpp"
#include <cstdio>
#include <string>
using namespace mtbx::hi::patch05;
namespace {
int checks=0; int failures=0;
void check(bool ok,const char* expr,int line) { ++checks; if(!ok){++failures;std::fprintf(stderr,"FAIL %d: %s\n",line,expr);} }
class MockTransport final : public ILocalInferenceTransport {
public:
    int health_calls{0}; int list_calls{0}; int infer_calls{0};
    RuntimeStatus health(std::string_view, std::chrono::milliseconds) noexcept override {
        ++health_calls; return RuntimeStatus::Ok;
    }
    RuntimeResult list_models(std::string_view, std::chrono::milliseconds, std::size_t) noexcept override {
        ++list_calls; return {RuntimeStatus::Ok, {{"tiny-local","decoder",1024u}}};
    }
    InferenceResponse infer(std::string_view, const InferenceRequest&,
        std::chrono::milliseconds, std::size_t, const volatile bool*) noexcept override {
        ++infer_calls; return {RuntimeStatus::Ok,"local result",4u,3u};
    }
};
}
#define CHECK(x) check((x),#x,__LINE__)
int main() {
    MockTransport transport; LocalInferenceRuntime runtime(transport);
    RuntimeConfig cfg{};
    CHECK(runtime.validate_config(cfg)==RuntimeStatus::Disabled);
    cfg.enabled=true;
    CHECK(runtime.validate_config(cfg)==RuntimeStatus::PermissionDenied);
    cfg.task_approved=true;
    CHECK(runtime.validate_config(cfg)==RuntimeStatus::Ok);
    CHECK(LocalInferenceRuntime::is_loopback_endpoint(cfg.base_url));
    cfg.base_url="https://remote.example";
    CHECK(runtime.validate_config(cfg)==RuntimeStatus::InvalidEndpoint);
    CHECK(transport.list_calls==0);
    cfg.base_url="http://127.0.0.1:52625";
    const RuntimeResult models=runtime.discover_models(cfg);
    CHECK(models.ok() && models.models.size()==1u && transport.list_calls==1);
    InferenceRequest req{}; req.model_id="tiny-local"; req.prompt="Describe a scene.";
    const InferenceResponse ok=runtime.run(cfg,req,models.models);
    CHECK(ok.status==RuntimeStatus::Ok && ok.text=="local result" && transport.infer_calls==1);
    req.model_id="not-installed";
    CHECK(runtime.run(cfg,req,models.models).status==RuntimeStatus::ModelNotFound);
    req.model_id="tiny-local"; req.prompt.clear();
    CHECK(runtime.run(cfg,req,models.models).status==RuntimeStatus::InvalidRequest);
    req.prompt="hello";
    volatile bool cancelled=true;
    CHECK(runtime.run(cfg,req,models.models,&cancelled).status==RuntimeStatus::Cancelled);
    CHECK(transport.infer_calls==1);
    cfg.task_approved=false;
    CHECK(runtime.discover_models(cfg).status==RuntimeStatus::PermissionDenied);
    CHECK(transport.list_calls==1);
    std::printf("local_inference_runtime_tests: %d/%d passed (%d failed)\n",checks-failures,checks,failures);
    return failures==0?0:1;
}
