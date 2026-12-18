// Solo lectura: muestra la jerarquía del escritorio y las pantallas.
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <d2d1.h>
#include <shellscalingapi.h>
#include <cstdio>
#include <vector>
#pragma comment(lib,"user32") 
#pragma comment(lib,"gdi32")
#pragma comment(lib,"d2d1")
#pragma comment(lib,"shcore")
static void volcar(HWND h,int n){
  wchar_t c[128]{},t[80]{}; GetClassNameW(h,c,128); InternalGetWindowText(h,t,80);
  RECT r; GetWindowRect(h,&r); DWORD pid; GetWindowThreadProcessId(h,&pid);
  wprintf(L"%*s%p %ls \"%ls\" vis=%d est=%08X ex=%08X (%d,%d,%d,%d) pid=%u owner=%p\n",n*2,L"",h,c,t,IsWindowVisible(h),(unsigned)GetWindowLongW(h,GWL_STYLE),(unsigned)GetWindowLongW(h,GWL_EXSTYLE),r.left,r.top,r.right,r.bottom,pid,GetWindow(h,GW_OWNER));
  if(n<4) for(HWND k=GetWindow(h,GW_CHILD);k;k=GetWindow(k,GW_HWNDNEXT)) volcar(k,n+1);
}
int wmain(){
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  wprintf(L"== Ventanas de nivel superior del escritorio (en orden Z)\n"); int z=0;
  for(HWND h=GetTopWindow(nullptr);h;h=GetWindow(h,GW_HWNDNEXT),++z){ wchar_t c[128]{}; GetClassNameW(h,c,128);
    if(!wcscmp(c,L"Progman")||!wcscmp(c,L"WorkerW")){ wprintf(L"z=%d ",z); volcar(h,0);} }
  wprintf(L"== Pantallas activas\n");
  UINT32 np,nm; GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&np,&nm);
  std::vector<DISPLAYCONFIG_PATH_INFO> p(np); std::vector<DISPLAYCONFIG_MODE_INFO> m(nm);
  QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&np,p.data(),&nm,m.data(),nullptr);
  for(UINT32 i=0;i<np;i++){ DISPLAYCONFIG_SOURCE_DEVICE_NAME s{}; s.header={DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,sizeof s,p[i].sourceInfo.adapterId,p[i].sourceInfo.id}; DisplayConfigGetDeviceInfo(&s.header);
    DISPLAYCONFIG_TARGET_DEVICE_NAME t{}; t.header={DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME,sizeof t,p[i].targetInfo.adapterId,p[i].targetInfo.id}; DisplayConfigGetDeviceInfo(&t.header);
    wprintf(L"%ls \"%ls\" tecnologia=0x%X\n",s.viewGdiDeviceName,t.monitorFriendlyDeviceName,(unsigned)t.outputTechnology); }
  EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR h,HDC,LPRECT,LPARAM)->BOOL{ MONITORINFOEXW i; i.cbSize=sizeof i; GetMonitorInfoW(h,&i); UINT x,y; GetDpiForMonitor(h,MDT_EFFECTIVE_DPI,&x,&y);
    wprintf(L"%ls (%d,%d,%d,%d) trabajo=(%d,%d,%d,%d) dpi=%u principal=%d\n",i.szDevice,i.rcMonitor.left,i.rcMonitor.top,i.rcMonitor.right,i.rcMonitor.bottom,i.rcWork.left,i.rcWork.top,i.rcWork.right,i.rcWork.bottom,x,i.dwFlags&1); return TRUE;},0);
  ID2D1Factory*f=nullptr; wprintf(L"D2D1CreateFactory: %08X\n",(unsigned)D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&f)); if(f)f->Release();
}
