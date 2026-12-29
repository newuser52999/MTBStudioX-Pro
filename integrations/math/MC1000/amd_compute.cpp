#include "amd_compute.hpp"
#include "amd_kernels.hpp"
#include "../../../WindowsNext/Source/Core/cpu_upscale.hpp"
#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>
#include <cstring>
#include <mutex>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#if defined(MTB_MSVC_CXX26_PREVIEW)
static_assert(_MSVC_LANG > 202302L, "MSVC preview mode was overridden after configuration");
#endif

namespace mtb::math::mc1000 {
namespace {
// Resolve only the system loader. A missing ICD must not prevent app startup.
struct Loader {
#ifdef _WIN32
    HMODULE module = LoadLibraryExW(L"OpenCL.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto symbol(const char* name) const { return GetProcAddress(module,name); }
    ~Loader() { if (module) FreeLibrary(module); }
#else
    void* module = dlopen("libOpenCL.so.1",RTLD_NOW | RTLD_LOCAL);
    void* symbol(const char* name) const { return dlsym(module,name); }
    ~Loader() { if (module) dlclose(module); }
#endif
    template<class T> bool bind(T& fn, const char* name) {
        const auto p = symbol(name);
        static_assert(sizeof(fn)==sizeof(p));
        std::memcpy(&fn,&p,sizeof(fn));
        return fn != nullptr;
    }
};
#define MTB_CL_FUNCTIONS(X) \
    X(GetPlatformIDs) X(GetDeviceIDs) X(GetDeviceInfo) X(CreateContext) \
    X(CreateCommandQueue) X(CreateProgramWithSource) X(BuildProgram) \
    X(CreateKernel) X(CreateBuffer) X(SetKernelArg) X(EnqueueNDRangeKernel) \
    X(EnqueueWriteBuffer) X(EnqueueReadBuffer) X(ReleaseMemObject) \
    X(ReleaseKernel) X(ReleaseCommandQueue) X(ReleaseContext) X(ReleaseProgram)
struct Api : Loader {
#define FIELD(name) decltype(&cl##name) name = nullptr;
    MTB_CL_FUNCTIONS(FIELD)
#undef FIELD
    bool open() {
        if (!module) return false;
#define BIND(name) if (!bind(name,"cl" #name)) return false;
        MTB_CL_FUNCTIONS(BIND)
#undef BIND
        return true;
    }
};
#undef MTB_CL_FUNCTIONS

constexpr std::size_t max_batch = 65536;
static_assert(sizeof(Vec3)==3*sizeof(double) && sizeof(Projection)==5*sizeof(double));
static_assert(int(Status::Ok)==0 && int(Status::InvalidInput)==1 &&
              int(Status::Degenerate)==2 && int(Status::Overflow)==3);
}

struct Compute::Impl {
    Api api;
    cl_device_id device = nullptr;
    cl_context context = nullptr;
    cl_command_queue queue = nullptr;
    cl_kernel image = nullptr, vectors = nullptr;
    cl_mem in = nullptr, out = nullptr;
    cl_ulong allocation = 0, memory = 0;
    std::size_t input_capacity = 0, output_capacity = 0;
    std::string label = "No AMD OpenCL GPU available";
    bool software = false;
    std::mutex lock;

    ~Impl() {
        if (in) api.ReleaseMemObject(in);
        if (out) api.ReleaseMemObject(out);
        if (vectors) api.ReleaseKernel(vectors);
        if (image) api.ReleaseKernel(image);
        if (queue) api.ReleaseCommandQueue(queue);
        if (context) api.ReleaseContext(context);
    }

    template<class T> bool query(cl_device_id id, cl_device_info key, T& value) {
        return api.GetDeviceInfo(id,key,sizeof(value),&value,nullptr)==CL_SUCCESS;
    }
    bool select() {
        cl_platform_id platforms[32]{};
        cl_uint count = 0;
        if (api.GetPlatformIDs(32,platforms,&count)!=CL_SUCCESS) return false;
        for (cl_uint p=0;p<count && p<32;++p) {
            cl_device_id devices[32]{};
            cl_uint n=0;
            const auto kind = software ? CL_DEVICE_TYPE_CPU : CL_DEVICE_TYPE_GPU;
            if (api.GetDeviceIDs(platforms[p],kind,32,devices,&n)!=CL_SUCCESS) continue;
            for (cl_uint j=0;j<n && j<32;++j) {
                cl_uint vendor=0;
                cl_bool available=0,compiler=0;
                auto d=devices[j];
                if (!query(d,CL_DEVICE_VENDOR_ID,vendor) || (!software && vendor!=0x1002) ||
                    !query(d,CL_DEVICE_AVAILABLE,available) || !available ||
                    !query(d,CL_DEVICE_COMPILER_AVAILABLE,compiler) || !compiler ||
                    !query(d,CL_DEVICE_MAX_MEM_ALLOC_SIZE,allocation) ||
                    !query(d,CL_DEVICE_GLOBAL_MEM_SIZE,memory)) continue;
                device=d;
                char name[256]{};
                query(d,CL_DEVICE_NAME,name);
                name[255]=0;
                label = std::string(software ? "Software OpenCL test: " : "AMD OpenCL GPU: ")+name;
                return true;
            }
        }
        return false;
    }

    cl_kernel compile(const char* source,const char* entry) {
        auto program=api.CreateProgramWithSource(context,1,&source,nullptr,nullptr);
        if (!program) return nullptr;
        cl_kernel k=nullptr;
        if (api.BuildProgram(program,1,&device,"-cl-std=CL1.2",nullptr,nullptr)==CL_SUCCESS)
            k=api.CreateKernel(program,entry,nullptr);
        api.ReleaseProgram(program);
        return k;
    }

    bool reserve(cl_mem& buffer,std::size_t& capacity,std::size_t bytes,cl_mem_flags flags) {
        if (capacity>=bytes) return true;
        if (buffer) api.ReleaseMemObject(buffer);
        buffer=api.CreateBuffer(context,flags,bytes,nullptr,nullptr);
        capacity=buffer ? bytes : 0;
        return buffer!=nullptr;
    }

    template<class... Args>
    bool run(cl_kernel kernel,const void* data,std::size_t bytes,void* result,std::size_t size,
             std::size_t width,std::size_t height,Args... args) {
        if (!kernel || !bytes || !size || bytes>allocation || size>allocation ||
            bytes+size>memory/2) return false;
        if (!reserve(in,input_capacity,bytes,CL_MEM_READ_ONLY) ||
            !reserve(out,output_capacity,size,CL_MEM_WRITE_ONLY)) return false;
        cl_uint index=0;
        auto arg=[&](const auto& value) {
            return api.SetKernelArg(kernel,index++,sizeof(value),&value)==CL_SUCCESS;
        };
        if (!arg(in) || !arg(out) || !(arg(args) && ...)) return false;
        const std::size_t dims[]={width,height};
        return api.EnqueueWriteBuffer(queue,in,CL_TRUE,0,bytes,data,0,nullptr,nullptr)==CL_SUCCESS &&
            api.EnqueueNDRangeKernel(queue,kernel,height?2:1,nullptr,dims,nullptr,0,nullptr,nullptr)==CL_SUCCESS &&
            api.EnqueueReadBuffer(queue,out,CL_TRUE,0,size,result,0,nullptr,nullptr)==CL_SUCCESS;
    }

    void start(bool test) {
        software=test;
        if (!api.open()) { label="OpenCL runtime missing"; return; }
        if (!select()) return;
        context=api.CreateContext(nullptr,1,&device,nullptr,nullptr,nullptr);
        if (!context) { label+=" (context failed)"; return; }
        queue=api.CreateCommandQueue(context,device,0,nullptr);
        if (!queue) { label+=" (queue failed)"; return; }
        image=compile(image_source,"resize_rgba");
        if (image && !check_image()) {
            api.ReleaseKernel(image);
            image=nullptr;
        }
        if (!image) label+=" (image kernel failed)";
        cl_device_fp_config caps=0;
        constexpr cl_device_fp_config required=CL_FP_DENORM|CL_FP_INF_NAN|CL_FP_FMA|CL_FP_ROUND_TO_NEAREST;
        if (query(device,CL_DEVICE_DOUBLE_FP_CONFIG,caps) && (caps & required)==required)
            vectors=compile(vector_source,"project_normals");
        if (vectors && !check_vectors()) {
            api.ReleaseKernel(vectors);
            vectors=nullptr;
        }
        if (!vectors) label+=" (FP64 unavailable or failed validation)";
    }

    bool check_image() {
        Pixels src={0,20,90,255,255,0,255,0,5,10,255,127,239,255,2,84};
        Pixels ref,got(7*5*4);
        if (!upscale::resize_rgba(src,2,2,7,5,ref) ||
            !run(image,src.data(),src.size(),got.data(),got.size(),7,5,2u,2u,7u,5u)) return false;
        for (std::size_t i=0;i<got.size();++i)
            if (std::abs(int(ref[i])-int(got[i]))>1) return false;
        return true;
    }
    bool check_vectors() {
        // Reject drivers that reassociate away the HM correction. Image
        // compute stays independent of the FP64 projection check.
        const Vec3 diagonal{1,1,1};
        Projection projected{};
        const double large=std::ldexp(1.0,60);
        if (!run(vectors,&diagonal,sizeof(diagonal),&projected,sizeof(projected),1,0,large,1.0,-large)
            || projected.status!=0.0 || !(std::abs(projected.value-1.0/std::sqrt(3.0))<=1e-12))
            return false;
        const double big=(std::numeric_limits<double>::max)();
        const double tiny=std::numeric_limits<double>::denorm_min();
        const Vec3 src[]={{3,4,12},{0,0,0},{big,0,0},{big,big,0},{NAN,1,0},
                          {1e-300,1e-300,0},{tiny,-tiny,0}};
        const Vec3 axis={0.25,-0.5,0.75};
        constexpr std::size_t n=sizeof(src)/sizeof(Vec3);
        Projection got[n]{};
        if (!run(vectors,src,sizeof(src),got,sizeof(got),n,0,axis.x,axis.y,axis.z)) return false;
        for (std::size_t i=0;i<n;++i) {
            const auto ref=reference_projection(src[i],axis);
            const auto& g=got[i];
            if (!(g.status==ref.status && std::abs(g.value-ref.value)<=1e-12 &&
                std::abs(g.normal.x-ref.normal.x)<=1e-12 && std::abs(g.normal.y-ref.normal.y)<=1e-12 &&
                std::abs(g.normal.z-ref.normal.z)<=1e-12)) return false;
        }
        return true;
    }
};

Compute::Compute():impl_(std::make_unique<Impl>()) { impl_->start(false); }
#ifdef MTB_OPENCL_TESTING
Compute::Compute(bool test):impl_(std::make_unique<Impl>()) { impl_->start(test); }
#endif
Compute::~Compute()=default;
bool Compute::images_ready() const noexcept { return impl_->image!=nullptr; }
bool Compute::vectors_ready() const noexcept { return impl_->vectors!=nullptr; }
std::string Compute::description() const { return impl_->label; }

bool Compute::resize(const Pixels& src,unsigned w,unsigned h,unsigned dw,unsigned dh,Pixels& dst) {
    if (!images_ready() || !w || !h || !dw || !dh ||
        w>16384 || h>16384 || dw>16384 || dh>16384 ||
        src.size()!=std::size_t(w)*h*4) return false;
    try {
        const std::size_t size=std::size_t(dw)*dh*4;
        if (size>impl_->allocation || src.size()>impl_->allocation || size+src.size()>impl_->memory/2)
            return false;
        Pixels tmp(size);
        std::lock_guard<std::mutex> guard(impl_->lock);
        if (!impl_->run(impl_->image,src.data(),src.size(),tmp.data(),size,dw,dh,w,h,dw,dh)) return false;
        dst.swap(tmp);
        return true;
    } catch (...) { return false; }
}

Route Compute::project(const std::vector<Vec3>& src,Vec3 axis,std::vector<Projection>& dst) {
    try {
        std::vector<Projection> tmp(src.size());
        bool accelerated=vectors_ready() && src.size()>=4096;
        if (accelerated) {
            std::lock_guard<std::mutex> guard(impl_->lock);
            for (std::size_t offset=0;offset<src.size();) {
                const auto n=(std::min)(max_batch,src.size()-offset);
                if (!impl_->run(impl_->vectors,src.data()+offset,n*sizeof(Vec3),tmp.data()+offset,
                                n*sizeof(Projection),n,0,axis.x,axis.y,axis.z)) {
                    accelerated=false;
                    break;
                }
                offset+=n;
            }
        }
        if (!accelerated)
            for (std::size_t i=0;i<src.size();++i) tmp[i]=reference_projection(src[i],axis);
        dst.swap(tmp);
        return accelerated ? (impl_->software ? Route::SoftwareTest : Route::Amd) : Route::Cpu;
    } catch (...) { return Route::Failed; }
}
} // namespace mtb::math::mc1000
