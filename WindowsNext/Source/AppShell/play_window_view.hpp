#pragma once
// What the play windows (platformer stage and Survival Horror) share: drawing
// a fixed-size view scaled to the window with black bars, and reading a key.
#include <windows.h>
#include <algorithm>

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
        const double scale=(std::min)(double(client.right)/view_width,double(client.bottom)/view_height);
        const int w=static_cast<int>(view_width*scale),h=static_cast<int>(view_height*scale);
        const int x=(client.right-w)/2,y=(client.bottom-h)/2;
        HBRUSH black=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        RECT bars[4]={{0,0,client.right,y},{0,y+h,client.right,client.bottom},
                      {0,y,x,y+h},{x+w,y,client.right,y+h}};
        for(const auto& bar:bars)FillRect(target,&bar,black);
        SetStretchBltMode(target,COLORONCOLOR);
        StretchBlt(target,x,y,w,h,buffer,0,0,view_width,view_height,SRCCOPY);
        SelectObject(buffer,previous);
        DeleteObject(bitmap);
    }
    if(buffer)DeleteDC(buffer);
    EndPaint(window,&ps);
}
}
