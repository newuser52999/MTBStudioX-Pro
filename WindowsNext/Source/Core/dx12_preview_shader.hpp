#pragma once
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <vector>
#if __has_include(<dxcapi.h>)
#include <dxcapi.h>
#include <shlobj.h>
#include <filesystem>
#define MTB_PREVIEW_DXR 1
#endif
namespace mtb::graphics {
// Embedded to keep offline and portable installations independent of shader files.
// Adapted from WindowsNext/Source/Shaders/lsr_temporal_upscale.hlsl at a680efd.
inline constexpr char temporal_shader[]=R"MTBLSR(
// MTB LSR temporal upscaler, DirectX 12 compute (cs_5_1). The algorithm and
// its conventions are described in Core/lsr_temporal_upscale.hpp, which is the
// CPU reference; dx12_temporal_upscale_test compares the two. Analytical: no
// neural network, and no Sony or AMD code.
Texture2D<float4> InputColor : register(t0);      // render resolution
Texture2D<float> InputDepth : register(t1);       // linear view depth
Texture2D<float2> InputMotion : register(t2);     // current -> previous, render pixels
Texture2D<float> InputReactive : register(t3);    // used when FLAG_REACTIVE is set
Texture2D<float4> History : register(t4);         // output resolution, a = weight
Texture2D<float> PreviousDepth : register(t5);
Texture2D<float4> InputNormal : register(t6);     // used when FLAG_NORMALS is set
Texture2D<float4> PreviousNormal : register(t7);
RWTexture2D<float4> NextHistory : register(u0);
RWTexture2D<float4> OutputColor : register(u1);
cbuffer UpscaleConstants : register(b0) {
 uint2 RenderSize;
 uint2 OutputSize;
 uint2 PreviousRenderSize;
 float2 Jitter;
 float2 PreviousJitter;
 float MaxWeightStatic;
 float MaxWeightMoving;
 float GammaStatic;
 float GammaMoving;
 float DepthTolerance;
 uint Flags;
 float Exposure;
 float ExposureRatio;   // this frame's exposure / the history's
 float NormalTolerance;
};
static const uint FLAG_RESET = 1u;
static const uint FLAG_HDR = 2u;
static const uint FLAG_REACTIVE = 4u;
static const uint FLAG_NORMALS = 8u;
static const uint FLAG_PREVIOUS_NORMALS = 16u;

// Bit tests: the compiler may assume floats are finite and drop isfinite().
bool Finite(float v) { return (asuint(v) & 0x7f800000u) != 0x7f800000u; }
float3 ToneMap(float3 c) {
 c = max(c, 0.0);
 return c / (1.0 + max(c.r, max(c.g, c.b)));
}
float3 ToneUnmap(float3 c) {
 c = max(c, 0.0);
 return c / max(1.0 - max(c.r, max(c.g, c.b)), 1.0 / 1024.0);
}
// ToneMap(ToneUnmap(c) * k) without the division that blows up near 1.
float3 Reexpose(float3 c, float k) {
 return c * (k / (1.0 + (k - 1.0) * saturate(max(c.r, max(c.g, c.b)))));
}
float3 ToYCoCg(float3 c) {
 return float3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * c.r - 0.5 * c.b, -0.25 * c.r + 0.5 * c.g - 0.25 * c.b);
}
float3 FromYCoCg(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
float Lanczos(float x, float radius) {
 x = abs(x);
 if (x < 1e-4) return 1.0;
 if (x >= radius) return 0.0;
 float p = 3.14159265 * x;
 return radius * sin(p) * sin(p / radius) / (p * p);
}

// Every surface around this point last frame was nearer than `limit`.
bool Disoccluded(float2 position, float limit) {
 int2 base = int2(floor(position + PreviousJitter - 0.5));
 int2 last = int2(PreviousRenderSize) - 1;
 for (int k = 0; k < 4; ++k) {
  int2 q = clamp(base + int2(k & 1, k >> 1), int2(0, 0), last);
  float d = PreviousDepth.Load(int3(q, 0));
  if (!Finite(d) || d <= 0.0 || d >= limit) return false;
 }
 return true;
}

bool Usable(float3 n) { return Finite(n.x) && Finite(n.y) && Finite(n.z) && any(n != 0.0); }
// Every normal around this point last frame faced another way.
bool TurnedAway(float2 position, float3 n) {
 if (!Usable(n)) return false;
 int2 base = int2(floor(position + PreviousJitter - 0.5));
 int2 last = int2(PreviousRenderSize) - 1;
 for (int k = 0; k < 4; ++k) {
  float3 p = PreviousNormal.Load(int3(clamp(base + int2(k & 1, k >> 1), int2(0, 0), last), 0)).xyz;
  if (!Usable(p) || dot(n, p) >= NormalTolerance) return false;
 }
 return true;
}

// Lanczos-3 over the 6x6 taps that hold samples, limited to the inner 2x2.
bool SampleHistory(float2 position, out float4 result, out float luma) {
 result = 0.0;
 luma = 0.0;
 float2 base = floor(position);
 float2 t = position - base;
 int2 last = int2(OutputSize) - 1;
 float3 sum = 0.0, lo = 1e30, hi = -1e30;
 float wsum = 0.0, bsum = 0.0, samples = 0.0, ysum = 0.0, n = 0.0;
 for (int j = 0; j < 6; ++j) {
  float wy = Lanczos(float(j - 2) - t.y, 3.0);
  for (int i = 0; i < 6; ++i) {
   float4 h = History.Load(int3(clamp(int2(base) + int2(i - 2, j - 2), int2(0, 0), last), 0));
   if (h.a > 0.0) {
    // Tap by tap: brightness and limits need the re-exposed values.
    if ((Flags & FLAG_HDR) != 0u && ExposureRatio != 1.0) h.rgb = Reexpose(h.rgb, ExposureRatio);
    float w = Lanczos(float(i - 2) - t.x, 3.0) * wy;
    sum += w * h.rgb;
    wsum += w;
    ysum += ToYCoCg(h.rgb).x;
    n += 1.0;
    if (i >= 2 && i <= 3 && j >= 2 && j <= 3) {
     float b = (i == 2 ? 1.0 - t.x : t.x) * (j == 2 ? 1.0 - t.y : t.y);
     if (b > 0.0) {
      lo = min(lo, h.rgb);
      hi = max(hi, h.rgb);
      bsum += b;
      samples += b * h.a;
     }
    }
   }
  }
 }
 if (bsum <= 0.0 || wsum <= 0.25) return false;
 result = float4(clamp(sum / wsum, lo, hi), samples / bsum);
 luma = ysum / n;
 return true;
}

float4 Resolve(uint2 id) {
 bool hdr = (Flags & FLAG_HDR) != 0u;
 float2 scale = float2(RenderSize) / float2(OutputSize);
 float2 p = (float2(id) + 0.5) * scale;
 int2 last = int2(RenderSize) - 1;
 int2 centre = clamp(int2(floor(p + Jitter)), int2(0, 0), last);

 float3 sum = 0.0, lo = 1e30, hi = -1e30, m1 = 0.0, m2 = 0.0;
 float wsum = 0.0, count = 0.0, nearest = 1e30;
 float2 motion = 0.0;
 float3 facing = 0.0;
 for (int dy = -1; dy <= 1; ++dy)
  for (int dx = -1; dx <= 1; ++dx) {
   int2 q = centre + int2(dx, dy);
   if (all(q >= 0) && all(q <= last)) {
    float3 c = InputColor.Load(int3(q, 0)).rgb;
    float d = InputDepth.Load(int3(q, 0));
    if (Finite(c.r) && Finite(c.g) && Finite(c.b) && Finite(d) && d > 0.0) {
     if (hdr) c = ToneMap(c * Exposure);
     float2 offset = float2(q) + 0.5 - Jitter - p;
     float w = Lanczos(offset.x, 2.0) * Lanczos(offset.y, 2.0);
     sum += w * c;
     wsum += w;
     lo = min(lo, c);
     hi = max(hi, c);
     // The pixel's own surface, not the dilated one.
     if ((Flags & FLAG_NORMALS) != 0u && dx == 0 && dy == 0) facing = InputNormal.Load(int3(q, 0)).xyz;
     float3 v = ToYCoCg(c);
     m1 += v;
     m2 += v * v;
     count += 1.0;
     if (d < nearest) {
      nearest = d;
      motion = InputMotion.Load(int3(q, 0));
     }
    }
   }
  }
 bool have_current = count > 0.0;
 float3 mean = m1 / max(count, 1.0);
 float4 current = 0.0;
 if (have_current) {
  float3 c = FromYCoCg(mean);
  if (abs(wsum) > 1e-3) c = sum / wsum;
  float2 e = (float2(centre) + 0.5 - Jitter - p) / scale;
  current = float4(clamp(c, lo, hi), max(exp(-3.0 * dot(e, e)), 0.02));
 }
 if ((Flags & FLAG_RESET) != 0u) return current;
 if (!Finite(motion.x) || !Finite(motion.y)) return current;

 float2 previous = p + motion;
 if (any(previous < 0.0) || any(previous >= float2(RenderSize))) return current;
 if (have_current && Disoccluded(previous * float2(PreviousRenderSize) / float2(RenderSize),
                                 nearest * (1.0 - DepthTolerance))) return current;
 if (have_current && (Flags & FLAG_PREVIOUS_NORMALS) != 0u &&
     TurnedAway(previous * float2(PreviousRenderSize) / float2(RenderSize), facing)) return current;
 float4 history;
 float history_luma;
 if (!SampleHistory(previous / scale - 0.5, history, history_luma)) return current;
 if (!have_current) return history;

 float moving = saturate(length(motion / scale));
 float3 sigma = sqrt(max(m2 / count - mean * mean, 0.0));
 float3 halfbox = lerp(GammaStatic, GammaMoving, moving) * sigma;
 float3 hy = ToYCoCg(history.rgb);
 float3 clamped = clamp(hy, mean - halfbox, mean + halfbox);
 float weight = history.a * saturate(1.0 - 6.0 * dot(abs(hy - clamped), 1.0));
 float drift = abs(history_luma - mean.x) / (sigma.x + 0.02);
 weight *= saturate(1.0 - 3.0 * max(drift - 0.7, 0.0));
 if ((Flags & FLAG_REACTIVE) != 0u) {
  float r = InputReactive.Load(int3(centre, 0));
  weight *= Finite(r) ? 1.0 - saturate(r) : 0.0;
 }
 float total = weight + current.a;
 return float4(lerp(FromYCoCg(clamped), current.rgb, current.a / total),
               min(total, lerp(MaxWeightStatic, MaxWeightMoving, moving)));
}

// Direct3D may truncate when storing into a half-float texture. History is fed
// back every frame, so truncation darkens it a little each time (badly for
// bright HDR). Rounding to half precision here makes the store exact.
// History is never negative.
float4 RoundToHalf(float4 v) { return asfloat((asuint(v) + 0x1000u) & 0xffffe000u); }

#ifdef MTB_INLINE_DXR
RaytracingAccelerationStructure Layers : register(t8);
// Optional orthographic proxy shadows. Cast towards decreasing layer depth.
// Apply after accumulation so moving shadows never contaminate history.
float Visibility(uint2 pixel) {
 float2 uv=(float2(pixel)+0.5)/float2(OutputSize);
 int2 q=clamp(int2(floor(uv*float2(RenderSize)+Jitter)),int2(0,0),int2(RenderSize)-1);
 float z=InputDepth.Load(int3(q,0));
 if(z<=1.0) return 1.0;
 RayDesc ray;
 ray.Origin=float3(uv*float2(2,-2)+float2(-1,1),z);
 ray.Direction=float3(-0.028,0.045,-1);
 ray.TMin=0.01;ray.TMax=min(z,8.0);
 RayQuery<RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> query;
 query.TraceRayInline(Layers,RAY_FLAG_NONE,255,ray);
 while(query.Proceed()) {}
 return query.CommittedStatus()==COMMITTED_TRIANGLE_HIT?0.72:1.0;
}
#endif
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
 if (any(id.xy >= OutputSize)) return;
 float4 t = Resolve(id.xy);
 NextHistory[id.xy] = RoundToHalf(max(t, 0.0));
 float3 resolved=(Flags & FLAG_HDR) != 0u ? ToneUnmap(t.rgb) / Exposure : t.rgb;
#ifdef MTB_INLINE_DXR
 resolved*=Visibility(id.xy);
#endif
 OutputColor[id.xy]=float4(resolved,1.0);
}
)MTBLSR";

#ifdef MTB_PREVIEW_DXR
inline HMODULE preview_dxc_module(){
    // Prefer the shipped compiler. Development PCs can also use their
    // installed Windows SDK. Never search the working directory or PATH.
    static const HMODULE module=[]()->HMODULE {
        if(auto local=LoadLibraryExW(L"dxcompiler.dll",nullptr,
              LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32))return local;
#if defined(_M_X64)
        PWSTR base=nullptr;
        if(FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFilesX86,0,nullptr,&base)))return nullptr;
        std::filesystem::path directory(base);CoTaskMemFree(base);
        directory/=L"Windows Kits/10/bin";
        std::error_code ec;
        std::filesystem::path newest;
        for(std::filesystem::directory_iterator it(directory,ec),end;!ec&&it!=end;it.increment(ec)){
            const auto version=it->path().filename().wstring();
            if(version.find(L"10.0.")!=0||version.find_first_not_of(L"0123456789.")!=std::wstring::npos)continue;
            const auto file=it->path()/L"x64"/L"dxcompiler.dll";
            std::error_code check;
            if(file>newest && std::filesystem::is_regular_file(file,check))newest=file;
        }
        if(!newest.empty())return LoadLibraryExW(newest.c_str(),nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
#endif
        return nullptr;
    }();
    return module;
}
#endif
inline std::vector<unsigned char> compile_preview_shader(bool rays) {
    using Microsoft::WRL::ComPtr;
    if(!rays) {
        ComPtr<ID3DBlob> code;
        if(FAILED(D3DCompile(temporal_shader,sizeof(temporal_shader)-1,"MTB LSR",nullptr,nullptr,
                            "main","cs_5_1",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,nullptr)))return {};
        const auto* first=static_cast<const unsigned char*>(code->GetBufferPointer());
        return {first,first+code->GetBufferSize()};
    }
#ifdef MTB_PREVIEW_DXR
    const auto dll=preview_dxc_module();
    if(!dll)return {};
    auto create=reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(dll,"DxcCreateInstance"));
    ComPtr<IDxcCompiler3> compiler;
    if(!create||FAILED(create(CLSID_DxcCompiler,IID_PPV_ARGS(&compiler))))return {};
    DxcBuffer input{temporal_shader,sizeof(temporal_shader)-1,DXC_CP_UTF8};
    LPCWSTR args[]={L"-E",L"main",L"-T",L"cs_6_5",L"-D",L"MTB_INLINE_DXR=1",L"-O3"};
    ComPtr<IDxcResult> result;
    if(FAILED(compiler->Compile(&input,args,7,nullptr,IID_PPV_ARGS(&result))))return {};
    HRESULT status=E_FAIL;ComPtr<IDxcBlob> blob;
    if(FAILED(result->GetStatus(&status))||FAILED(status)||FAILED(result->GetResult(&blob))||!blob)return {};
    const auto* first=static_cast<const unsigned char*>(blob->GetBufferPointer());
    return {first,first+blob->GetBufferSize()};
#else
    return {};
#endif
}
inline const std::vector<unsigned char>& preview_bytecode(bool rays){
    if(rays){static const auto rt=compile_preview_shader(true);return rt;}
    static const auto cs=compile_preview_shader(false);return cs;
}
}
