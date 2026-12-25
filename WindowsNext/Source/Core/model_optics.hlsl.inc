// Included in the model shader string. The full-screen passes share its
// camera, depth, tone mapping and sourceColor bindings.
R"hlsl(
Texture2D<float4> diffuseLightMap:register(t5);
float viewDepth(int2 xy){
 return .05/max(.00001,1-cameraDepth.Load(int3(xy,0)));
}
float3 decodeColor(float3 rgb){
 float3 mapped=pow(rgb,2.2);
 return mapped/max(1-mapped,.0001);
}
float2 spiralStep(float2 dir){
 return float2(-.737369*dir.x-.67549*dir.y,.67549*dir.x-.737369*dir.y);
}
// Burley's normalized diffusion profile. Integrating over a disk cancels
// the 1/r term. With r=10*d*u^2, the radial Jacobian is proportional to u.
// Renormalize surviving samples independently per channel to conserve DC.
float4 diffusionPS(float4 pos:SV_POSITION):SV_TARGET{
 int2 xy=int2(pos.xy);
 float4 source=sourceColor.Load(int3(xy,0));
 float4 center=diffuseLightMap.Load(int3(xy,0));
 [branch] if(center.a==0)return source;
 uint w,h;cameraDepth.GetDimensions(w,h);
 float depth=viewDepth(xy);
 float scale=scatterLength*.5*lens.x*w/depth;
 float3 total=0,weight=0;
 float2 dir=float2(1,0);
 [loop] for(int i=0;i<24;++i){
  float u=(i+.5)/24;
  float r=10*u*u;
  int2 at=clamp(xy+int2(round(dir*scale*r)),0,int2(w,h)-1);
  dir=spiralStep(dir);
  float4 tap=diffuseLightMap.Load(int3(at,0));
  float dz=(viewDepth(at)-depth)/scatterLength;
  // Scene-space distance and material ID keep light off other surfaces.
  float3 distanceRGB=sqrt(r*r+dz*dz)/float3(1,.45,.23);
  float3 k=(exp(-distanceRGB)+exp(-distanceRGB/3))*u;
  k*=tap.a==center.a?1:0;
  total+=k*tap.rgb;
  weight+=k;
 }
 float3 irradiance=total/max(weight,1e-6);
 return float4(encodeColor(irradiance+decodeColor(source.rgb)*exp2(-exposure)),source.a);
}

// Signed thin-lens circle of confusion in pixels. Foreground is negative.
// The camera uses a 36 mm short gate at 500 mm per normalized model unit.
float coc(int2 xy,float focalPixels,float limit){
 float z=viewDepth(xy);
 return clamp(focalPixels*apertureRadius*(1/focusDistance-1/z),-limit,limit);
}
float4 lensPS(float4 pos:SV_POSITION):SV_TARGET{
 int2 xy=int2(pos.xy);
 uint w,h;sourceColor.GetDimensions(w,h);
 int2 last=int2(w,h)-1;
 float limit=min(28.,min(w,h)*.035);
 float focalPixels=.5*lens.x*w;
 float4 center=sourceColor.Load(int3(xy,0));
 float own=center.a>.99?coc(xy,focalPixels,limit):0;
 // Only expand the gather for nearby defocused silhouettes. Focused
 // foreground pixels must never pick up an unrelated far surface.
 float radius=abs(own);
 [unroll] for(int j=0;j<8;++j){
  float angle=j*0.78539816;
  int2 q=clamp(xy+int2(round(float2(cos(angle),sin(angle))*limit*.35)),0,last);
  float candidate=coc(q,focalPixels,limit);
  if(sourceColor.Load(int3(q,0)).a>.99&&(candidate<0||center.a<.99))
   radius=max(radius,abs(candidate));
 }
 [branch] if(radius<.6)return center;
 float4 sum=0;
 float mass=0;
 float2 dir=float2(1,0);
 [loop] for(int i=0;i<32;++i){
  float r=radius*sqrt(i/32.);
  int2 at=clamp(xy+int2(round(dir*r)),0,last);
  dir=spiralStep(dir);
  float4 tap=sourceColor.Load(int3(at,0));
  float blur=tap.a>.99?coc(at,focalPixels,limit):0;
  float coverage=saturate(abs(blur)-r+1);
  // A farther surface cannot cover the foreground beyond its own blur.
  if(blur>own&&center.a>.99)coverage=min(coverage,saturate(abs(own)-r+1));
  if(i==0)coverage=1;
  float4 value=float4(pow(tap.rgb,2.2)*tap.a,tap.a);
  if(center.a<.99){
   // Composite the covered fraction of a defocused silhouette over the
   // original transparent background or ground shade.
   value=lerp(float4(pow(center.rgb,2.2)*center.a,center.a),value,coverage);
   coverage=1;
  }else if(tap.a<.99)coverage=saturate(abs(own)-r+1);
  sum+=value*coverage;
  mass+=coverage;
 }
 if(sum.a<.0001)return 0;
 return float4(pow(saturate(sum.rgb/sum.a),1/2.2),saturate(sum.a/mass));
}
)hlsl"
