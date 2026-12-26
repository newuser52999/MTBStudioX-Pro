#pragma once
// Where a play window draws its fixed-size view: as large as fits, centred,
// with black bars filling the rest. No <windows.h>, so it is tested anywhere.
//
// Integer arithmetic on purpose. The earlier floating-point scale truncated
// 360 * (218 / 360.0) to 217, leaving a one-pixel black strip along the
// fitting edge for many window sizes. Here the fitting side always equals the
// window side exactly, and the other side is rounded down so it never spills.
#include <array>
#include <cstdint>

namespace mtb::app::play_window {
struct ViewRect { int left=0, top=0, right=0, bottom=0; };

struct ViewFit {
    ViewRect picture;              // where the scaled view goes; empty if none
    std::array<ViewRect,4> bars;   // above, below, left, right; may be empty
};

// client_w/h: the window's client size; view_w/h: the view's own size.
// A zero or negative size anywhere gives an empty picture and a bar over the
// whole client area (a minimised window, or a view that failed to size).
inline ViewFit fit_view(int client_w,int client_h,int view_w,int view_h){
    ViewFit fit;
    const int cw=client_w>0?client_w:0, ch=client_h>0?client_h:0;
    if(cw==0||ch==0||view_w<=0||view_h<=0){
        fit.bars[0]={0,0,cw,ch};
        return fit;
    }
    const std::int64_t wide=std::int64_t(cw)*view_h, tall=std::int64_t(ch)*view_w;
    int w=cw, h=ch;
    if(wide<=tall) h=static_cast<int>(wide/view_w);   // width fits: full width
    else           w=static_cast<int>(tall/view_h);   // height fits: full height
    const int x=(cw-w)/2, y=(ch-h)/2;
    fit.picture={x,y,x+w,y+h};
    fit.bars={ViewRect{0,0,cw,y},ViewRect{0,y+h,cw,ch},
              ViewRect{0,y,x,y+h},ViewRect{x+w,y,cw,y+h}};
    return fit;
}

inline bool empty(const ViewRect& r){return r.right<=r.left||r.bottom<=r.top;}
}
