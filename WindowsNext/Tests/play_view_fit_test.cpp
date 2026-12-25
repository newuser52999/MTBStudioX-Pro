// Where the platformer and Survival Horror windows draw their fixed-size view
// (play_view_fit.hpp): the picture fills the window side that limits it with
// no black seam, keeps the view's shape to within a pixel, is centred, and the
// picture plus bars cover the window exactly once. Minimised windows, broken
// sizes and very large windows give a safe answer.
#include "../Source/AppShell/play_view_fit.hpp"
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace pw=mtb::app::play_window;
#define CHECK(n,cond) do{ if(!(cond)){std::printf("play view fit check %d failed\n",n);return n;} }while(0)

static int width(const pw::ViewRect& r){return r.right-r.left;}
static int height(const pw::ViewRect& r){return r.bottom-r.top;}

// Every pixel of the client area is covered by exactly one of picture/bars.
static bool tiles(const pw::ViewFit& f,int cw,int ch){
    std::vector<unsigned char> hits(std::size_t(cw)*ch,0);
    auto paint=[&](const pw::ViewRect& r){
        if(pw::empty(r))return true;
        if(r.left<0||r.top<0||r.right>cw||r.bottom>ch)return false;
        for(int y=r.top;y<r.bottom;++y)for(int x=r.left;x<r.right;++x)++hits[std::size_t(y)*cw+x];
        return true;
    };
    if(!paint(f.picture))return false;
    for(const auto& b:f.bars)if(!paint(b))return false;
    for(auto h:hits)if(h!=1)return false;
    return true;
}

// The fitting side matches the window; the other is the exact scaled size
// rounded down; the picture is centred to within half a pixel.
static bool good_fit(const pw::ViewFit& f,int cw,int ch,int vw,int vh){
    const int w=width(f.picture),h=height(f.picture);
    if(w<=0||h<=0||w>cw||h>ch)return false;
    const long long wide=1ll*cw*vh,tall=1ll*ch*vw;
    if(wide<=tall){ if(w!=cw||h!=int(wide/vw))return false; }
    else          { if(h!=ch||w!=int(tall/vh))return false; }
    return f.picture.left==(cw-w)/2&&f.picture.top==(ch-h)/2;
}

int main(){
    // The platformer view is 640x360. A 1280x720 window is an exact 2x.
    auto f=pw::fit_view(1280,720,640,360);
    CHECK(1,f.picture.left==0&&f.picture.top==0&&f.picture.right==1280&&f.picture.bottom==720);
    for(const auto& b:f.bars)CHECK(2,pw::empty(b));

    // The old floating-point scale gave 387x217 here: a black strip along the
    // bottom and right. Height limits, so the picture must be 218 tall.
    f=pw::fit_view(388,218,640,360);
    CHECK(3,height(f.picture)==218&&width(f.picture)==387);
    CHECK(4,f.picture.top==0&&f.picture.bottom==218);
    CHECK(5,tiles(f,388,218));

    // Wider than the view: bars left and right only, picture full height.
    f=pw::fit_view(1920,720,640,360);
    CHECK(6,f.picture.left==320&&f.picture.right==1600&&height(f.picture)==720);
    CHECK(7,pw::empty(f.bars[0])&&pw::empty(f.bars[1])&&width(f.bars[2])==320&&width(f.bars[3])==320);
    // Taller: bars above and below only, picture full width.
    f=pw::fit_view(640,600,640,360);
    CHECK(8,f.picture.top==120&&f.picture.bottom==480&&width(f.picture)==640);
    CHECK(9,height(f.bars[0])==120&&height(f.bars[1])==120&&pw::empty(f.bars[2])&&pw::empty(f.bars[3]));
    // An odd leftover: the extra pixel goes below / right, still tiled.
    f=pw::fit_view(641,360,640,360);
    CHECK(10,f.picture.left==0&&f.picture.right==640&&width(f.bars[3])==1&&tiles(f,641,360));

    // Every small window for both play views (the Survival Horror view is not
    // 16:9) and a few odd ones: exact fit and exact tiling.
    const int views[][2]={{640,360},{560,440},{3,7},{1,1},{1000,1}};
    for(const auto& v:views)
        for(int cw=1;cw<=90;++cw)for(int ch=1;ch<=90;++ch){
            f=pw::fit_view(cw,ch,v[0],v[1]);
            if(!pw::empty(f.picture))CHECK(11,good_fit(f,cw,ch,v[0],v[1]));
            CHECK(12,tiles(f,cw,ch));
        }
    // Sweep common sizes with the 640x360 view (the old seam showed in
    // about one window size in 25): exact fit every time.
    for(int cw=200;cw<=2600;cw+=7)for(int ch=150;ch<=1500;ch+=11){
        f=pw::fit_view(cw,ch,640,360);
        CHECK(13,good_fit(f,cw,ch,640,360));
        int bar_pixels=0;
        for(const auto& b:f.bars)if(!pw::empty(b))bar_pixels+=width(b)*height(b);
        CHECK(14,bar_pixels+width(f.picture)*height(f.picture)==cw*ch);
    }

    // A view far wider than a tiny window can scale to zero height: no
    // picture, and a bar covers everything (nothing left unpainted).
    f=pw::fit_view(10,10,1000,1);
    CHECK(15,pw::empty(f.picture)&&tiles(f,10,10));

    // Minimised (0x0), one side zero, negative sizes, a broken view size:
    // no picture and one bar over whatever client area exists.
    const int bad[][4]={{0,0,640,360},{0,500,640,360},{500,0,640,360},
                        {-5,300,640,360},{300,-1,640,360},{300,200,0,360},
                        {300,200,640,0},{300,200,-640,360},{300,200,640,-1},
                        {INT_MIN,INT_MIN,640,360}};
    for(const auto& b:bad){
        f=pw::fit_view(b[0],b[1],b[2],b[3]);
        CHECK(16,pw::empty(f.picture));
        const int cw=b[0]>0?b[0]:0,ch=b[1]>0?b[1]:0;
        CHECK(17,f.bars[0].left==0&&f.bars[0].top==0&&f.bars[0].right==cw&&f.bars[0].bottom==ch);
        CHECK(18,pw::empty(f.bars[1])&&pw::empty(f.bars[2])&&pw::empty(f.bars[3]));
    }

    // Very large windows and views do not overflow (64-bit products).
    f=pw::fit_view(INT_MAX,INT_MAX,640,360);
    CHECK(19,width(f.picture)==INT_MAX&&f.picture.left==0&&f.picture.top>0);
    CHECK(20,f.picture.bottom<=INT_MAX&&height(f.picture)==int(1ll*INT_MAX*360/640));
    f=pw::fit_view(1920,1080,INT_MAX,INT_MAX);
    CHECK(21,width(f.picture)==1080&&height(f.picture)==1080&&f.picture.left==420);
    f=pw::fit_view(1920,1080,INT_MAX,1);
    CHECK(22,pw::empty(f.picture));

    // Random sizes: always tiles a small window, always fits exactly.
    std::srand(1234);
    for(int i=0;i<4000;++i){
        const int cw=1+std::rand()%160,ch=1+std::rand()%160,vw=1+std::rand()%2000,vh=1+std::rand()%2000;
        f=pw::fit_view(cw,ch,vw,vh);
        CHECK(23,tiles(f,cw,ch));
        if(!pw::empty(f.picture))CHECK(24,good_fit(f,cw,ch,vw,vh));
    }
    std::puts("play view fit test passed");
    return 0;
}
