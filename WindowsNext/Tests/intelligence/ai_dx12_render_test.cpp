// Native Windows, offscreen Direct3D 12 with Microsoft's WARP adapter.
// Run the editor's actual upload, vertex, pixel, blending and draw commands.
// This translation unit alone can decline a working set before allocation.
// It cannot affect the editor or turn a software device into physical hardware.
#include <windows.h>
namespace {
enum class TestPoint { Off, Resources, Timing, TimingMap, VertexMap, SpriteUpload, FenceWait, StudyQueue, QueueSignal, FramePresent, FrameLatency };
TestPoint target_point=TestPoint::Off;
HRESULT test_status=S_OK;
unsigned stop_at=0,visits=0;
void inject(TestPoint point,HRESULT status,unsigned nth=1){
    target_point=point;
    test_status=status;
    visits=0;
    stop_at=nth;
}
HRESULT diagnostic_result(TestPoint point){
    return point==target_point&&++visits==stop_at?test_status:S_OK;
}
unsigned allocation_number=0,decline_at=0;
bool accept_allocation(){
    if(!decline_at)return true;
    return ++allocation_number!=decline_at;
}
}
#define MTB_DX12_TEST_STATUS(point) diagnostic_result(TestPoint::point)
#define MTB_DX12_TEST_ALLOCATION(w,h,dw,dh) accept_allocation()
#include "../../Source/Core/dx12_image_preview.hpp"
#include "../../Source/Core/preview_timer.hpp"
#include "../../Source/Core/dx12_character_preview.hpp"
#include "../../Source/Core/intelligence/render_validation.hpp"
#include "../../Source/Core/dx12_verified_filters.hpp"
#include "../../Source/Core/dx12_live_sprites.hpp"
#include "../../Source/Core/hybrid_engine.hpp"
#include <iostream>
#include <fstream>
#include <stdexcept>
using Microsoft::WRL::ComPtr;
namespace lab=mtb::ai::v2::resize_lab;
#define REQUIRE(expr) do{if(!(expr))throw std::runtime_error(#expr);}while(false)
constexpr UINT width=20,height=16;

template<class Record>
static lab::Bytes draw_target(mtb::Dx12Device& device,Record record){
    auto* d=device.device();
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    REQUIRE(SUCCEEDED(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator))));
    REQUIRE(SUCCEEDED(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list))));
    ComPtr<ID3D12Resource> target,readback;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type=D3D12_HEAP_TYPE_DEFAULT;
    heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width=width;
    desc.Height=height;
    desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    REQUIRE(SUCCEEDED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&target))));
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 total=0;
    d->GetCopyableFootprints(&desc,0,1,0,&footprint,nullptr,nullptr,&total);
    desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=total;
    desc.Height=1;
    desc.Flags=D3D12_RESOURCE_FLAG_NONE;
    desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    desc.Format=DXGI_FORMAT_UNKNOWN;
    heap.Type=D3D12_HEAP_TYPE_READBACK;
    REQUIRE(SUCCEEDED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&readback))));
    D3D12_DESCRIPTOR_HEAP_DESC views{};
    views.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    views.NumDescriptors=1;
    ComPtr<ID3D12DescriptorHeap> rtv;
    REQUIRE(SUCCEEDED(d->CreateDescriptorHeap(&views,IID_PPV_ARGS(&rtv))));
    auto handle=rtv->GetCPUDescriptorHandleForHeapStart();
    d->CreateRenderTargetView(target.Get(),nullptr,handle);
    const float clear[]={0,0,0,1};
    list->ClearRenderTargetView(handle,clear,0,nullptr);
    list->OMSetRenderTargets(1,&handle,FALSE,nullptr);
    D3D12_VIEWPORT viewport{0,0,float(width),float(height),0,1};
    D3D12_RECT bounds{0,0,LONG(width),LONG(height)};
    list->RSSetViewports(1,&viewport);
    list->RSSetScissorRects(1,&bounds);
    REQUIRE(record(list.Get()));
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Transition={target.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                        D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE};
    list->ResourceBarrier(1,&barrier);
    D3D12_TEXTURE_COPY_LOCATION src{},dst{};
    src.pResource=target.Get();
    src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.pResource=readback.Get();
    dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint=footprint;
    list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    REQUIRE(SUCCEEDED(list->Close()));
    mtb::Dx12Fence fence;
    REQUIRE(fence.start(device));
    ID3D12CommandList* lists[]={list.Get()};
    device.queue()->ExecuteCommandLists(1,lists);
    REQUIRE(fence.wait_idle(device));
    lab::Bytes result(width*height*4);
    void* mapped=nullptr;
    REQUIRE(SUCCEEDED(readback->Map(0,nullptr,&mapped)));
    for(UINT y=0;y<height;++y)
        std::memcpy(&result[y*width*4],static_cast<const BYTE*>(mapped)+
                    footprint.Offset+y*footprint.Footprint.RowPitch,width*4);
    D3D12_RANGE written{0,0};
    readback->Unmap(0,&written);
    return result;
}

static lab::Bytes draw(mtb::Dx12Device& device,const mtb::RgbaImage& input,mtb::upscale::RenderPlan plan,
                       std::shared_ptr<const mtb::GpuFilters> filters={}){
    mtb::sprites::ImagePreview preview;
    REQUIRE(preview.prepare(device,input,width,height,plan,filters));
    REQUIRE(preview.uses_compute()==bool(filters));
    return draw_target(device,[&](auto* list){return preview.record(device,list,input);});
}

// Drive the same vertex path as CharacterPreview. Compare every resulting
// pixel with a simple independent rectangle oracle on the actual DX12 queue.
static void verify_animation(mtb::Dx12Device& device,bool simulate_pressure=false,bool reserve=false){
    using namespace mtb::sprites;
    Dx12SpriteCache cache;
    Dx12SpritePipeline pipe;
    LiveSprites live;
    REQUIRE(cache.start(device.device(),2));
    REQUIRE(pipe.start(device.device(),DXGI_FORMAT_R8G8B8A8_UNORM));
    live.configure(true,!simulate_pressure);
    constexpr unsigned frames=256;
    std::uint64_t revision=0;
    for(unsigned i=0;i<frames;++i){
        // Enter pressure in the middle of a measurement pair, then recover.
        live.conserve(simulate_pressure&&i>=8&&i<168);
        const unsigned x=i%13;
        const unsigned y=(i/13)%11;
        const unsigned id=1+(i/3)%2;
        RenderSprite sprite{{1,{double(x),double(y),8,6},{0,0,1,1,1,0}},id,0,0,1,1};
        VertexBatch batch;
        REQUIRE(prepare_batch(build_quads({sprite},width,height),batch));
        REQUIRE(live.prepare_after_fence(device.device(),batch,revision));
        REQUIRE(!live.held()&&!live.failed());
        const auto prior_reuses=live.reuses();
        const auto pixels=draw_target(device,[&](auto* list){
            if(!i){
                if(!cache.add(device.device(),list,1,{1,1,{255,0,0,255}})||
                   !cache.add(device.device(),list,2,{1,1,{0,255,0,255}}))return false;
            }
            return record_sprites(list,pipe,live.buffer(),batch,cache.textures(),cache.slots());
        });
        if(!i)cache.release_staging_after_fence();
        auto duplicate=batch;
        live.presented(std::move(batch),++revision);
        if(simulate_pressure&&i>=8&&i<168){
            REQUIRE(live.reuses()==prior_reuses+1);
            REQUIRE(!live.tuner().rounds());
        }
        REQUIRE(live.prepare_after_fence(device.device(),duplicate,revision));
        REQUIRE(live.held());
        for(unsigned row=0;row<height;++row)for(unsigned col=0;col<width;++col){
            const bool inside=col>=x&&col<x+8&&row>=y&&row<y+6;
            const auto* p=pixels.data()+4*(row*width+col);
            REQUIRE(p[0]==(inside&&id==1?255:0)&&p[1]==(inside&&id==2?255:0)&&p[2]==0&&p[3]==255);
        }
    }
    REQUIRE(live.reuses()>0&&live.reuses()<frames&&live.uploads()==frames&&live.holds()==frames);
    REQUIRE(live.tuner().rounds()>=1);
    if(simulate_pressure){
        std::cout<<"PASS simulated UMA pressure, 160 consecutive rewrites, 81920 pixels, comparisons resumed"<<std::endl;
        return;
    }
    const auto reused=live.reuses(),held=live.holds(),rounds=live.tuner().rounds(),switches=live.tuner().switches();
    // Refuse a fresh upload with a reusable, fence-complete resource.
    // The previous frame was a small moving rectangle. All 320 pixels must
    // change to the current full-screen sprite without a new vertex buffer.
    using Fault=mtb::gpu_lab::Fault;
    live.configure(true,false);
    VertexBatch rescue;
    RenderSprite red{{1,{0,0,width,height},{0,0,1,1,1,0}},1,0,0,1,1};
    REQUIRE(prepare_batch(build_quads({red},width,height),rescue));
    const auto previous=live.buffer().resource.Get();
    auto decline=[](ID3D12Device*,const VertexBatch&,Dx12SpriteBuffer&,Fault* fault){
        *fault=Fault::Allocation;return false;
    };
    REQUIRE(live.prepare_after_fence(device.device(),rescue,revision,write_vertices_after_fence,decline));
    REQUIRE(!live.failed()&&live.pressure()&&!live.held()&&live.rescued()==1);
    REQUIRE(live.buffer().resource.Get()==previous);
    const auto rescued=draw_target(device,[&](auto* list){
        return record_sprites(list,pipe,live.buffer(),rescue,cache.textures(),cache.slots());
    });
    for(std::size_t i=0;i<rescued.size();i+=4)
        REQUIRE(rescued[i]==255&&!rescued[i+1]&&!rescued[i+2]&&rescued[i+3]==255);
    auto duplicate=rescue;
    live.presented(std::move(rescue),++revision);
    REQUIRE(live.reuses()==1&&!live.tuner().rounds());
    REQUIRE(live.prepare_after_fence(device.device(),duplicate,revision));
    REQUIRE(live.held()&&!live.pressure());
    // Force a real redraw for every texture change and damage event. Neither
    // allocation nor Map is permitted while the vertex bytes are identical.
    auto refuse_map=[](const VertexBatch&,Dx12SpriteBuffer&,Fault*){return false;};
    for(unsigned i=0;i<128;++i){
        live.conserve(i>=32&&i<96);
        auto current=duplicate;
        const bool green=(i/2)%2==0;
        current.ranges.front().texture_id=green?2:1;
        // Even passes switch texture. Odd passes invalidate the same draw.
        REQUIRE(live.prepare_after_fence(device.device(),current,i%2?0:revision,refuse_map,decline));
        REQUIRE(!live.held()&&!live.failed()&&!live.pressure()&&live.buffer().resource.Get()==previous);
        auto pixels=draw_target(device,[&](auto* list){
            return record_sprites(list,pipe,live.buffer(),current,cache.textures(),cache.slots());
        });
        REQUIRE(pixels.size()==width*height*4);
        for(std::size_t j=0;j<pixels.size();j+=4)
            REQUIRE(pixels[j]==(green?0:255)&&pixels[j+1]==(green?255:0)&&pixels[j+2]==0&&pixels[j+3]==255);
        live.presented(std::move(current),++revision);
    }
    REQUIRE(live.redraws_without_upload()==128&&live.uploads()==1&&live.reuses()==1&&!live.tuner().rounds());
    // A changed batch that never reached Present invalidates the old association.
    auto abandoned=duplicate;
    abandoned.vertices.front().x+=0.5f;
    live.conserve(true);
    REQUIRE(live.prepare_after_fence(device.device(),abandoned,revision));
    REQUIRE(!live.prepare_after_fence(device.device(),duplicate,revision,refuse_map,decline));
    REQUIRE(!live.held()&&live.redraws_without_upload()==128);
    std::cout<<"PASS 128 redraws without upload, 40960 pixels, texture changes, damage and abandoned geometry"<<std::endl;
    LiveSprites empty;
    empty.configure(true,false);
    REQUIRE(!empty.prepare_after_fence(device.device(),duplicate,revision,write_vertices_after_fence,decline));
    REQUIRE(empty.pressure()&&!empty.failed()&&!empty.rescued());
    std::cout<<"PASS simulated fresh upload allocation failure, same-buffer recovery, 320 pixels"<<std::endl;
    // Simulate a failed Map on a reusable buffer before command recording.
    // The retry must render the current frame, not leave the old sprite up.
    live.configure(true,true);
    VertexBatch recovery;
    RenderSprite full{{1,{0,0,width,height},{0,0,1,1,1,0}},2,0,0,1,1};
    REQUIRE(prepare_batch(build_quads({full},width,height),recovery));
    REQUIRE(live.prepare_after_fence(device.device(),recovery,revision,
        [](const VertexBatch&,Dx12SpriteBuffer&,mtb::gpu_lab::Fault*){return false;}));
    REQUIRE(live.failed()&&!live.held());
    const auto fallback=draw_target(device,[&](auto* list){
        return record_sprites(list,pipe,live.buffer(),recovery,cache.textures(),cache.slots());
    });
    for(std::size_t i=0;i<fallback.size();i+=4)
        REQUIRE(!fallback[i]&&fallback[i+1]==255&&!fallback[i+2]&&fallback[i+3]==255);
    std::cout<<"PASS simulated vertex map failure, same-frame fallback, 320 pixels"<<std::endl;
    // An excluded stream and a batch above the verified bound must use
    // fresh memory, without losing evidence of a transient allocation fault.
    REQUIRE(!live.prepare_after_fence(device.device(),duplicate,revision,write_vertices_after_fence,decline));
    REQUIRE(live.pressure()&&live.failed()&&!live.held());
    LiveSprites changing;
    changing.configure(true,true,reserve);
    VertexBatch oversized;
    REQUIRE(prepare_batch(build_quads(std::vector<RenderSprite>(65,red),width,height),oversized));
    REQUIRE(!changing.prepare_after_fence(device.device(),oversized,revision,write_vertices_after_fence,decline));
    REQUIRE(changing.pressure()&&!changing.failed()&&!changing.held());
    REQUIRE(changing.prepare_after_fence(device.device(),oversized,revision));
    REQUIRE(!changing.pressure()&&changing.buffer().capacity==65*6*sizeof(Vertex));
    std::cout<<"PASS simulated allocation failures on excluded stream and oversized batch"<<std::endl;
    // Keep changing the geometry on a fence-complete upload buffer. Refuse
    // a second Map so the usual fallback cannot hide a mapping regression.
    LiveSprites mapped;
    mapped.configure(true,true);
    mapped.conserve(true);
    REQUIRE(mapped.prepare_after_fence(device.device(),duplicate,revision));
    REQUIRE(!mapped.buffer().mapped());
    const auto* retained=mapped.buffer().resource.Get();
    inject(TestPoint::VertexMap,E_FAIL,2);
    for(unsigned i=0;i<128;++i){
        const unsigned x=i%13;
        RenderSprite moving{{1,{double(x),0,8,height},{0,0,1,1,1,0}},2,0,0,1,1};
        VertexBatch current;
        REQUIRE(prepare_batch(build_quads({moving},width,height),current));
        REQUIRE(mapped.prepare_after_fence(device.device(),current,revision,write_vertices_after_fence,decline));
        REQUIRE(visits==1&&mapped.buffer().mapped()&&retained==mapped.buffer().resource.Get());
        REQUIRE(!mapped.held()&&!mapped.failed()&&!mapped.pressure());
        const auto pixels=draw_target(device,[&](auto* list){
            return record_sprites(list,pipe,mapped.buffer(),current,cache.textures(),cache.slots());
        });
        for(unsigned j=0;j<width*height;++j){
            const bool inside=j%width>=x&&j%width<x+8;
            const auto* pixel=pixels.data()+j*4;
            REQUIRE(!pixel[0]&&pixel[1]==(inside?255:0)&&!pixel[2]&&pixel[3]==255);
        }
        mapped.presented(std::move(current),++revision);
        if(i==63){
            LiveSprites moved=std::move(mapped);
            REQUIRE(!mapped.buffer().resource&&!mapped.buffer().mapped());
            mapped=std::move(moved);
        }
    }
    REQUIRE(mapped.reuses()==128&&!mapped.tuner().rounds());
    inject(TestPoint::Off,S_OK);
    // Replacing a mapped allocation must discard its address. Both kinds
    // of first-map failure must retry this frame with fresh storage.
    for(auto status:{E_OUTOFMEMORY,E_FAIL}){
        mapped.configure(false,false);
        REQUIRE(mapped.prepare_after_fence(device.device(),duplicate,revision));
        REQUIRE(!mapped.buffer().mapped());
        mapped.configure(true,true);
        inject(TestPoint::VertexMap,status);
        REQUIRE(mapped.prepare_after_fence(device.device(),duplicate,revision));
        REQUIRE(visits==2&&!mapped.buffer().mapped()&&!mapped.held());
        REQUIRE(mapped.pressure()==(status==E_OUTOFMEMORY)&&mapped.failed()==(status==E_FAIL));
        inject(TestPoint::Off,S_OK);
        const auto pixels=draw_target(device,[&](auto* list){
            return record_sprites(list,pipe,mapped.buffer(),duplicate,cache.textures(),cache.slots());
        });
        for(unsigned j=0;j<width*height;++j)
            REQUIRE(pixels[4*j]==255&&!pixels[4*j+1]&&!pixels[4*j+2]&&pixels[4*j+3]==255);
    }
    std::cout<<"PASS one persistent Map for 128 rewrites, 40960 pixels, move and two map failure retries"<<std::endl;
    if(reserve){
        // The first frame replaces an oversized buffer with a one-sprite
        // view. With no more allocations permitted, vary the actual
        // geometry and compare every pixel, including the uncovered area.
        changing.conserve(true);
        ID3D12Resource* first=nullptr;
        constexpr unsigned varying=128;
        for(unsigned f=0;f<varying;++f){
            const unsigned count=f%2?64:1+(f/2)%63;
            std::vector<RenderSprite> commands;
            for(unsigned i=0;i<count;++i)
                commands.push_back({{i+1,{double(i%width),double(i/width),1,1},{0,0,1,1,1,0}},1+(i+f)%2,0,0,1,1});
            VertexBatch next;
            REQUIRE(prepare_batch(build_quads(commands,width,height),next));
            LiveSprites::Upload allocator=decline;
            REQUIRE(changing.prepare_after_fence(device.device(),next,revision,write_vertices_after_fence,f?allocator:nullptr));
            if(!f)first=changing.buffer().resource.Get();
            REQUIRE(first&&first==changing.buffer().resource.Get()&&!changing.held()&&!changing.pressure());
            REQUIRE(changing.buffer().capacity==live_vertices*sizeof(Vertex));
            REQUIRE(changing.buffer().view.SizeInBytes==count*6*sizeof(Vertex));
            const auto pixels=draw_target(device,[&](auto* list){
                return record_sprites(list,pipe,changing.buffer(),next,cache.textures(),cache.slots());
            });
            for(unsigned i=0;i<width*height;++i){
                auto* p=pixels.data()+4*i;
                REQUIRE(p[0]==(i<count&&(i+f)%2==0?255:0)&&p[1]==(i<count&&(i+f)%2?255:0)&&!p[2]&&p[3]==255);
            }
            changing.presented(std::move(next),++revision);
        }
        REQUIRE(changing.uploads()==varying&&changing.reuses()==varying-1&&!changing.rescued());
        std::cout<<"PASS 1-64 sprites, 128 changing draws, one allocation, 127 rewrites, 40960 pixels"<<std::endl;
    }
    std::cout<<"PASS live sprite draws "<<frames<<" pixels "<<frames*width*height
             <<" streamed "<<reused<<" fresh "<<frames-reused<<" held "<<held
             <<" rounds "<<rounds<<" switches "<<switches<<std::endl;
}

// Exercise the same restart path as the editor on an isolated WARP device.
// Never request device removal from a physical or externally supplied adapter.
static void verify_warp_recovery(){
    using namespace mtb;
    Dx12Device warp;
    auto host=std::make_unique<hybrid::HybridEngine>();
    sim_make::ProjectSetup setup;
    setup.project_name="WARP recovery";
    REQUIRE(host->create_project(setup));
    REQUIRE(host->services().graphics().add(Backend::DirectX12,[]{return true;},
            [&]{return warp.start_warp();},[&]{warp.stop();}));
    REQUIRE(host->start_graphics()==Activation::Active);
    DXGI_ADAPTER_DESC1 desc{};
    LARGE_INTEGER driver{};
    REQUIRE(warp.describe(desc,driver)&&(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE));
    const auto before=draw_target(warp,[](auto*){return true;});
    REQUIRE(before.size()==width*height*4);
    {
        ComPtr<ID3D12Device5> private_device;
        REQUIRE(SUCCEEDED(warp.device()->QueryInterface(IID_PPV_ARGS(&private_device))));
        private_device->RemoveDevice();
        REQUIRE(FAILED(warp.health())&&!warp.active());
    }
    REQUIRE(!warp.start());
    REQUIRE(host->restart_graphics()==Activation::Active&&warp.active());
    REQUIRE(warp.describe(desc,driver)&&(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE));
    REQUIRE(draw_target(warp,[](auto*){return true;})==before);
    REQUIRE(host->shutdown()&&!warp.device());
    std::cout<<"PASS explicit WARP device removal, engine restart and 320 pixels after recovery"<<std::endl;
}

// Queue a blocked operation after the frame marker. Finishing the frame
// must not depend on that later work, but draining the queue still must.
static void verify_frame_marker(mtb::Dx12Device& device,mtb::Dx12Device& other){
    mtb::Dx12Fence frame,tail;
    REQUIRE(frame.start(device)&&tail.start(device));
    REQUIRE(!frame.wait_pending(device,0)&&!frame.signal(other));
    for(unsigned i=0;i<12;++i){
        struct Gate {
            ComPtr<ID3D12Fence> fence;
            ~Gate(){if(fence)fence->Signal(1);}
        } gate;
        REQUIRE(SUCCEEDED(device.device()->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gate.fence))));
        REQUIRE(frame.signal(device)&&frame.pending());
        REQUIRE(!frame.signal(device)&&!frame.wait_idle(device,0));
        REQUIRE(SUCCEEDED(device.queue()->Wait(gate.fence.Get(),1)));
        REQUIRE(tail.signal(device)&&!tail.wait_pending(device,0));
        REQUIRE(!frame.wait_pending(other,0)&&frame.pending());
        REQUIRE(frame.wait_pending(device)&&!frame.pending());
        REQUIRE(!frame.wait_pending(device,0)&&!tail.take_completed(device));
        REQUIRE(SUCCEEDED(gate.fence->Signal(1)));
        REQUIRE(tail.wait_pending(device)&&!tail.pending());
    }
    std::cout<<"PASS 12 WARP frame markers completed before blocked later work, full drain waited"<<std::endl;
}

// Use a private hidden swap chain to exercise the editor's queue, including
// texture changes that must never present an intermediate clear.
static void verify_late_upload(mtb::Dx12Device& device,mtb::Dx12Viewport& viewport){
    // Hold only the diagnostic's own software queue. The signal is real,
    // with a test-only zero wait to avoid a five-second stall on the CPU.
    DXGI_ADAPTER_DESC1 desc{};
    LARGE_INTEGER driver{};
    REQUIRE(device.describe(desc,driver)&&(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE));
    mtb::Dx12Device other;
    REQUIRE(other.start_warp()&&other.queue()!=device.queue());
    verify_frame_marker(device,other);
    REQUIRE(!viewport.stop(other)&&viewport.frame_ready());
    const auto presents=viewport.present_calls();
    for(unsigned i=0;i<12;++i){
        struct Gate {
            ComPtr<ID3D12Fence> fence;
            ~Gate(){if(fence)fence->Signal(1);}
        } gate;
        REQUIRE(SUCCEEDED(device.device()->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gate.fence))));
        REQUIRE(SUCCEEDED(device.queue()->Wait(gate.fence.Get(),1)));
        inject(TestPoint::FenceWait,E_FAIL);
        REQUIRE(!viewport.submit_upload(device,[](auto*){return true;}));
        REQUIRE(visits==1&&!viewport.frame_ready()&&viewport.completion_pending());
        inject(TestPoint::Off,S_OK);
        REQUIRE(!viewport.recover_completed(device)&&!viewport.presented_revision());
        REQUIRE(!viewport.submit_upload(device,[](auto*){return true;}));
        REQUIRE(!viewport.clear_frame(device)&&!viewport.resize(device,width,height));
        REQUIRE(SUCCEEDED(gate.fence->Signal(1)));
        // A second fence confirms that the first submission finished, yet
        // passing a different queue must not allow the viewport to restart.
        mtb::Dx12Fence drained;
        REQUIRE(drained.start(device)&&drained.wait_idle(device));
        REQUIRE(!viewport.recover_completed(other)&&!viewport.frame_ready());
        REQUIRE(viewport.recover_completed(device)&&viewport.frame_ready());
        REQUIRE(!viewport.completion_pending()&&!viewport.recover_completed(device));
        REQUIRE(!viewport.presented_revision()&&viewport.gpu_ms()<0&&!viewport.stages().valid(60000));
        REQUIRE(viewport.submit_upload(device,[](auto*){return true;}));
    }
    REQUIRE(viewport.present_calls()==presents&&viewport.clear_frame(device));
    std::cout<<"PASS 12 delayed WARP submissions, early and wrong-queue recovery refused, redraw restored"<<std::endl;
}

static void verify_texture_edits(mtb::Dx12Device& device,const std::shared_ptr<const mtb::GpuFilters>& filters,bool software){
    using namespace mtb::sprites;
    using namespace mtb::gpu_lab;
    struct Window {
        HWND handle=CreateWindowExW(0,L"STATIC",L"MTB upload diagnostic",WS_POPUP,
            0,0,width,height,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        ~Window(){if(handle)DestroyWindow(handle);}
    } window;
    REQUIRE(window.handle);
    mtb::Dx12Viewport viewport;
    REQUIRE(viewport.start(device,window.handle,width,height));
    REQUIRE(viewport.clear_frame(device,false)&&viewport.present_calls()==1);
    const auto initial=viewport.presented_revision();
    REQUIRE(!viewport.submit_upload(device,[&](auto*){REQUIRE(!viewport.frame_ready());return false;}));
    REQUIRE(viewport.frame_ready()&&viewport.presented_revision()==initial);
    CharacterPreview preview;
    REQUIRE(preview.start(device,1));
    const mtb::RgbaImage image{1,1,{0,255,0,255}};
    const auto bytes=mtb::dx12_uma_bytes(device.device(),mtb::UmaWork::Preview,1,1);
    REQUIRE(bytes&&bytes<7680*mib);
    UmaMemory cap{32768*mib,8192*mib,8192*mib,7680*mib-bytes+1};
    Fault fault=Fault::Allocation;
    inject(TestPoint::SpriteUpload,E_OUTOFMEMORY);
    REQUIRE(!preview.add_texture(viewport,device,1,image,&cap,&fault));
    REQUIRE(fault==Fault::None&&!visits);
    REQUIRE(viewport.frame_ready()&&viewport.presented_revision()==initial);
    --cap.usage;
    REQUIRE(!preview.add_texture(viewport,device,1,image,&cap,&fault));
    REQUIRE(fault==Fault::Allocation&&visits==1&&viewport.frame_ready()&&viewport.present_calls()==1);
    inject(TestPoint::Off,S_OK);
    for(unsigned id=1;id<=16;++id){
        REQUIRE(preview.add_texture(viewport,device,id,image,&cap));
        REQUIRE(!viewport.presented_revision());
        REQUIRE(!preview.add_texture(viewport,device,id,image));
        REQUIRE(!preview.add_texture(viewport,device,id+1,image));
        REQUIRE(preview.remove_texture(viewport,device,id));
        REQUIRE(!preview.remove_texture(viewport,device,id));
        REQUIRE(viewport.frame_ready()&&viewport.present_calls()==1);
    }
    Dx12SpriteCache cache;
    Dx12SpritePipeline pipe;
    REQUIRE(cache.start(device.device(),1));
    REQUIRE(pipe.start(device.device(),DXGI_FORMAT_R8G8B8A8_UNORM));
    REQUIRE(viewport.submit_upload(device,[&](auto* list){return cache.add(device.device(),list,1,image);}));
    cache.release_staging_after_fence();
    VertexBatch batch;
    Dx12SpriteBuffer buffer;
    RenderSprite green{{1,{0,0,width,height},{0,0,1,1,1,0}},1,0,0,1,1};
    REQUIRE(prepare_batch(build_quads({green},width,height),batch));
    REQUIRE(upload_vertices(device.device(),batch,buffer));
    const auto pixels=draw_target(device,[&](auto* list){
        return record_sprites(list,pipe,buffer,batch,cache.textures(),cache.slots());
    });
    for(std::size_t i=0;i<pixels.size();i+=4)
        REQUIRE(pixels[i]==0&&pixels[i+1]==255&&pixels[i+2]==0&&pixels[i+3]==255);
    REQUIRE(viewport.present_calls()==1);
    REQUIRE(present_sprites(viewport,device,pipe,buffer,batch,cache.textures(),cache.slots()));
    REQUIRE(viewport.present_calls()==2);
    // Never inherit a successful query across a failed timestamp map,
    // a disabled monitor or invalidation. Optional timing cannot block a draw.
    inject(TestPoint::TimingMap,E_FAIL);
    REQUIRE(viewport.clear_frame(device,true)&&viewport.gpu_ms()<0);
    if(viewport.presented_revision())REQUIRE(viewport.stages().valid(60000));
    inject(TestPoint::Off,S_OK);
    REQUIRE(viewport.clear_frame(device,false)&&viewport.gpu_ms()<0);
    REQUIRE(!viewport.stages().valid(60000));
    REQUIRE(viewport.clear_frame(device,true));
    viewport.invalidate();
    REQUIRE(viewport.gpu_ms()<0&&!viewport.presented_revision()&&!viewport.stages().valid(60000));
    std::cout<<"PASS viewport timestamp gaps on unavailable readback, monitoring off and invalidation"<<std::endl;
    // Query real D3D12 texture layouts without allocating a large image.
    // Use a synthetic limit that passes the generic recovery threshold
    // but falls one byte short of a full-size upload.
    const auto full=mtb::dx12_uma_bytes(device.device(),mtb::UmaWork::Preview,4096,4096);
    REQUIRE(full>128*mib&&full<1024*mib);
    UmaMemory tight{32768*mib,8192*mib,8192*mib,7680*mib-full+1};
    REQUIRE(tight.can_resume());
    auto fits=[&](UINT side,mtb::upscale::RenderPlan plan){
        return preview_upload_fits(device.device(),tight,4096,4096,side,side,plan);
    };
    REQUIRE(!fits(2048,{})&&!fits(2048,{false,true}));
    REQUIRE(!fits(512,{true})&&fits(2048,{true}));
    REQUIRE(!fits(4096,{true})&&!fits(8192,{false,true}));
    --tight.usage;
    REQUIRE(fits(512,{}));
    const auto smaller=mtb::dx12_uma_bytes(device.device(),mtb::UmaWork::Preview,2048,2048);
    tight.usage=7680*mib-smaller;
    tight.available=2048*mib+smaller+16*mib;
    REQUIRE(fits(2048,{true}));
    --tight.available;
    REQUIRE(!fits(2048,{true}));
    std::cout<<"PASS simulated preview retry limit, exact 4096 upload and smaller CPU path including host pixels"<<std::endl;
    // Recover a refused compute texture through a verified CPU reduction.
    // The first frame reports pressure. Further draws do not report it again.
    ImagePreview reduced;
    Incident event;
    mtb::RgbaImage large{60,48,fixture({60,48,width,height},71)};
    inject(TestPoint::Resources,E_OUTOFMEMORY);
    REQUIRE(reduced.frame(viewport,device,large,width,height,true,{true},filters,&event));
    REQUIRE(visits==1&&event&&event.transient()&&event.preview_upload&&event.device==filters->identity());
    REQUIRE(reduced.limited()&&!reduced.uses_compute()&&!reduced.waiting());
    inject(TestPoint::Off,S_OK);
    REQUIRE(reduced.frame(viewport,device,large,width,height,true,{true},filters,&event));
    REQUIRE(!event);
    std::cout<<"PASS simulated texture failure, no pressure on preflight, recovered preview reported exactly once"<<std::endl;
    // Clear the previous image exactly once, then hold only a visible
    // presentation. Some hosted desktops occlude a hidden swap chain.
    const mtb::RgbaImage empty;
    auto calls=viewport.present_calls();
    REQUIRE(reduced.frame(viewport,device,empty,width,height,true)&&!reduced.held());
    REQUIRE(!reduced.limited()&&!reduced.waiting()&&viewport.present_calls()==calls+1);
    unsigned held=0;
    for(int i=0;i<100;++i){
        const auto visible=viewport.presented_revision();
        calls=viewport.present_calls();
        REQUIRE(reduced.frame(viewport,device,empty,width,height,true));
        if(reduced.held()){
            REQUIRE(visible&&visible==viewport.presented_revision()&&viewport.present_calls()==calls);
            ++held;
        }else REQUIRE(viewport.present_calls()==calls+1);
    }
    calls=viewport.present_calls();
    viewport.invalidate();
    REQUIRE(reduced.frame(viewport,device,empty,width,height,false)&&!reduced.held());
    REQUIRE(viewport.present_calls()==calls+1);
    REQUIRE(reduced.frame(viewport,device,image,width,height,true)&&!reduced.held());
    REQUIRE(viewport.present_calls()==calls+2);
    std::cout<<"PASS idle transition, invalidation and fresh image, skipped "<<held<<" of 100 empty redraws"<<std::endl;
    if(software)verify_late_upload(device,viewport);
    const auto prior=viewport.present_calls();
    for(unsigned i=0;i<8;++i){
        REQUIRE(viewport.resize(device,width+1-i%2,height));
        REQUIRE(!viewport.presented_revision()&&viewport.gpu_ms()<0);
        REQUIRE(viewport.clear_frame(device,i%2==0));
        REQUIRE(viewport.frame_ready()&&viewport.present_calls()==prior+i+1);
        if(i%2)REQUIRE(viewport.gpu_ms()<0&&!viewport.stages().valid(60000));
    }
    REQUIRE(viewport.stop(device)&&!viewport.active());
    std::cout<<"PASS 8 draw and resize cycles, presentation queue drained before shutdown"<<std::endl;
    if(software){
        mtb::PreviewTimer clock;
        for(unsigned i=0;i<12;++i){
            const auto event=clock.arm();
            REQUIRE(event&&clock.arm()==event&&clock.active());
            REQUIRE(WaitForSingleObject(event,2000)==WAIT_OBJECT_0);
            clock.consumed(true);
            if(i%3==0){
                REQUIRE(clock.arm());
                clock.pause();
                REQUIRE(!clock.active());
            }
        }
        REQUIRE(clock.arm());
        clock.consumed(false);
        REQUIRE(!clock.arm()&&!clock.active());
        std::cout<<"PASS 12 precise timer deadlines, cancellation, resume and failure fallback"<<std::endl;
        // Exercise the real waitable handle and a test-only slow slot.
        REQUIRE(viewport.start(device,window.handle,width,height,true));
        REQUIRE(viewport.pacing().enabled()&&viewport.admit_tick(device));
        REQUIRE(viewport.clear_frame(device,false));
        inject(TestPoint::FrameLatency,S_FALSE);
        REQUIRE(!viewport.admit_tick(device)&&viewport.pending_flip());
        REQUIRE(viewport.frame_ready()&&viewport.present_calls()==1);
        inject(TestPoint::Off,S_OK);
        REQUIRE(WaitForSingleObject(viewport.pending_flip(),2000)==WAIT_OBJECT_0);
        viewport.resume_tick(true);
        REQUIRE(!viewport.pending_flip()&&viewport.pacing().deferrals()==1);
        inject(TestPoint::FrameLatency,E_FAIL);
        REQUIRE(viewport.admit_tick(device)&&!visits);
        REQUIRE(viewport.submit_upload(device,[](auto*){return true;}));
        REQUIRE(viewport.admit_tick(device)&&!visits);
        REQUIRE(!viewport.clear_frame(device,true,[](auto*){return false;}));
        REQUIRE(viewport.frame_ready()&&viewport.admit_tick(device)&&!visits);
        REQUIRE(viewport.clear_frame(device)&&viewport.present_calls()==2);
        REQUIRE(viewport.admit_tick(device)&&visits==1&&!viewport.pacing().enabled());
        REQUIRE(viewport.resize(device,width+2,height+2)&&viewport.clear_frame(device));
        REQUIRE(viewport.stop(device)&&!viewport.pending_flip());
        inject(TestPoint::Off,S_OK);
        REQUIRE(viewport.start(device,window.handle,width,height,true));
        REQUIRE(viewport.pacing().enabled()&&viewport.clear_frame(device));
        for(unsigned i=0;i<8;++i){
            if(!viewport.admit_tick(device)){
                REQUIRE(WaitForSingleObject(viewport.pending_flip(),2000)==WAIT_OBJECT_0);
                viewport.resume_tick(true);
            }
            REQUIRE(viewport.resize(device,width+1-i%2,height));
            REQUIRE(viewport.clear_frame(device)&&viewport.frame_ready());
        }
        REQUIRE(viewport.stop(device)&&!viewport.pending_flip());
        std::cout<<"PASS DXGI frame slot, retained permit, failed wait fallback, restart and eight paced resizes"<<std::endl;
        for(auto point:{TestPoint::QueueSignal,TestPoint::FramePresent}){
            REQUIRE(viewport.start(device,window.handle,width,height));
            inject(point,E_FAIL);
            REQUIRE(!viewport.clear_frame(device)&&visits==1);
            inject(TestPoint::Off,S_OK);
            REQUIRE(!viewport.present_calls()&&!viewport.frame_ready()&&!viewport.completion_pending());
            REQUIRE(!viewport.presented_revision()&&viewport.gpu_ms()<0&&!viewport.stages().valid(60000));
            REQUIRE(!viewport.recover_completed(device)&&!viewport.clear_frame(device));
            REQUIRE(viewport.stop(device)&&!viewport.active());
        }
        std::cout<<"PASS rejected WARP signal and Present, no stale frame, timing or unsafe recovery"<<std::endl;
    }
    std::cout<<"PASS 16 texture replacements, simulated UMA limit, zero intermediate presents and 320 uploaded pixels"<<std::endl;
}

int main(int argc,char** argv){
    try{
        mtb::Dx12Device device;
        const bool physical=argc==3&&std::string(argv[2])=="--hardware";
        const bool probe=argc==2&&std::string(argv[1])=="--probe";
        if(probe||physical){
            if(!device.start()){
                std::cout<<"NO HARDWARE: no eligible Direct3D 12 adapter. WARP is excluded."<<std::endl;
                return probe?0:2;
            }
        }else{
            verify_warp_recovery();
            REQUIRE(device.start_warp());
        }
        DXGI_ADAPTER_DESC1 desc{};
        LARGE_INTEGER driver{};
        REQUIRE(device.describe(desc,driver));
        std::cout<<"DXGI vendor=0x"<<std::hex<<desc.VendorId<<" device=0x"<<desc.DeviceId
                 <<" flags=0x"<<desc.Flags<<" driver=0x"<<driver.QuadPart<<std::dec<<std::endl;
        std::cout<<"DX12 selected adapter = "<<mtb::GpuFilters::describe(device).adapter<<std::endl;
        D3D12_FEATURE_DATA_ARCHITECTURE architecture{};
        if(SUCCEEDED(device.device()->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE,&architecture,sizeof(architecture))))
            std::cout<<"DX12 UMA = "<<(architecture.UMA?"yes":"no")
                     <<" / cache coherent = "<<(architecture.CacheCoherentUMA?"yes":"no")<<std::endl;
        const bool radeon=mtb::is_radeon_890m(device);
        if(radeon){
            REQUIRE(physical||probe);
            const auto ram=mtb::read_uma_memory(device);
            REQUIRE(ram.valid());
            std::cout<<"Radeon 890M UMA policy = active, visible MiB "<<ram.total/mtb::gpu_lab::mib
                     <<", available MiB "<<ram.available/mtb::gpu_lab::mib<<", local budget MiB "<<ram.budget/mtb::gpu_lab::mib
                     <<", usage MiB "<<ram.usage/mtb::gpu_lab::mib<<std::endl;
            if(physical&&!ram.can_resume())throw std::runtime_error("Insufficient free UMA memory for timed studies");
        }else std::cout<<"Radeon 890M UMA policy = inactive"<<std::endl;
        if(probe||physical){
            REQUIRE(!(desc.Flags&(DXGI_ADAPTER_FLAG_REMOTE|DXGI_ADAPTER_FLAG_SOFTWARE)));
            REQUIRE(desc.VendorId&&desc.VendorId!=0x1414&&desc.DeviceId);
            std::cout<<"HARDWARE: Direct3D 12 device created; non-software adapter selected."<<std::endl;
            if(probe)return 0;
        }else REQUIRE(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE);
        REQUIRE(argc==2||physical);
        std::ifstream binary(argv[1],std::ios::binary);
        std::vector<char> code((std::istreambuf_iterator<char>(binary)),{});
        mtb::Dx12ResizePipeline pipeline;
        REQUIRE(pipeline.start(device.device(),code.data(),code.size()));
        std::atomic<bool> cancelled{false};
        namespace gpu=mtb::ai::v2::gpu;
        gpu::Fault marker=gpu::Fault::Compile;
        REQUIRE(mtb::dx12_failed(E_INVALIDARG,&marker)&&marker==gpu::Fault::Compile);
        REQUIRE(mtb::dx12_failed(E_OUTOFMEMORY,&marker)&&marker==gpu::Fault::Allocation);
        auto* preview_queue=device.queue();
        REQUIRE(FAILED(device.create_study_context(device))&&device.queue()==preview_queue);
        {
            mtb::Dx12Device worker;
            REQUIRE(SUCCEEDED(device.create_study_context(worker)));
            REQUIRE(worker.queue()!=preview_queue&&worker.device()==device.device());
            REQUIRE(mtb::GpuFilters::describe(worker).identity==mtb::GpuFilters::describe(device).identity);
            if(!physical){
                // Only stall our private software queue, and always release it
                // before evaluating the result or leaving the scope.
                ComPtr<ID3D12Fence> gate;
                REQUIRE(SUCCEEDED(device.device()->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gate))));
                mtb::Dx12Fence preview,background;
                REQUIRE(preview.start(device)&&background.start(worker));
                REQUIRE(SUCCEEDED(worker.queue()->Wait(gate.Get(),1)));
                const bool blocked=!background.wait_idle(worker,0)&&background.pending();
                const bool progressed=preview.wait_idle(device,1500);
                REQUIRE(SUCCEEDED(gate->Signal(1)));
                REQUIRE(blocked&&progressed&&preview.wait_idle(device));
                mtb::Dx12Fence end;
                REQUIRE(end.start(worker)&&end.wait_idle(worker)&&background.take_completed(worker));
                std::cout<<"PASS WARP preview completed while the study queue was blocked"<<std::endl;
            }
        }
        for(auto status:{E_OUTOFMEMORY,DXGI_ERROR_UNSUPPORTED}){
            inject(TestPoint::StudyQueue,status);
            const auto failed=mtb::GpuFilters::evaluate(device,pipeline,{},cancelled);
            REQUIRE(visits==1&&!failed.filters&&!failed.device_lost&&!failed.timing.pairs);
            REQUIRE(failed.allocation_failed==(status==E_OUTOFMEMORY));
            REQUIRE(failed.setup_failed==(status==DXGI_ERROR_UNSUPPORTED));
            REQUIRE(device.active()&&device.queue()==preview_queue);
        }
        inject(TestPoint::Off,S_OK);
        std::cout<<"PASS independent study queue, simulated setup and allocation failures left preview intact"<<std::endl;
        // DirectCS alone has 12 three-dispatch panels, then 2 eight-dispatch
        // timing runs. The next two allocations are fresh and retained reuse.
        gpu::Proposal isolated;
        isolated.blocked=~gpu::bit(gpu::Method::Direct);
        for(unsigned nth:{1u,2u,37u,53u,54u}){
            allocation_number=0;
            decline_at=nth;
            const auto interrupted=mtb::GpuFilters::evaluate(device,pipeline,isolated,cancelled);
            decline_at=0;
            REQUIRE(allocation_number==nth&&interrupted.memory_deferred&&interrupted.allocation_failed);
            REQUIRE(!interrupted.filters&&!interrupted.device_lost&&!interrupted.timing.pairs);
            REQUIRE(!interrupted.vertices.verified&&interrupted.enlargement==gpu::Method::Original);
            for(const auto& race:interrupted.races)REQUIRE(race.winner==gpu::Method::Original);
            if(nth>=53)REQUIRE(interrupted.reuse[0].allocation_failed&&!interrupted.reuse[0].failed);
        }
        std::cout<<"PASS simulated allocation stops at baseline, candidate, timing, fresh and retained reuse"<<std::endl;
        for(unsigned nth:{1u,2u,37u,53u,54u}){
            inject(TestPoint::Resources,DXGI_ERROR_UNSUPPORTED,nth);
            const auto unavailable=mtb::GpuFilters::evaluate(device,pipeline,isolated,cancelled);
            REQUIRE(visits==nth&&unavailable.setup_failed&&!unavailable.memory_deferred);
            REQUIRE(!unavailable.allocation_failed&&!unavailable.filters&&!unavailable.timing.pairs);
            REQUIRE(!unavailable.device_lost&&!unavailable.reuse[0].failed);
            if(nth>=53)REQUIRE(unavailable.reuse[0].setup_failed);
        }
        for(auto point:{TestPoint::Resources,TestPoint::Timing,TestPoint::TimingMap}){
            inject(point,point==TestPoint::TimingMap?HRESULT_FROM_WIN32(ERROR_COMMITMENT_LIMIT):E_OUTOFMEMORY);
            const auto interrupted=mtb::GpuFilters::evaluate(device,pipeline,isolated,cancelled);
            REQUIRE(visits==1&&interrupted.memory_deferred&&interrupted.allocation_failed);
            REQUIRE(!interrupted.setup_failed&&!interrupted.filters&&!interrupted.timing.pairs);
            REQUIRE(interrupted.enlargement==gpu::Method::Original);
        }
        // An unavailable optional timer must leave the pixels unchanged.
        const auto sample=gpu::fixture({12,8,24,16},63);
        gpu::Bytes reference,untimed;
        REQUIRE(mtb::execute_dx12_resize(device,pipeline,sample,12,8,24,16,reference));
        for(auto point:{TestPoint::Timing,TestPoint::TimingMap}){
            inject(point,E_NOTIMPL);
            double us=1;
            auto reason=gpu::Fault::Dispatch;
            REQUIRE(mtb::execute_dx12_resize(device,pipeline,sample,12,8,24,16,untimed,&us,&reason));
            REQUIRE(visits==1&&us==0&&reason==gpu::Fault::None&&untimed==reference);
        }
        inject(TestPoint::Off,S_OK);
        std::cout<<"PASS simulated setup errors, timer allocation and readback pressure, unsupported timing preserves pixels"<<std::endl;
        const auto wide=mtb::GpuFilters::evaluate(device,pipeline,{false,gpu::Layout::Wide},cancelled);
        std::cout<<wide.identity<<" "<<wide.diagnostic<<" "<<gpu::summary(wide.tiled)<<std::endl;
        REQUIRE(wide.filters&&wide.tiled.passed&&wide.direct.passed&&wide.area.passed);
        const auto study=mtb::GpuFilters::evaluate(device,pipeline,{true,gpu::Layout::Square},cancelled);
        std::cout<<study.identity<<"\n"<<study.diagnostic<<"\n";
        for(const auto& trial:{study.area,study.direct,study.tiled,study.half,study.quad})
            std::cout<<gpu::summary(trial)<<" panels="<<trial.panels<<std::endl;
        REQUIRE(study.filters&&study.area.passed&&study.direct.passed&&study.tiled.passed);
        REQUIRE(device.queue()==preview_queue&&study.diagnostic.find("Independent study queue.")!=std::string::npos);
        REQUIRE(study.software!=physical);
        REQUIRE(study.filters->radeon()==radeon&&wide.filters->radeon()==radeon);
        if(!physical)REQUIRE(!radeon);
        for(const auto* pass:{&study,&wide}){
            std::cout<<pass->vertices.report()<<std::endl;
            REQUIRE(pass->vertices.complete()&&pass->filters->live_preview(device));
            REQUIRE(pass->filters->prefer_stream()==pass->vertices.faster());
            REQUIRE(pass->filters->reserve_vertices()==pass->vertices.reserve);
            REQUIRE(pass->vertices.reserve==mtb::sprites::same_vertex_allocation(device.device()));
            REQUIRE(pass->half.passed&&pass->quad.passed);
            for(std::size_t i=0;i<pass->races.size();++i){
                const auto& race=pass->races[i];
                REQUIRE(pass->reuse[i].complete());
                std::cout<<"DX12 reuse "<<pass->reuse[i].report()<<std::endl;
                std::cout<<"DX12 fit "<<race.report()<<std::endl;
                REQUIRE(race.winner!=gpu::Method::Original);
                REQUIRE(pass->filters->select(device,race.shape)==race.winner);
                for(const auto& entry:race.entries)if(entry.method!=gpu::Method::Original)
                    REQUIRE(entry.complete());
            }
        }
        std::cout<<"Dispatch medians (us) DirectCS "<<study.timing.direct_us
                 <<", TiledCS "<<study.timing.tiled_us<<", valid pairs "<<study.timing.pairs
                 <<", tile wins "<<study.timing.tile_wins<<", selection "<<gpu::name(study.enlargement)<<std::endl;
        // Independent production CPU implementations also cover larger
        // fixtures, the uint32 accumulator boundary, and partial groups.
        for(const gpu::Shape shape:std::array<gpu::Shape,6>{{
            {1920,1080,1280,720},{959,539,1918,1078},{255,257,128,129},{2048,1,4096,2},{1920,1080,960,540},{34,26,17,13}
        }}){
            auto src=gpu::fixture(shape,43);
            gpu::Bytes reference,actual;
            if(shape.w==255){
                std::fill(src.begin(),src.end(),255);
                src.front()=0;
            }
            if(shape.dw<shape.w)
                REQUIRE(mtb::upscale::area_resize(src,shape.w,shape.h,shape.dw,shape.dh,reference,true));
            else REQUIRE(mtb::upscale::alpha_linear_2x(src,shape.w,shape.h,reference));
            for(const auto& filters:{wide.filters,study.filters}){
                const auto* shader=filters->verified(device,shape);
                REQUIRE(shader&&mtb::execute_dx12_resize(device,*shader,src,shape.w,shape.h,shape.dw,shape.dh,actual));
                REQUIRE(actual==reference);
            }
            std::cout<<"PASS DX12 stress "<<shape.w<<"x"<<shape.h<<" to "<<shape.dw<<"x"<<shape.dh
                     <<" verified "<<actual.size()<<" channels per study"<<std::endl;
        }
        REQUIRE(!mtb::Dx12ResizeSession::cacheable(8192,8192,16384,16384));
        // A reduced allowance must never allocate when the promised
        // session is absent, released or the dimensions no longer match.
        {
            mtb::Dx12ResizeSession reusable;
            gpu::Bytes out{1,2,3};
            gpu::Fault stage=gpu::Fault::None;
            bool hit=false;
            inject(TestPoint::Resources,E_OUTOFMEMORY);
            REQUIRE(!reusable.run(device,pipeline,sample,12,8,24,16,out,nullptr,&stage,&hit,true));
            REQUIRE(!visits&&stage==gpu::Fault::Budget&&!hit&&out.size()==3);
            inject(TestPoint::Off,S_OK);
            REQUIRE(reusable.run(device,pipeline,sample,12,8,24,16,out,nullptr,&stage,&hit));
            REQUIRE(out==reference&&!hit);
            inject(TestPoint::Resources,E_OUTOFMEMORY);
            REQUIRE(!reusable.run(device,pipeline,sample,12,8,23,16,out,nullptr,&stage,&hit,true));
            REQUIRE(!visits&&stage==gpu::Fault::Budget&&!hit&&out==reference);
            REQUIRE(reusable.run(device,pipeline,sample,12,8,24,16,out,nullptr,&stage,&hit,true));
            REQUIRE(!visits&&hit&&out==reference);
            inject(TestPoint::Off,S_OK);
        }
        unsigned resident_hits=0;
        for(const auto* pass:{&study,&wide}){
            for(const auto& race:pass->races){
                const auto s=race.shape;
                unsigned hits=0;
                const auto index=gpu::bucket(s)+(s.dw<s.w?2:0);
                const bool expect_reuse=pass->reuse[index].faster();
                gpu::UmaMemory cap{32768*gpu::mib,2052*gpu::mib+4ull*s.dw*s.dh,8192*gpu::mib,7676*gpu::mib};
                for(unsigned n=0;n<4;++n){
                    auto src=gpu::fixture(s,100+n);
                    gpu::Bytes ref,actual;
                    if(s.dw<s.w)REQUIRE(mtb::upscale::area_resize(src,s.w,s.h,s.dw,s.dh,ref,true));
                    else REQUIRE(mtb::upscale::alpha_linear_2x(src,s.w,s.h,ref));
                    bool hit=false;
                    gpu::Fault fault=gpu::Fault::None;
                    if(n==1&&expect_reuse){
                        REQUIRE(pass->filters->execute(device,s,src,actual,fault,&hit,&cap));
                        REQUIRE(hit);
                        ++resident_hits;
                    }else{
                        if(n==2){
                            REQUIRE(!pass->filters->execute(device,s,src,actual,fault,&hit,&cap));
                            REQUIRE(fault==gpu::Fault::Budget&&!hit&&actual.empty());
                        }
                        REQUIRE(pass->filters->execute(device,s,src,actual,fault,&hit));
                    }
                    REQUIRE(actual==ref&&fault==gpu::Fault::None);
                    hits+=hit;
                    if(n==1)pass->filters->release_idle();
                }
                REQUIRE(hits==(expect_reuse?2u:0u));
                ++cap.usage;
                const auto src=gpu::fixture(s,150);
                gpu::Bytes unchanged{42};
                gpu::Fault refused=gpu::Fault::None;
                REQUIRE(!pass->filters->execute(device,s,src,unchanged,refused,nullptr,&cap));
                REQUIRE(refused==gpu::Fault::Budget&&unchanged.size()==1&&unchanged[0]==42);
                std::cout<<"PASS session "<<s.dw<<"x"<<s.dh<<" changing inputs, reset and reuse hits "<<hits<<std::endl;
            }
        }
        std::cout<<"PASS simulated resident memory limit, cold and changed sizes refused, verified hits "<<resident_hits<<std::endl;
        REQUIRE(study.filters->verified(device,{61,53,23,19}));
        REQUIRE(!study.filters->verified(device,{61,53,61,53}));
        REQUIRE(!study.filters->verified(device,{1021,1021,512,512}));
        mtb::Dx12Device other;
        // D3D12 can return the same device singleton for repeated WARP starts.
        if(physical)REQUIRE(other.start_warp());
        REQUIRE(!study.filters->verified(other,{61,53,23,19}));
        REQUIRE(!study.filters->live_preview(other));
        verify_texture_edits(device,study.filters,!physical);
        verify_animation(device,false,study.filters->reserve_vertices());
        verify_animation(device,true);
        cancelled=true;
        REQUIRE(!mtb::GpuFilters::evaluate(device,pipeline,{},cancelled).filters);
        mtb::RgbaImage input{60,48,{}};
        // Each 3x3 region contains six opaque cyan samples and hidden magenta.
        for(unsigned y=0;y<input.height;++y)for(unsigned x=0;x<input.width;++x){
            using Color=std::array<std::uint8_t,4>;
            const auto color=x%3==1 ? Color{255,0,255,0} : Color{0,255,255,255};
            input.pixels.insert(input.pixels.end(),color.begin(),color.end());
        }
        const auto checks=lab::validate_render();
        REQUIRE(checks.verified && lab::validate(lab::Filter::Coverage,lab::reduce).verified);
        const auto original=draw(device,input,{});
        const auto active=draw(device,input,{true});
        REQUIRE(draw(device,input,{},study.filters)==active);
        // The injected budget is an upper limit only. It cannot make a
        // physical machine pass admission. Allow just the reduced upload.
        {
            using namespace mtb::gpu_lab;
            mtb::sprites::ImagePreview limited;
            const auto upload=mtb::dx12_uma_bytes(device.device(),mtb::UmaWork::Preview,width,height);
            const auto compute=mtb::dx12_uma_bytes(device.device(),mtb::UmaWork::Preview,input.width,input.height,width,height);
            REQUIRE(upload>=uma_preview_bytes(width,height));
            REQUIRE(compute>=uma_preview_bytes(input.width,input.height,width,height));
            const auto tall=mtb::dx12_uma_bytes(device.device(),mtb::UmaWork::Resize,1,16384,2,8192);
            REQUIRE(tall>=uma_resize_bytes(1,16384,2,8192));
            REQUIRE(!mtb::dx12_uma_bytes(nullptr,mtb::UmaWork::Resize,1,2,3,4));
            std::cout<<"DX12 narrow texture allocation bytes "<<tall<<" / linear estimate "<<uma_resize_bytes(1,16384,2,8192)<<std::endl;
            REQUIRE(upload<compute);
            UmaMemory cap{32768*mib,8192*mib,8192*mib,7680*mib-upload};
            REQUIRE(limited.prepare(device,input,width,height,{true},study.filters,&cap));
            REQUIRE(limited.limited()&&!limited.uses_compute());
            REQUIRE(draw_target(device,[&](auto* list){return limited.record(device,list,input);})==active);
            limited.reset();
            ++cap.usage;
            REQUIRE(!limited.prepare(device,input,width,height,{true},study.filters,&cap));
            REQUIRE(limited.limited()&&!limited.uses_compute());
            limited.reset();
            cap.usage=7680*mib-compute;
            REQUIRE(limited.prepare(device,input,width,height,{true},study.filters,&cap));
            REQUIRE(limited.uses_compute()&&!limited.limited());
            REQUIRE(draw_target(device,[&](auto* list){return limited.record(device,list,input);})==active);
            std::cout<<"PASS simulated preview budget, reduced upload, one-byte rejection and restored compute, 320 pixels"<<std::endl;
        }
        const auto reverted=draw(device,input,{});
        REQUIRE(original==reverted && active!=original);
        for(std::size_t i=0;i<active.size();i+=4){
            REQUIRE(original[i]==0 && original[i+1]==0 && original[i+2]==0 && original[i+3]==255);
            REQUIRE(active[i]==0 && active[i+1]==170 && active[i+2]==170 && active[i+3]==255);
        }
        std::cout<<"PASS Direct3D 12 "<<(physical?"hardware":"WARP")<<" preview: 320 pixels per draw, baseline black, "
                    "verified RGBA (0,170,170,255), byte-exact rollback\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"DX12 render check failed: "<<e.what()<<'\n';return 1;}
}
