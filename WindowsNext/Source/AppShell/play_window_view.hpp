#pragma once
// What the play windows (platformer stage and Survival Horror) share: drawing
// a fixed-size view scaled to the window with black bars, and reading a key.
#include <windows.h>
#include "play_view_fit.hpp"

namespace mtb::app::play_window {
inline bool key(int code){return (GetAsyncKeyState(code)&0x8000)!=0;}

// Handles WM_PAINT. draw(HDC) paints the view at its own size into a buffer.
template<class Draw>
inline void paint_scaled(HWND window,int view_width,int view_height,Draw&& draw){
    PAINTSTRUCT ps{};
    HDC target=BeginPaint(window,&ps);
    RECT client{};
    GetClientRect(window,&client);
    HDC buffer=CreateCompatibleDC(target);
    HBITMAP bitmap=buffer?CreateCompatibleBitmap(target,view_width,view_height):nullptr;
    if(bitmap){
        const auto previous=SelectObject(buffer,bitmap);
        draw(buffer);
        const ViewFit fit=fit_view(client.right,client.bottom,view_width,view_height);
        HBRUSH black=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        for(const auto& bar:fit.bars){
            if(empty(bar))continue;
            const RECT r{bar.left,bar.top,bar.right,bar.bottom};
            FillRect(target,&r,black);
        }
        if(!empty(fit.picture)){
            SetStretchBltMode(target,COLORONCOLOR);
            StretchBlt(target,fit.picture.left,fit.picture.top,
                       fit.picture.right-fit.picture.left,fit.picture.bottom-fit.picture.top,
                       buffer,0,0,view_width,view_height,SRCCOPY);
        }
        SelectObject(buffer,previous);
        DeleteObject(bitmap);
    }
    if(buffer)DeleteDC(buffer);
    EndPaint(window,&ps);
}
}
