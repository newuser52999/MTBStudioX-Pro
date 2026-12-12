Texture2D<float4> InputImage : register(t0);
RWTexture2D<float4> OutputImage : register(u0);
cbuffer ResizeConstants : register(b0) { uint2 SourceSize; uint2 TargetSize; };
[numthreads(8,8,1)]
void main(uint3 id : SV_DispatchThreadID) {
 if(any(id.xy >= TargetSize) || any(SourceSize == 0) || any(TargetSize == 0)) return;
 float2 p = clamp((float2(id.xy)+0.5)*float2(SourceSize)/float2(TargetSize)-0.5, float2(0,0),float2(SourceSize-1));
 uint2 lo = uint2(floor(p));
 uint2 hi = min(lo+1,SourceSize-1);
 float2 f = frac(p);
 float4 a = lerp(InputImage.Load(int3(lo,0)),InputImage.Load(int3(hi.x,lo.y,0)),f.x);
 float4 b = lerp(InputImage.Load(int3(lo.x,hi.y,0)),InputImage.Load(int3(hi,0)),f.x);
 OutputImage[id.xy] = lerp(a,b,f.y);
}
