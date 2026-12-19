#pragma once
// Subtitles and dialogue lines drawn on the timeline picture itself.
//
// The viewport shows one RGBA picture (TimelineViewport::frame()). Captions
// used to appear only in the text box under the timeline; this puts them on
// the picture: a translucent dark band near the bottom with the text in white,
// centred, wrapped to the picture's width.
//
// The text is turned into a coverage mask by a rasterizer passed in by the
// caller (GDI on Windows, see gdi_text_mask below; a fake in the test). The
// rest has no Windows headers, so subtitle_overlay_test runs anywhere.
//
// SubtitleOverlay keeps the last composited picture and the last mask, so the
// rasterizer only runs when the text or the picture size changes and the
// composite only when the picture or the text changes. revision() changes
// exactly when the returned picture changes; the DX12 preview uploads again
// when it does.
#include "../Core/rgba_image.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef _MSC_VER
#pragma comment(lib,"gdi32.lib")
#endif
#endif

namespace mtb::app {

// Text coverage, one byte per pixel (0 empty, 255 full).
struct TextMask {unsigned width=0,height=0;std::vector<std::uint8_t> coverage;};

namespace subtitle_overlay {

inline constexpr std::size_t max_text=4096;          // same as the caption box
inline constexpr unsigned max_side=16384;            // larger pictures are left alone
inline constexpr std::uint8_t band_alpha=160;        // dark band behind the text

inline bool valid(const RgbaImage& image){
 if(image.width==0||image.height==0||image.width>max_side||image.height>max_side)return false;
 return image.pixels.size()==std::size_t(image.width)*image.height*4u;
}
inline bool valid(const TextMask& mask){
 if(mask.width==0||mask.height==0||mask.width>max_side||mask.height>max_side)return false;
 return mask.coverage.size()==std::size_t(mask.width)*mask.height;
}
// Text height for a picture: a sixteenth of its height, 10 to 96 pixels.
inline unsigned font_px(unsigned picture_height){return std::clamp(picture_height/16u,10u,96u);}
// Space kept clear around the band and between band and text.
inline unsigned margin_px(unsigned picture_height){return std::max(2u,picture_height/40u);}
// Widest the text may be laid out: the picture less a margin on each side.
inline unsigned max_text_width(unsigned picture_width,unsigned picture_height){
 const unsigned m=margin_px(picture_height)*2u;   // band margin and padding
 return picture_width>2u*m?picture_width-2u*m:picture_width;
}
// Tallest the text may be: two fifths of the picture.
inline unsigned max_text_height(unsigned picture_height){return std::max(1u,picture_height*2u/5u);}

inline bool blank(const std::wstring& text){
 for(wchar_t c:text)if(c!=L' '&&c!=L'\t'&&c!=L'\r'&&c!=L'\n')return false;
 return true;
}

// Where the text and its band sit on the picture. Everything is inside the
// picture; a mask larger than the picture is clipped on the right and top.
struct Placement {unsigned band_x=0,band_y=0,band_w=0,band_h=0,text_x=0,text_y=0,text_w=0,text_h=0;};
inline bool place(unsigned picture_width,unsigned picture_height,const TextMask& mask,Placement& out){
 if(!picture_width||!picture_height||!valid(mask))return false;
 const unsigned margin=margin_px(picture_height),pad=margin;
 Placement p;
 p.text_w=std::min(mask.width,picture_width);
 p.text_h=std::min(mask.height,picture_height);
 // Band: text plus padding, inside the picture.
 p.band_w=std::min(picture_width,p.text_w+2u*pad);
 p.band_h=std::min(picture_height,p.text_h+2u*pad);
 p.band_x=(picture_width-p.band_w)/2u;
 const unsigned bottom_room=picture_height-p.band_h;
 p.band_y=bottom_room>margin?bottom_room-margin:0u;
 p.text_x=p.band_x+(p.band_w-p.text_w)/2u;
 p.text_y=p.band_y+(p.band_h-p.text_h)/2u;
 out=p;return true;
}

// out = picture with the band and text drawn on it. out may not alias picture.
inline bool composite(const RgbaImage& picture,const TextMask& mask,RgbaImage& out){
 Placement p;
 if(!valid(picture)||!place(picture.width,picture.height,mask,p))return false;
 out.width=picture.width;out.height=picture.height;
 out.pixels.assign(picture.pixels.begin(),picture.pixels.end());
 const unsigned keep=255u-band_alpha;
 for(unsigned y=p.band_y;y<p.band_y+p.band_h;++y){
  auto* row=out.pixels.data()+(std::size_t(y)*out.width+p.band_x)*4u;
  for(unsigned x=0;x<p.band_w;++x,row+=4)
   for(int c=0;c<3;++c)row[c]=static_cast<std::uint8_t>((row[c]*keep+127u)/255u);
 }
 // A mask clipped by the picture keeps its bottom rows (the last lines).
 const unsigned skip_rows=mask.height-p.text_h;
 const unsigned skip_cols=(mask.width-p.text_w)/2u;
 for(unsigned y=0;y<p.text_h;++y){
  const auto* cov=mask.coverage.data()+std::size_t(y+skip_rows)*mask.width+skip_cols;
  auto* row=out.pixels.data()+(std::size_t(p.text_y+y)*out.width+p.text_x)*4u;
  for(unsigned x=0;x<p.text_w;++x,row+=4){
   const unsigned a=cov[x];
   if(!a)continue;
   for(int c=0;c<3;++c)row[c]=static_cast<std::uint8_t>((row[c]*(255u-a)+255u*a+127u)/255u);
   row[3]=std::max<std::uint8_t>(row[3],static_cast<std::uint8_t>(a));
  }
 }
 return true;
}

} // namespace subtitle_overlay

class SubtitleOverlay {
 RgbaImage composed_;
 TextMask mask_;
 std::wstring mask_text_,shown_text_;
 unsigned mask_w_=0,mask_h_=0;
 bool mask_ok_=false,composed_ok_=false;
 std::uint64_t frame_revision_=0,revision_=1;
 const RgbaImage* last_=nullptr;
 void changed(const RgbaImage* now){++revision_;last_=now;}
public:
 // The picture to show: the frame itself when there is no text (or it
 // cannot be drawn), otherwise the frame with the text on it.
 // rasterize(text,max_width,max_height,font_px,mask) -> bool.
 template<class Rasterize>
 const RgbaImage& apply(const RgbaImage& frame,std::uint64_t frame_revision,const std::wstring& text,Rasterize&& rasterize){
  namespace so=subtitle_overlay;
  if(so::blank(text)||text.size()>so::max_text||!so::valid(frame)){
   if(last_!=&frame||frame_revision!=frame_revision_){frame_revision_=frame_revision;changed(&frame);}
   shown_text_.clear();composed_ok_=false;
   return frame;
  }
  const bool size_changed=frame.width!=mask_w_||frame.height!=mask_h_;
  if(size_changed||text!=mask_text_){
   mask_text_=text;mask_w_=frame.width;mask_h_=frame.height;
   TextMask fresh;
   try{
    mask_ok_=rasterize(text,so::max_text_width(frame.width,frame.height),so::max_text_height(frame.height),so::font_px(frame.height),fresh)&&so::valid(fresh);
   }catch(...){mask_ok_=false;}
   mask_=mask_ok_?std::move(fresh):TextMask{};
   composed_ok_=false;
  }
  if(!mask_ok_){
   if(last_!=&frame||frame_revision!=frame_revision_){frame_revision_=frame_revision;changed(&frame);}
   shown_text_.clear();
   return frame;
  }
  if(!composed_ok_||frame_revision!=frame_revision_||text!=shown_text_){
   composed_ok_=so::composite(frame,mask_,composed_);
   frame_revision_=frame_revision;shown_text_=text;
   if(!composed_ok_){if(last_!=&frame)changed(&frame);return frame;}
   changed(&composed_);
  }
  return composed_;
 }
 // Changes whenever apply() returns a different picture (or the same
 // object with different pixels).
 std::uint64_t revision()const{return revision_;}
 bool drawing()const{return composed_ok_&&last_==&composed_;}
 void reset(){composed_={};mask_={};mask_text_.clear();shown_text_.clear();mask_w_=mask_h_=0;mask_ok_=composed_ok_=false;last_=nullptr;++revision_;}
};

#ifdef _WIN32
// White text on black, centred and word-wrapped, read back as coverage.
// Uses grey-scale antialiasing (not ClearType) so one channel is the coverage.
inline bool gdi_text_mask(const std::wstring& text,unsigned max_width,unsigned max_height,unsigned font_px,TextMask& out){
 if(text.empty()||!max_width||!max_height||max_width>subtitle_overlay::max_side||max_height>subtitle_overlay::max_side)return false;
 HDC screen=GetDC(nullptr);
 if(!screen)return false;
 HDC dc=CreateCompatibleDC(screen);
 ReleaseDC(nullptr,screen);
 if(!dc)return false;
 bool ok=false;
 HFONT font=CreateFontW(-static_cast<int>(font_px),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Segoe UI");
 if(font){
  HGDIOBJ old_font=SelectObject(dc,font);
  RECT measure{0,0,static_cast<LONG>(max_width),0};
  const UINT format=DT_CENTER|DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL;
  if(DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&measure,format|DT_CALCRECT)>0&&measure.right>0&&measure.bottom>0){
   const unsigned w=std::min<unsigned>(static_cast<unsigned>(measure.right),max_width);
   const unsigned full_h=static_cast<unsigned>(measure.bottom);
   const unsigned h=std::min(full_h,max_height);
   BITMAPINFO info{};
   info.bmiHeader.biSize=sizeof(info.bmiHeader);
   info.bmiHeader.biWidth=static_cast<LONG>(w);
   info.bmiHeader.biHeight=-static_cast<LONG>(h);   // top-down
   info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
   void* bits=nullptr;
   HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
   if(bitmap&&bits){
    HGDIOBJ old_bitmap=SelectObject(dc,bitmap);
    std::fill_n(static_cast<std::uint8_t*>(bits),std::size_t(w)*h*4u,std::uint8_t(0));
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
    // Too tall: keep the last lines (shift the text up).
    RECT draw{0,-static_cast<LONG>(full_h-h),static_cast<LONG>(w),static_cast<LONG>(h)};
    if(DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&draw,format)>0){
     GdiFlush();
     out.width=w;out.height=h;out.coverage.resize(std::size_t(w)*h);
     const auto* px=static_cast<const std::uint8_t*>(bits);
     for(std::size_t i=0;i<out.coverage.size();++i)out.coverage[i]=std::max({px[i*4],px[i*4+1],px[i*4+2]});
     ok=true;
    }
    SelectObject(dc,old_bitmap);
   }
   if(bitmap)DeleteObject(bitmap);
  }
  SelectObject(dc,old_font);
  DeleteObject(font);
 }
 DeleteDC(dc);
 return ok;
}
#endif

} // namespace mtb::app
