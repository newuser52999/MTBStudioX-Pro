#include <windows.h>
#include "../Core/settings.hpp"
static mtb::settings::Preferences preferences;
static HWND controls[4]{};
static HWND combo(HWND w,int y,const wchar_t* label,const wchar_t* const* values,int count){
 CreateWindowW(L"STATIC",label,WS_CHILD|WS_VISIBLE,20,y,170,24,w,nullptr,nullptr,nullptr);
 HWND c=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,200,y,350,200,w,nullptr,nullptr,nullptr);
 for(int i=0;i<count;++i)SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(values[i]));
 SendMessageW(c,CB_SETCURSEL,0,0);
 return c;
}
static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_CREATE){
 const wchar_t* graphics[]={L"DirectX 12 (requested)",L"Vulkan (not connected)",L"OpenGL (not connected)"};
 const wchar_t* physics[]={L"MTBX V1 (not connected)",L"MTBX V2 Pro (not connected)",L"MTBX V3 Evolution (not connected)",L"PhysX (not connected)"};
 const wchar_t* compute[]={L"Automatic",L"CPU",L"GPU",L"NPU"};
 const wchar_t* online[]={L"Offline",L"Online optional"};
 controls[0]=combo(w,20,L"Graphics API",graphics,3);controls[1]=combo(w,60,L"Physics provider",physics,4);controls[2]=combo(w,100,L"Compute preference",compute,4);controls[3]=combo(w,140,L"Connectivity",online,2);
 CreateWindowW(L"STATIC",L"Configuration prototype: selections do not activate engines.",WS_CHILD|WS_VISIBLE,20,190,560,40,w,nullptr,nullptr,nullptr);
 return 0;}
 if(m==WM_COMMAND && HIWORD(a)==CBN_SELCHANGE){
  using namespace mtb::settings;
  Preferences p;
  p.graphics=static_cast<Graphics>(SendMessageW(controls[0],CB_GETCURSEL,0,0));
  p.physics=static_cast<Physics>(SendMessageW(controls[1],CB_GETCURSEL,0,0));
  p.compute=static_cast<Compute>(SendMessageW(controls[2],CB_GETCURSEL,0,0));
  p.online=SendMessageW(controls[3],CB_GETCURSEL,0,0)==1;
  if(valid(p))preferences=p;
  return 0;
 }
 if(m==WM_DESTROY){PostQuitMessage(0);return 0;}return DefWindowProcW(w,m,a,b);
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR,int show){
 WNDCLASSW c{};c.hInstance=h;c.lpfnWndProc=proc;c.lpszClassName=L"MTBNext";c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
 if(!RegisterClassW(&c))return 1;
 HWND w=CreateWindowW(c.lpszClassName,L"MTBStudioX Pro - Configuration Prototype",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,640,400,nullptr,nullptr,h,nullptr);
 if(!w)return 2;ShowWindow(w,show);MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}return 0;
}
