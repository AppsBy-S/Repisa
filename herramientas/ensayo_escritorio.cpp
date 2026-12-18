// Ensayo: compara tres formas de anclar una ventana al escritorio y mide qué ocurre con Win+D.
// D = como A, pintada ya visible   E = hija de SHELLDLL_DefView
// A = hija de Progman   B = ventana normal cuyo dueño es Progman   C = ventana normal al fondo, sin dueño
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <cstdio>
#include <initializer_list>
#pragma comment(lib,"user32")
#pragma comment(lib,"gdi32")
const int N=5; HWND v[N]; const COLORREF col[N]={RGB(255,0,200),RGB(0,255,200),RGB(255,200,0),RGB(90,90,255),RGB(90,255,30)};
static void pintar(HWND h,COLORREF c){ HDC s=GetDC(nullptr),d=CreateCompatibleDC(s); BITMAPINFO b{}; b.bmiHeader={sizeof(BITMAPINFOHEADER),60,-60,1,32}; DWORD*p; HBITMAP m=CreateDIBSection(s,&b,0,(void**)&p,0,0);
  for(int i=0;i<3600;i++)p[i]=0xFF000000|(GetRValue(c)<<16)|(GetGValue(c)<<8)|GetBValue(c);
  auto o=SelectObject(d,m); SIZE z{60,60}; POINT q{}; BLENDFUNCTION f{AC_SRC_OVER,0,255,AC_SRC_ALPHA}; BOOL ok=UpdateLayeredWindow(h,s,nullptr,&z,d,&q,0,&f,ULW_ALPHA); if(!ok)printf("ULW error %lu\n",GetLastError());
  SelectObject(d,o); DeleteObject(m); DeleteDC(d); ReleaseDC(nullptr,s); }
static void esperar(DWORD ms){ DWORD t=GetTickCount(); MSG m; while(GetTickCount()-t<ms){ MsgWaitForMultipleObjects(0,nullptr,FALSE,20,QS_ALLINPUT); while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE))DispatchMessageW(&m);} }
static void estado(const char*n){ HDC s=GetDC(nullptr); printf("%s\n",n); for(int i=0;i<N;i++){ RECT r{}; GetWindowRect(v[i],&r); POINT c{r.left+30,r.top+30}; COLORREF p=GetPixel(s,c.x,c.y); HWND w=WindowFromPoint(c); wchar_t k[64]{}; GetClassNameW(w,k,64);
    printf("  %c existe=%d visible=%d pixel_propio=%d recibe_raton=%d (debajo del raton: %ls)\n",'A'+i,IsWindow(v[i]),IsWindowVisible(v[i]),p==col[i],w==v[i],k);} ReleaseDC(nullptr,s); }
static void winD(){ INPUT i[4]{}; for(auto&x:i)x.type=INPUT_KEYBOARD; i[0].ki.wVk=VK_LWIN;i[1].ki.wVk='D';i[2].ki.wVk='D';i[2].ki.dwFlags=2;i[3].ki.wVk=VK_LWIN;i[3].ki.dwFlags=2; printf("SendInput=%u\n",SendInput(4,i,sizeof(INPUT))); }
int main(){ SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  WNDCLASSW c{}; c.lpfnWndProc=DefWindowProcW; c.hInstance=GetModuleHandleW(nullptr); c.lpszClassName=L"RepisaEnsayo"; RegisterClassW(&c);
  HWND p=FindWindowW(L"Progman",nullptr); DWORD ex=WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE;
  POINT o{0,0}; ScreenToClient(p,&o);
  v[0]=CreateWindowExW(ex,c.lpszClassName,L"",WS_CHILD|WS_CLIPSIBLINGS,o.x+900,o.y+500,60,60,p,nullptr,c.hInstance,nullptr); printf("A=%p error=%lu\n",v[0],v[0]?0:GetLastError());
  v[1]=CreateWindowExW(ex,c.lpszClassName,L"",WS_POPUP,980,500,60,60,p,nullptr,c.hInstance,nullptr);
  v[2]=CreateWindowExW(ex,c.lpszClassName,L"",WS_POPUP,1060,500,60,60,nullptr,nullptr,c.hInstance,nullptr);
  HWND dv=FindWindowExW(p,nullptr,L"SHELLDLL_DefView",nullptr);
  v[3]=CreateWindowExW(ex,c.lpszClassName,L"",WS_CHILD|WS_CLIPSIBLINGS|WS_VISIBLE,o.x+1140,o.y+500,60,60,p,nullptr,c.hInstance,nullptr);
  v[4]=CreateWindowExW(ex,c.lpszClassName,L"",WS_CHILD|WS_CLIPSIBLINGS|WS_VISIBLE,o.x+1220,o.y+500,60,60,dv,nullptr,c.hInstance,nullptr);
  for(int i=0;i<N;i++){ pintar(v[i],col[i]); SetWindowPos(v[i],(i==1||i==2)?HWND_BOTTOM:HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);} 
  printf("dpi A=%u B=%u C=%u\n",GetDpiForWindow(v[0]),GetDpiForWindow(v[1]),GetDpiForWindow(v[2]));
  esperar(400); estado("Al empezar"); winD(); esperar(1200); estado("Con Win+D"); for(int i:{0,3,4})pintar(v[i],col[i]); esperar(200); estado("Con Win+D, repintando A, D y E"); winD(); esperar(1200); estado("Tras volver con Win+D");
  for(auto h:v)if(IsWindow(h))DestroyWindow(h); }
