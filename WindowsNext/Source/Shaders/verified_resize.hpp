#pragma once

// Compile only this embedded program. Neither HTTP responses, saved
// records nor model output can supply HLSL, compiler arguments or paths.
namespace mtb::gpu_shader {
inline constexpr char program[]=R"HLSL(
Texture2D<float4> InputImage : register(t0);
RWTexture2D<float4> OutputImage : register(u0);
cbuffer Sizes : register(b0) {
    uint2 SourceSize;
    uint2 TargetSize;
    uint2 CellSize;
    uint2 Footprint;
};

uint4 readPixel(uint2 p) {
    return (uint4)round(InputImage.Load(int3(p,0))*255.0);
}
uint4 associate(uint4 p) {
    return uint4(p.rgb*p.a,p.a);
}
void emitPixel(uint2 p,uint4 total,uint denominator) {
    uint3 rgb=(total.rgb+total.a/2)/max(total.a,1u);
    OutputImage[p]=float4(rgb,(total.a+denominator/2)/denominator)/255.0;
}

// Integrate exact intersections of pixels on the reduced integer lattice.
[numthreads(8,8,1)]
void areaCS(uint3 id:SV_DispatchThreadID) {
    if(any(id.xy>=TargetSize))return;
    uint2 lo=id.xy*Footprint,hi=lo+Footprint;
    uint2 first=lo/CellSize;
    uint4 sum=0;
    [loop] for(uint y=first.y;y*CellSize.y<hi.y;++y) {
        uint dy=min(hi.y,(y+1)*CellSize.y)-max(lo.y,y*CellSize.y);
        [loop] for(uint x=first.x;x*CellSize.x<hi.x;++x) {
            uint dx=min(hi.x,(x+1)*CellSize.x)-max(lo.x,x*CellSize.x);
            sum+=associate(readPixel(uint2(x,y)))*(dx*dy);
        }
    }
    emitPixel(id.xy,sum,Footprint.x*Footprint.y);
}

[numthreads(8,8,1)]
void directCS(uint3 id:SV_DispatchThreadID) {
    if(any(id.xy>=TargetSize))return;
    uint2 p=id.xy/2;
    uint2 q=(uint2)clamp(int2(p)+int2(id.xy%2)*2-1,int2(0,0),int2(SourceSize)-1);
    uint4 sum=associate(readPixel(p))*9+associate(readPixel(uint2(p.x,q.y)))*3+
              associate(readPixel(uint2(q.x,p.y)))*3+associate(readPixel(q));
    emitPixel(id.xy,sum,16);
}

// The output group touches half as many source pixels on each axis,
// with one extra texel on each side. The two reviewed layouts use
// either 36 input loads for 64 outputs or 60 for 128 outputs.
#define STRIDE (GROUP_WIDTH/2+2)
// All lanes reach the barrier, even on partial groups at image edges.
groupshared uint4 tile[STRIDE*6];
[numthreads(GROUP_WIDTH,8,1)]
void tiledCS(uint3 id:SV_DispatchThreadID,uint3 group:SV_GroupID,
             uint3 local:SV_GroupThreadID,uint lane:SV_GroupIndex) {
    if(lane<STRIDE*6) {
        int2 texel=int2(group.xy)*int2(GROUP_WIDTH/2,4)+int2(lane%STRIDE,lane/STRIDE)-1;
        tile[lane]=associate(readPixel((uint2)clamp(texel,int2(0,0),int2(SourceSize)-1)));
    }
    GroupMemoryBarrierWithGroupSync();
    if(any(id.xy>=TargetSize))return;
    int center=1+int(local.x/2)+STRIDE*(1+int(local.y/2));
    int dx=(local.x&1)?1:-1;
    int dy=(local.y&1)?STRIDE:-STRIDE;
    uint4 sum=tile[center]*9+tile[center+dx]*3+tile[center+dy]*3+tile[center+dx+dy];
    emitPixel(id.xy,sum,16);
}

// A half-size footprint always consists of four whole pixels.
[numthreads(8,8,1)]
void halfCS(uint3 id:SV_DispatchThreadID) {
    if(any(id.xy>=TargetSize))return;
    uint2 p=id.xy*2;
    uint4 sum=associate(readPixel(p))+associate(readPixel(p+uint2(1,0)))+
              associate(readPixel(p+uint2(0,1)))+associate(readPixel(p+uint2(1,1)));
    emitPixel(id.xy,sum,4);
}

// One lane writes the four 2x pixels around an input texel. Reuse the
// nine values in registers without cross-lane synchronization.
[numthreads(8,8,1)]
void quadCS(uint3 id:SV_DispatchThreadID) {
    if(any(id.xy>=SourceSize))return;
    uint2 p=id.xy;
    uint2 a=max(p,uint2(1,1))-1;
    uint2 b=min(p+1,SourceSize-1);
    uint4 mid=associate(readPixel(p))*9;
    uint4 west=associate(readPixel(uint2(a.x,p.y)))*3;
    uint4 east=associate(readPixel(uint2(b.x,p.y)))*3;
    uint4 north=associate(readPixel(uint2(p.x,a.y)))*3;
    uint4 south=associate(readPixel(uint2(p.x,b.y)))*3;
    emitPixel(p*2,mid+west+north+associate(readPixel(a)),16);
    emitPixel(p*2+uint2(1,0),mid+east+north+associate(readPixel(uint2(b.x,a.y))),16);
    emitPixel(p*2+uint2(0,1),mid+west+south+associate(readPixel(uint2(a.x,b.y))),16);
    emitPixel(p*2+1,mid+east+south+associate(readPixel(b)),16);
}
)HLSL";
}
