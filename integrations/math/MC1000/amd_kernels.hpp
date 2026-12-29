#pragma once
namespace mtb::math::mc1000 {
inline constexpr char image_source[] = R"CLC(
/* Split exact pixel-centre coordinates into a texel and a fractional part.
   The 16384 dimension limit keeps every unsigned numerator in range. */
inline uint coord(uint i, uint n, uint m, float *frac) {
    uint top = max((2u*i+1u)*n, m) - m;
    uint denom = 2u*m;
    *frac = (float)(top % denom)/(float)denom;
    return top / denom;
}
__kernel void resize_rgba(__global const uchar4 *src, __global uchar4 *dst,
                          uint w, uint h, uint dw, uint dh) {
    uint x = get_global_id(0), y = get_global_id(1);
    float tx, ty;
    uint a = coord(x,w,dw,&tx), b = coord(y,h,dh,&ty);
    uint c = min(a+1,w-1), d = min(b+1,h-1);
    float4 top = mix(convert_float4(src[b*w+a]),convert_float4(src[b*w+c]),tx);
    float4 bot = mix(convert_float4(src[d*w+a]),convert_float4(src[d*w+c]),tx);
    dst[y*dw+x] = convert_uchar4_sat_rtz(mix(top,bot,ty)+0.5f);
}
)CLC";

inline constexpr char vector_source[] = R"CLC(
#pragma OPENCL EXTENSION cl_khr_fp64 : enable
#pragma OPENCL FP_CONTRACT OFF
// Match the MC1000 hm_aml::dot3 operation order.
inline double hm_sum_error(double x,double y,double sum) {
    return fabs(x)>=fabs(y) ? (x-sum)+y : (y-sum)+x;
}
inline double hm_dot3(double3 a,double3 b) {
    double3 p=a*b;
    if (!all(isfinite(p))) return fma(a.x,b.x,fma(a.y,b.y,p.z));
    double second=p.y, last=p.z, pair=p.x+second;
    if (!isfinite(pair)) {
        second=p.z;
        last=p.y;
        pair=p.x+second;
        if (!isfinite(pair)) return pair;
    }
    double total=pair+last;
    if (!isfinite(total)) return total;
    double3 err=fma(a,b,-p);
    double products=(err.x+err.y)+err.z;
    double additions=hm_sum_error(p.x,second,pair)+hm_sum_error(pair,last,total);
    return total+(products+additions);
}
__kernel void project_normals(__global const double *src, __global double *dst,
                              double ax, double ay, double az) {
    size_t i = get_global_id(0);
    double3 v = vload3(i,src);
    double3 n = (double3)(0.);
    double value = 0.;
    double status = 1.; // InvalidInput
    if (all(isfinite(v))) {
        // Match normalize() when the raw length would underflow or overflow.
        double scale = fmax(fabs(v.x), fmax(fabs(v.y), fabs(v.z)));
        if (scale > 0. && (scale < DBL_MIN || scale > DBL_MAX / 2.))
            v /= scale;
        double len = hypot(hypot(v.x,v.y),v.z);
        if (!isfinite(len)) status = 3.; // Overflow
        else if (len == 0.) status = 2.; // Degenerate
        else {
            n = v / len;
            if (isfinite(ax) && isfinite(ay) && isfinite(az)) {
                value = hm_dot3(n,(double3)(ax,ay,az));
                status = isfinite(value) ? 0. : 3.;
                if (status != 0.) value = 0.;
            }
        }
    }
    vstore3(n,0,dst+5*i);
    dst[5*i+3] = value;
    dst[5*i+4] = status;
}
)CLC";
} // namespace mtb::math::mc1000
