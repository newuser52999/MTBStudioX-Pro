#include "../Source/Core/image_tensor_prepare.hpp"
#include <cstdlib>
#include <cstring>
#ifdef MTB_TEST_INFERENCE_INPUT
#include "../Source/Core/image_tensor_inference_input.hpp"
#endif
#ifdef MTB_TEST_SHARED_UMA
#include "../Source/Core/mtb_uma_memory_manager.hpp"
#endif
#include <iostream>
#include <limits>

using namespace mtb;
using namespace mtb::images;

static unsigned checks = 0;
static void check(bool value) {
    ++checks;
    if (!value) { std::cerr << "failed check " << checks << '\n'; std::exit(1); }
}
static bool near(float a, float b) { return std::abs(a-b) < 1e-6f; }
static RgbaImage solid(unsigned w, unsigned h) {
    RgbaImage image{w,h,{}};
    for (unsigned i=0;i<w*h;++i) image.pixels.insert(image.pixels.end(), {255,64,0,0});
    return image;
}
int main() {
    constexpr std::uint64_t available = 512ULL*1024*1024;
    ImageTensorSpec spec;
    spec.side=5;
    spec.padding={0,128,255};
    ImageTensorGeometry g;
    std::vector<float> out;
    for (auto image : {solid(4,2), solid(2,4), solid(3,3), solid(1,8), solid(8,1)}) {
        check(prepare_image_tensor(image,spec,available,out,g)==ImageTensorStatus::Ready);
        check(out.size()==75);
        check(g.width<=5 && g.height<=5 && g.left+g.width<=5 && g.top+g.height<=5);
        check(g.left==(5-g.width)/2 && g.top==(5-g.height)/2);
        const auto source_index=static_cast<std::size_t>(g.top)*5+g.left;
        check(near(out[source_index],1.0f) && near(out[25+source_index],64.0f/255.0f) &&
              near(out[50+source_index],0.0f));
        for (unsigned y=0;y<5;++y) for(unsigned x=0;x<5;++x) {
            const bool inside=x>=g.left && x<g.left+g.width && y>=g.top && y<g.top+g.height;
            const auto idx=static_cast<std::size_t>(y)*5+x;
            if (!inside) check(near(out[idx],0.0f) && near(out[25+idx],128.0f/255.0f) && near(out[50+idx],1.0f));
        }
    }
    spec.side=2; spec.normalize=true; spec.mean={0.5f,0.25f,0.0f}; spec.stddev={0.5f,0.25f,0.5f};
    check(prepare_image_tensor(solid(2,2),spec,available,out,g)==ImageTensorStatus::Ready);
    check(near(out[0],1.0f) && near(out[4],(64.0f/255.0f-0.25f)/0.25f) && near(out[8],0.0f));
    // Distinct pixels, ensure the original channel/row order is not transposed.
    RgbaImage patterned{2,2,{255,0,0,255,0,255,0,255,0,0,255,255,32,64,128,255}};
    spec.normalize=false;
    check(prepare_image_tensor(patterned,spec,available,out,g)==ImageTensorStatus::Ready);
    check(near(out[0],1) && near(out[1],0) && near(out[5],1) && near(out[10],1));
    check(near(out[3],32.0f/255.0f) && near(out[7],64.0f/255.0f) && near(out[11],128.0f/255.0f));
    const auto saved=out;
    const auto old=g;
    auto reject=[&](const RgbaImage& img, const ImageTensorSpec& cfg, std::uint64_t bytes, ImageTensorStatus status) {
        check(prepare_image_tensor(img,cfg,bytes,out,g)==status);
        check(out==saved && g.width==old.width && g.height==old.height && g.left==old.left && g.top==old.top);
    };
    reject({0,1,{}},spec,available,ImageTensorStatus::InvalidInput);
    reject({16385,1,{}},spec,available,ImageTensorStatus::InvalidInput);
    reject({2,2,{1}},spec,available,ImageTensorStatus::InvalidInput);
    auto invalid=spec; invalid.side=0;
    reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    invalid=spec; invalid.side=16385;
    reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    invalid=spec; invalid.minimum_extent=0;
    reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    invalid=spec; invalid.minimum_extent=3;
    reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    invalid=spec; invalid.minimum_extent=2;
    reject(solid(1,8),invalid,available,ImageTensorStatus::InvalidSpec);
    invalid=spec; invalid.normalize=true; invalid.stddev[0]=0;
    reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    invalid.stddev[0]=-1;
    reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    invalid.stddev[0]=std::numeric_limits<float>::denorm_min();
    reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    invalid.stddev[0]=1; invalid.mean[0]=std::numeric_limits<float>::quiet_NaN();
    reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    invalid.mean[0]=0; invalid.stddev[0]=std::numeric_limits<float>::infinity();
    reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    reject(patterned,spec,0,ImageTensorStatus::BudgetExceeded);
    const auto threshold=256ULL*1024*1024+3*image_bytes(2,2)+4*image_bytes(2,2)+out.capacity()*sizeof(float);
    reject(patterned,spec,threshold-1,ImageTensorStatus::BudgetExceeded);
    check(prepare_image_tensor(patterned,spec,threshold,out,g)==ImageTensorStatus::Ready);
    invalid=spec; invalid.side=16384;
    reject(patterned,invalid,(std::numeric_limits<std::uint64_t>::max)(),ImageTensorStatus::BudgetExceeded);
    // Normalized padding is not silently treated as zero; odd padding remains deterministic.
    spec.side=3; spec.normalize=true; spec.padding={255,64,0};
    spec.mean={0.5f,0.25f,0.0f}; spec.stddev={0.5f,0.25f,0.5f};
    check(prepare_image_tensor(solid(2,1),spec,available,out,g)==ImageTensorStatus::Ready);
    check(g.width==3 && g.height==2 && g.top==0);
    check(near(out[8],1.0f) && near(out[17],(64.0f/255.0f-0.25f)/0.25f) && near(out[26],0.0f));
    spec.normalize=false;
    const RgbaImage gradient{2,1,{0,0,0,255,255,0,0,255}};
    check(prepare_image_tensor(gradient,spec,available,out,g)==ImageTensorStatus::Ready);
    check(near(out[0],0.0f) && near(out[1],128.0f/255.0f) && near(out[2],1.0f));
    // The byte path must be bit-identical to the float path, not a second algorithm.
    std::vector<std::uint8_t> raw{99, 88};
    ImageTensorGeometry byte_g;
    for (bool normalize : {false,true}) for (unsigned side : {1U,2U,3U,9U}) {
        spec.side=side; spec.normalize=normalize;
        for (const auto& image : {patterned,gradient,solid(1,7),solid(7,1)}) {
            check(prepare_image_tensor(image,spec,available,out,g)==ImageTensorStatus::Ready);
            check(prepare_image_tensor_bytes(image,spec,available,raw,byte_g)==ImageTensorStatus::Ready);
            check(raw.size()==out.size()*sizeof(float));
            check(std::memcmp(raw.data(),out.data(),raw.size())==0);
            check(g.width==byte_g.width && g.height==byte_g.height && g.left==byte_g.left && g.top==byte_g.top);
        }
    }
    spec.side=2; spec.normalize=false;
    const auto old_bytes=raw;
    const auto old_bytes_g=byte_g;
    auto byte_reject=[&](const RgbaImage& image, const ImageTensorSpec& cfg,
                         std::uint64_t bytes, ImageTensorStatus status) {
        check(prepare_image_tensor_bytes(image,cfg,bytes,raw,byte_g)==status);
        check(raw==old_bytes && byte_g.width==old_bytes_g.width && byte_g.height==old_bytes_g.height &&
            byte_g.left==old_bytes_g.left && byte_g.top==old_bytes_g.top);
    };
    const auto byte_threshold=256ULL*1024*1024+3*image_bytes(2,2)+4*image_bytes(2,2)+raw.capacity();
    byte_reject(patterned,spec,byte_threshold-1,ImageTensorStatus::BudgetExceeded);
    byte_reject({2,2,{1}},spec,available,ImageTensorStatus::InvalidInput);
    invalid=spec; invalid.normalize=true; invalid.stddev[1]=0;
    byte_reject(patterned,invalid,available,ImageTensorStatus::InvalidSpec);
    check(prepare_image_tensor_bytes(patterned,spec,byte_threshold,raw,byte_g)==ImageTensorStatus::Ready);
    // Alias-safe publication: the original RGBA is read completely before swap.
    auto alias=patterned;
    check(prepare_image_tensor_bytes(alias,spec,available,alias.pixels,byte_g)==ImageTensorStatus::Ready);
    check(alias.pixels==raw);
#ifdef MTB_TEST_INFERENCE_INPUT
    npu::Request request;
    request.concrete.key="fixture-only";
    request.concrete.input={"image",npu::Element::Float32,{1,3,2,2}};
    request.concrete.output={"result",npu::Element::Float32,{1}};
    request.preferred=npu::Device::Cpu;
    check(prepare_image_tensor_for_inference(patterned,spec,"fixture-only",request,
        available,raw,byte_g)==ImageTensorStatus::Ready);
    const auto input=raw;
    const auto input_g=byte_g;
    auto incompatible=[&](const npu::Request& req, std::string_view key, ImageTensorStatus status) {
        check(prepare_image_tensor_for_inference(patterned,spec,key,req,available,raw,byte_g)==status);
        check(raw==input && byte_g.width==input_g.width && byte_g.height==input_g.height &&
              byte_g.left==input_g.left && byte_g.top==input_g.top);
    };
    incompatible(request,"wrong-key",ImageTensorStatus::InvalidSpec);
    incompatible(request,"",ImageTensorStatus::InvalidSpec);
    auto bad=request; bad.concrete.input.shape={1,2,2,3};
    incompatible(bad,"fixture-only",ImageTensorStatus::InvalidSpec);
    bad=request; bad.concrete.input.shape={2,3,2,2};
    incompatible(bad,"fixture-only",ImageTensorStatus::InvalidSpec);
    bad=request; bad.concrete.input.shape={1,3,-1,2};
    incompatible(bad,"fixture-only",ImageTensorStatus::InvalidSpec);
    bad=request; bad.concrete.input.element=npu::Element::Int32;
    incompatible(bad,"fixture-only",ImageTensorStatus::InvalidSpec);
    bad=request; bad.concrete.input.name="";
    incompatible(bad,"fixture-only",ImageTensorStatus::InvalidSpec);
    bad=request; bad.concrete.output.shape={-1};
    incompatible(bad,"fixture-only",ImageTensorStatus::InvalidSpec);
    bad=request; bad.preferred=npu::Device::None;
    incompatible(bad,"fixture-only",ImageTensorStatus::InvalidSpec);
    bad=request; bad.max_tensor_bytes=input.size()+sizeof(float)-1;
    incompatible(bad,"fixture-only",ImageTensorStatus::BudgetExceeded);
    bad=request; bad.max_tensor_bytes=input.size()+sizeof(float);
    check(prepare_image_tensor_for_inference(patterned,spec,"fixture-only",bad,available,raw,byte_g)==ImageTensorStatus::Ready);
    bad=request; bad.concrete.input.shape={3,2,2};
    check(prepare_image_tensor_for_inference(patterned,spec,"fixture-only",bad,available,raw,byte_g)==ImageTensorStatus::Ready);
    check(raw==input);
    // Existing inference API with a deliberate test-double session; no physical device or model.
    npu::Session session;
    session.device=npu::Device::Cpu;
    session.availability=npu::Availability::Available;
    session.initialized=true;
    session.metadata=request.concrete;
    session.metadata.input.shape={1,3,-1,-1};
    unsigned calls=0;
    session.execute=[&](const npu::Model& model, const std::uint8_t* bytes, std::size_t count,
                         std::uint8_t* dest, std::size_t capacity)->npu::RunReport {
        ++calls;
        check(count==input.size() && std::memcmp(bytes,input.data(),count)==0);
        check(capacity==sizeof(float));
        float first=0.0f; std::memcpy(&first,bytes,sizeof(first));
        std::memcpy(dest,&first,sizeof(first));
        return {true,npu::Device::Cpu,true,model.output,sizeof(float)};
    };
    const npu::Sessions sessions{nullptr,nullptr,&session};
    std::vector<std::uint8_t> inference_out{7};
    auto result=npu::infer(request,sessions,raw,inference_out);
    check(result.status==npu::Status::Succeeded && result.executed_on==npu::Device::Cpu && calls==1);
    float result_value=0;
    check(inference_out.size()==sizeof(float));
    std::memcpy(&result_value,inference_out.data(),sizeof(float));
    check(near(result_value,1.0f));
    request.preferred=npu::Device::Npu;
    request.allow_cpu_fallback=true;
    result=npu::infer(request,sessions,raw,inference_out);
    check(result.status==npu::Status::Succeeded && result.executed_on==npu::Device::Cpu && calls==2);
    request.allow_cpu_fallback=false;
    const auto previous=inference_out;
    result=npu::infer(request,sessions,raw,inference_out);
    check(result.status==npu::Status::NoValidatedExecution && calls==2 && inference_out==previous);
#endif
    spec.side=3; spec.normalize=false;
#ifdef MTB_TEST_SHARED_UMA
    // Optional reconciled-branch test with the real ledger (not a second ledger).
    // A synthetic 32 GB host snapshot exercises admission only, not hardware.
    memory::MtbUmaMemoryManager ledger;
    memory::UmaManagerConfig config;
    check(static_cast<bool>(ledger.initialize(config)));
    const auto initial=ledger.available_budget_bytes();
    const auto reserve=initial-128ULL*1024*1024;
    check(static_cast<bool>(ledger.track_allocation(1,"fixture",memory::UmaDomain::CpuHost,
        memory::EvictionPriority::Normal,reserve)));
    const auto before=out;
    check(prepare_image_tensor(gradient,spec,ledger.available_budget_bytes(),out,g)==ImageTensorStatus::BudgetExceeded);
    check(out==before);
    const auto serial=ledger.allocation_serial(1);
    check(serial.has_value());
    check(static_cast<bool>(ledger.release_allocation(1,*serial)));
    check(ledger.available_budget_bytes()==initial);
    check(prepare_image_tensor(gradient,spec,ledger.available_budget_bytes(),out,g)==ImageTensorStatus::Ready);
#endif
    // All bounded geometry combinations: never exceed destination, deterministic centering.
    for (unsigned w=1;w<=40;++w) for(unsigned h=1;h<=40;++h) for(unsigned side=1;side<=17;++side) {
        spec.side=side;
        check(tensor_geometry(w,h,spec,g));
        check(g.width>=1 && g.height>=1 && g.width<=side && g.height<=side);
        check((g.width==side || g.height==side) && g.left==(side-g.width)/2 && g.top==(side-g.height)/2);
    }
    std::cout << "PASS " << checks << " checks\n";
}
