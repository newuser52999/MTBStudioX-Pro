#include "../Source/AppShell/subtitle_overlay.hpp"
#include <cassert>
#include <cstdio>
#include <stdexcept>

using mtb::RgbaImage;
using mtb::app::SubtitleOverlay;
using mtb::app::TextMask;
namespace so=mtb::app::subtitle_overlay;

static RgbaImage solid(unsigned w,unsigned h,std::uint8_t r,std::uint8_t g,std::uint8_t b){
 RgbaImage image{w,h,{}};
 image.pixels.resize(std::size_t(w)*h*4u);
 for(std::size_t i=0;i<image.pixels.size();i+=4){image.pixels[i]=r;image.pixels[i+1]=g;image.pixels[i+2]=b;image.pixels[i+3]=255;}
 return image;
}
static const std::uint8_t* px(const RgbaImage& image,unsigned x,unsigned y){return image.pixels.data()+(std::size_t(y)*image.width+x)*4u;}

// Fake rasterizer: one full-coverage block per character, font_px square,
// wrapped at max_width. Counts calls and records the limits it was given.
struct Fake {
 int calls=0;unsigned last_width=0,last_height=0,last_font=0;bool fail=false,throws=false,bad=false;
 bool operator()(const std::wstring& text,unsigned max_width,unsigned max_height,unsigned font,TextMask& out){
  ++calls;last_width=max_width;last_height=max_height;last_font=font;
  if(throws)throw std::runtime_error("font");
  if(fail)return false;
  if(bad){out.width=4;out.height=4;out.coverage.resize(3);return true;}   // wrong size
  const unsigned per_line=std::max(1u,max_width/font);
  const unsigned chars=static_cast<unsigned>(text.size());
  const unsigned lines=(chars+per_line-1)/per_line;
  out.width=std::min(chars,per_line)*font;out.height=std::min(lines*font,max_height);
  out.coverage.assign(std::size_t(out.width)*out.height,255);
  return true;
 }
};

int main(){
 // Sizing follows the picture height and stays in bounds.
 assert(so::font_px(64)==10&&so::font_px(1080)==67&&so::font_px(4320)==96);
 assert(so::max_text_height(1080)==432&&so::max_text_height(1)==1);
 assert(so::max_text_width(1920,1080)==1920-4*27);
 assert(so::max_text_width(4,400)==4);   // narrower than the margins: whole width

 // Placement: centred, near the bottom, inside the picture.
 {
  TextMask mask{100,20,std::vector<std::uint8_t>(2000,255)};
  so::Placement p;
  assert(so::place(640,360,mask,p));
  const unsigned m=so::margin_px(360);
  assert(p.text_w==100&&p.text_h==20&&p.band_w==100+2*m&&p.band_h==20+2*m);
  assert(p.band_x==(640-p.band_w)/2&&p.band_y+p.band_h+m==360);
  assert(p.text_x==p.band_x+m&&p.text_y==p.band_y+m);
  // A mask bigger than the picture is clipped to it.
  TextMask huge{1000,500,std::vector<std::uint8_t>(500000,255)};
  assert(so::place(64,64,huge,p));
  assert(p.band_x==0&&p.band_y==0&&p.band_w==64&&p.band_h==64&&p.text_w==64&&p.text_h==64);
  // Broken masks and empty pictures are refused.
  TextMask broken{10,10,std::vector<std::uint8_t>(99,255)};
  assert(!so::place(64,64,broken,p)&&!so::place(0,64,mask,p)&&!so::place(64,64,TextMask{},p));
 }

 // Composite: band darkens, text is white, outside the band untouched.
 {
  const auto frame=solid(200,100,200,100,50);
  TextMask mask{20,10,std::vector<std::uint8_t>(200,0)};
  for(unsigned x=0;x<10;++x)for(unsigned y=0;y<10;++y)mask.coverage[y*20+x]=255;   // left half solid
  mask.coverage[5*20+15]=128;                                                        // one half-covered pixel
  RgbaImage out;
  assert(so::composite(frame,mask,out));
  assert(out.width==200&&out.height==100&&out.pixels.size()==frame.pixels.size());
  so::Placement p;so::place(200,100,mask,p);
  // Top-left corner: untouched.
  assert(px(out,0,0)[0]==200&&px(out,0,0)[1]==100&&px(out,0,0)[2]==50&&px(out,0,0)[3]==255);
  // Band, no text: darkened by band_alpha.
  const unsigned keep=255-so::band_alpha;
  const auto* band=px(out,p.band_x,p.band_y);
  assert(band[0]==(200*keep+127)/255&&band[1]==(100*keep+127)/255&&band[2]==(50*keep+127)/255&&band[3]==255);
  // Full coverage: white.
  const auto* text=px(out,p.text_x+2,p.text_y+2);
  assert(text[0]==255&&text[1]==255&&text[2]==255);
  // Half coverage: halfway between the darkened band and white.
  const auto* half=px(out,p.text_x+15,p.text_y+5);
  const unsigned dark=(200*keep+127)/255;
  assert(half[0]==(dark*127+255*128+127)/255);
  // No coverage inside the text box: band colour.
  assert(px(out,p.text_x+12,p.text_y+1)[0]==dark);
  // The input frame is unchanged.
  assert(px(frame,p.text_x+2,p.text_y+2)[0]==200);
  // Broken frames are refused.
  RgbaImage broken=frame;broken.pixels.pop_back();
  assert(!so::composite(broken,mask,out)&&!so::composite(RgbaImage{},mask,out));
 }

 // A clipped mask keeps its bottom (last) lines.
 {
  const auto frame=solid(16,16,0,0,0);
  TextMask tall{16,40,std::vector<std::uint8_t>(640,0)};
  for(unsigned x=0;x<16;++x)tall.coverage[39*16+x]=255;   // only the last row has text
  RgbaImage out;
  assert(so::composite(frame,tall,out));
  assert(px(out,8,15)[0]==255);
 }

 // SubtitleOverlay: no text returns the frame itself.
 {
  SubtitleOverlay overlay;Fake fake;
  const auto frame=solid(320,180,10,20,30);
  const auto r0=overlay.revision();
  const auto& a=overlay.apply(frame,1,L"",fake);
  assert(&a==&frame&&fake.calls==0&&!overlay.drawing());
  const auto r1=overlay.revision();assert(r1!=r0);
  // Same frame, same revision: nothing changes.
  assert(&overlay.apply(frame,1,L"  \r\n",fake)==&frame&&overlay.revision()==r1);
  // New frame revision: revision moves so the preview uploads again.
  overlay.apply(frame,2,L"",fake);
  const auto r2=overlay.revision();assert(r2!=r1);

  // Text: a new picture with the text on it.
  const auto& b=overlay.apply(frame,2,L"Hello",fake);
  assert(&b!=&frame&&overlay.drawing()&&fake.calls==1);
  assert(fake.last_font==so::font_px(180)&&fake.last_width==so::max_text_width(320,180)&&fake.last_height==so::max_text_height(180));
  assert(b.width==320&&b.height==180&&b.pixels!=frame.pixels);
  const auto r3=overlay.revision();assert(r3!=r2);
  // Same frame, same text: cached, no rasterize, same revision.
  assert(&overlay.apply(frame,2,L"Hello",fake)==&b&&fake.calls==1&&overlay.revision()==r3);
  const auto first_pixels=b.pixels;
  // New video frame, same text: composited again, mask reused.
  auto next=solid(320,180,90,90,90);
  const auto& c=overlay.apply(next,3,L"Hello",fake);
  assert(fake.calls==1&&overlay.revision()!=r3&&c.pixels!=first_pixels);
  // The unchanged pixel outside the band comes from the new frame.
  assert(px(c,0,0)[0]==90);
  const auto r4=overlay.revision();
  // Different text: rasterized again.
  overlay.apply(next,3,L"Hello there",fake);
  assert(fake.calls==2&&overlay.revision()!=r4);
  // Different picture size: rasterized again with the new limits.
  const auto big=solid(1920,1080,0,0,0);
  overlay.apply(big,4,L"Hello there",fake);
  assert(fake.calls==3&&fake.last_font==so::font_px(1080)&&fake.last_width==so::max_text_width(1920,1080));
  // Text goes away: the frame itself again.
  const auto r5=overlay.revision();
  assert(&overlay.apply(big,4,L"",fake)==&big&&!overlay.drawing()&&overlay.revision()!=r5);
  // Comes back with the same text and size: the kept mask is used.
  overlay.apply(big,4,L"Hello there",fake);
  assert(fake.calls==3&&overlay.drawing());
  // reset() forgets everything.
  const auto r6=overlay.revision();
  overlay.reset();
  assert(overlay.revision()!=r6&&!overlay.drawing());
  overlay.apply(big,4,L"Hello there",fake);
  assert(fake.calls==4);
 }

 // Rasterizer failure, exception or a broken mask: show the plain frame,
 // and do not ask again until the text or size changes.
 for(int mode=0;mode<3;++mode){
  SubtitleOverlay overlay;Fake fake;
  fake.fail=mode==0;fake.throws=mode==1;fake.bad=mode==2;
  const auto frame=solid(64,64,1,2,3);
  assert(&overlay.apply(frame,1,L"Line",fake)==&frame&&fake.calls==1&&!overlay.drawing());
  const auto r=overlay.revision();
  assert(&overlay.apply(frame,1,L"Line",fake)==&frame&&fake.calls==1&&overlay.revision()==r);
  overlay.apply(frame,2,L"Line",fake);
  assert(fake.calls==1&&overlay.revision()!=r);   // new frame still refreshes the picture
  fake.fail=fake.throws=fake.bad=false;
  assert(&overlay.apply(frame,2,L"Line 2",fake)!=&frame&&fake.calls==2&&overlay.drawing());
 }

 // Broken frames and over-long text are shown as they are.
 {
  SubtitleOverlay overlay;Fake fake;
  RgbaImage broken=solid(8,8,0,0,0);broken.pixels.resize(10);
  assert(&overlay.apply(broken,1,L"Hi",fake)==&broken&&fake.calls==0);
  const RgbaImage empty;
  assert(&overlay.apply(empty,1,L"Hi",fake)==&empty&&fake.calls==0);
  const auto frame=solid(64,64,0,0,0);
  assert(&overlay.apply(frame,1,std::wstring(so::max_text+1,L'x'),fake)==&frame&&fake.calls==0);
 }

#ifdef _WIN32
 // The real GDI rasterizer: some coverage, inside the limits, wraps long text.
 {
  TextMask mask;
  assert(mtb::app::gdi_text_mask(L"Hello, subtitles",400,200,24,mask));
  assert(so::valid(mask)&&mask.width<=400&&mask.height<=200&&mask.height>=12);
  bool any=false;for(auto c:mask.coverage)any=any||c>0;
  assert(any);
  TextMask narrow;
  assert(mtb::app::gdi_text_mask(L"one two three four five six seven eight",80,400,16,narrow));
  assert(narrow.width<=80&&narrow.height>mask.height/2);   // several lines
  TextMask clipped;
  assert(mtb::app::gdi_text_mask(L"one two three four five six seven eight",80,20,16,clipped));
  assert(clipped.height==20);
  TextMask none;
  assert(!mtb::app::gdi_text_mask(L"",80,20,16,none)&&!mtb::app::gdi_text_mask(L"x",0,20,16,none));
  // Through the overlay on a 64x64 picture like the test MP4.
  SubtitleOverlay overlay;
  const auto frame=solid(64,64,0,128,0);
  const auto& shown=overlay.apply(frame,1,L"Self-test line",mtb::app::gdi_text_mask);
  assert(&shown!=&frame&&overlay.drawing()&&shown.pixels!=frame.pixels);
 }
#endif
 std::puts("subtitle_overlay_test passed");
 return 0;
}
