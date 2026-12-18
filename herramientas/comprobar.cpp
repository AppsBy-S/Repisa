// Comprobaciones sobre Repisa.exe en marcha. Uso: comprobar.exe <info|escritorio|ciclos|editar|abrir|reposo|recrear|salir> [...]
// Los clics se envían directamente al panel: no mueven el ratón.
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <gdiplus.h>
#include <cstdio>
#include <cwchar>
#include <set>
#include <string>
#include <vector>
#pragma comment(lib,"user32")
#pragma comment(lib,"gdi32")
#pragma comment(lib,"gdiplus")
#pragma comment(lib,"ole32")
#pragma comment(lib,"advapi32")
#include "../src/mensajes.h"
static HWND panel(){ return FindWindowW(kClasePanel,nullptr); }
static HWND control(){ return FindWindowW(kClaseControl,nullptr); }
static DWORD pid(){ DWORD p=0; GetWindowThreadProcessId(control(),&p); return p; }
static void bombear(){ MSG m; while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&m); }
template<class F> static bool hasta(F f,DWORD ms=5000){ ULONGLONG t=GetTickCount64(); do{ bombear(); if(f())return true; Sleep(10);}while(GetTickCount64()-t<ms); return f(); }
static int malos=0; static void ok(bool b,const char*s){ printf("%s  %s\n",b?"BIEN ":"FALLO",s); malos+=!b; }
static void quieto(){ DWORD_PTR r; for(int i=0;i<3;i++) SendMessageTimeoutW(control(),WM_NULL,0,0,0,5000,&r); }
struct Memoria : PROCESS_MEMORY_COUNTERS_EX { SIZE_T PrivateWorkingSetSize; ULONG64 SharedCommitUsage; };   // = PROCESS_MEMORY_COUNTERS_EX2
struct Datos{ SIZE_T ws,priv,commit; DWORD h,gdi,user,hilos; double cpu; };
static Datos datos(){ Datos d{}; HANDLE p=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid()); Memoria m{}; m.cb=sizeof m; GetProcessMemoryInfo(p,(PROCESS_MEMORY_COUNTERS*)&m,sizeof m);
  d.ws=m.WorkingSetSize; d.priv=m.PrivateWorkingSetSize; d.commit=m.PrivateUsage; GetProcessHandleCount(p,&d.h); d.gdi=GetGuiResources(p,GR_GDIOBJECTS); d.user=GetGuiResources(p,GR_USEROBJECTS);
  FILETIME a,b,k,u; GetProcessTimes(p,&a,&b,&k,&u); d.cpu=((double)((ULONGLONG)k.dwHighDateTime<<32|k.dwLowDateTime)+(double)((ULONGLONG)u.dwHighDateTime<<32|u.dwLowDateTime))/10000.0; CloseHandle(p); return d; }
static void info(const char*n){ auto d=datos(); printf("%-22s privado=%.2f MB  total=%.2f MB  reservado=%.2f MB  handles=%lu GDI=%lu USER=%lu  CPU=%.3f ms\n",n,d.priv/1048576.0,d.ws/1048576.0,d.commit/1048576.0,d.h,d.gdi,d.user,d.cpu); fflush(stdout); }
static void winD(){ INPUT i[4]{}; for(auto&x:i)x.type=INPUT_KEYBOARD; i[0].ki.wVk=VK_LWIN;i[1].ki.wVk='D';i[2].ki.wVk='D';i[2].ki.dwFlags=2;i[3].ki.wVk=VK_LWIN;i[3].ki.dwFlags=2; SendInput(4,i,sizeof(INPUT)); }
static bool alcanzable(){ RECT r; if(!GetWindowRect(panel(),&r))return false; return WindowFromPoint({(r.left+r.right)/2,(r.top+r.bottom)/2})==panel(); }
static void captura(const wchar_t*f){ Gdiplus::GdiplusStartupInput in; ULONG_PTR t; Gdiplus::GdiplusStartup(&t,&in,nullptr); { RECT r; GetWindowRect(panel(),&r); InflateRect(&r,24,24); int w=r.right-r.left,h=r.bottom-r.top; HDC s=GetDC(nullptr),d=CreateCompatibleDC(s); HBITMAP b=CreateCompatibleBitmap(s,w,h); auto o=SelectObject(d,b); BitBlt(d,0,0,w,h,s,r.left,r.top,SRCCOPY); SelectObject(d,o); Gdiplus::Bitmap g(b,nullptr); CLSID c; CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&c); g.Save(f,&c); DeleteObject(b); DeleteDC(d); ReleaseDC(nullptr,s);} Gdiplus::GdiplusShutdown(t); }
static void raton(UINT m,int x,int y,WPARAM w=0){ PostMessageW(panel(),m,w,MAKELPARAM(x,y)); }
static HWND menuAbierto(){ HWND h=FindWindowW(L"#32768",nullptr); DWORD p=0; if(h)GetWindowThreadProcessId(h,&p); return h&&p==pid()&&IsWindowVisible(h)?h:nullptr; }
static bool menu(int bajar,bool aceptar){ RECT mr; GetWindowRect(panel(),&mr); raton(WM_RBUTTONUP,3,(mr.bottom-mr.top)/2); if(!hasta([]{return menuAbierto()!=nullptr;}))return false; HWND c=control(); for(int i=0;i<abs(bajar);i++)PostMessageW(c,WM_KEYDOWN,bajar>0?VK_DOWN:VK_UP,0); PostMessageW(c,WM_KEYDOWN,aceptar?VK_RETURN:VK_ESCAPE,0); bool r=hasta([]{return !menuAbierto();}); quieto(); return r; }
static RECT caja(){ RECT r{}; GetWindowRect(panel(),&r); return r; }
static std::set<HWND> ventanas(){ std::set<HWND> s; EnumWindows([](HWND h,LPARAM p)->BOOL{ int c=0; if(IsWindowVisible(h)&&GetWindowTextLengthW(h)>0&&!(GetWindowLongW(h,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)) { BOOL oc=0; (void)oc; (void)c; ((std::set<HWND>*)p)->insert(h);} return TRUE; },(LPARAM)&s); return s; }
static std::wstring proceso(HWND h){ DWORD p; GetWindowThreadProcessId(h,&p); HANDLE q=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,p); wchar_t b[512]{}; DWORD n=512; if(q){QueryFullProcessImageNameW(q,0,b,&n);CloseHandle(q);} std::wstring s=b; return s.substr(s.rfind(L'\\')+1); }
int wmain(int c,wchar_t**v){ SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); if(c<2)return 2; std::wstring q=v[1];
  if(!hasta([]{return control()&&panel()&&IsWindowVisible(panel());},10000)){ puts("Repisa no esta en marcha o no se ve"); return 1; } quieto();
  if(q==L"info"){ info("Ahora"); RECT r=caja(); printf("panel (%ld,%ld) %ldx%ld ppp=%u\n",r.left,r.top,r.right-r.left,r.bottom-r.top,GetDpiForWindow(panel())); }
  else if(q==L"escritorio"){
    LONG ex=GetWindowLongW(panel(),GWL_EXSTYLE); ok((ex&WS_EX_TOOLWINDOW)&&!(ex&WS_EX_APPWINDOW)&&(ex&WS_EX_NOACTIVATE),"estilos que excluyen la barra de tareas y Alt+Tab"); ok(GetWindow(panel(),GW_OWNER)==FindWindowW(L"Progman",nullptr),"el dueño es el escritorio");
    HWND antes=GetForegroundWindow(); WNDCLASSW k{}; k.lpfnWndProc=DefWindowProcW; k.hInstance=GetModuleHandleW(nullptr); k.lpszClassName=L"RepisaPrueba"; k.hbrBackground=(HBRUSH)(COLOR_WINDOW+1); RegisterClassW(&k);
    RECT r=caja(); HWND m=CreateWindowExW(0,k.lpszClassName,L"Prueba de Repisa",WS_OVERLAPPEDWINDOW,r.left,r.top,400,300,nullptr,nullptr,k.hInstance,nullptr); ShowWindow(m,SW_SHOWMAXIMIZED);
    ok(hasta([&]{RECT x=caja();return WindowFromPoint({(x.left+x.right)/2,(x.top+x.bottom)/2})==m;}),"una ventana maximizada tapa el panel");
    winD(); bool vis=hasta(alcanzable); ok(vis,"Win+D: el panel queda a la vista y recibe el raton"); hasta([]{return false;},700); ok(alcanzable(),"Win+D: sigue a la vista al acabar la animacion"); if(c>2)captura(v[2]); ok(GetForegroundWindow()!=panel(),"no toma el foco");
    winD(); ok(hasta([&]{RECT x=caja();return WindowFromPoint({(x.left+x.right)/2,(x.top+x.bottom)/2})!=panel();}),"Win+D otra vez: las ventanas vuelven delante");
    DestroyWindow(m); if(IsWindow(antes))SetForegroundWindow(antes); }
  else if(q==L"ciclos"){ info("Antes"); int hechos=0; for(int i=0;i<20;i++){ bool a=menu(1,true),b=menu(1,true); hechos+=a&&b; if(i==0||i==9)info(i?"Tras 10 ciclos":"Tras 1 ciclo"); } printf("ciclos completos: %d de 20\n",hechos); info("Tras 20 ciclos"); for(int i=0;i<20;i++){ menu(1,true); menu(1,true);} info("Tras 40 ciclos"); ok(hechos==20,"20 ciclos de menu y modo edicion"); }
  else if(q==L"editar"){ RECT a=caja(); int w=a.right-a.left,h=a.bottom-a.top;
    raton(WM_LBUTTONDOWN,w/2,h/2,1);raton(WM_MOUSEMOVE,w/2+50,h/2+50,1);raton(WM_LBUTTONUP,w/2+50,h/2+50);quieto(); RECT b=caja(); ok(EqualRect(&a,&b),"fuera del modo edicion no se mueve");
    ok(menu(1,true),"abrir el modo edicion"); if(c>2){ winD(); hasta(alcanzable); hasta([]{return false;},700); captura(v[2]); winD(); hasta([]{return !alcanzable();}); }
    raton(WM_LBUTTONDOWN,w/2,h/2,1);raton(WM_MOUSEMOVE,w/2+37,h/2+23,1);raton(WM_LBUTTONUP,w/2,h/2);quieto(); b=caja(); ok(b.left==a.left+37&&b.top==a.top+23,"mover 37 x 23 pixeles exactos");
    raton(WM_LBUTTONDOWN,w-2,h-2,1);raton(WM_MOUSEMOVE,5,5,1);quieto(); RECT d=caja(); printf("minimo alcanzado: %ldx%ld\n",d.right-d.left,d.bottom-d.top); ok(d.left==b.left&&d.top==b.top&&d.right-d.left>100&&d.bottom-d.top>100,"redimensionar se detiene en el minimo");
    raton(WM_LBUTTONUP,1,1);quieto(); ok(menu(1,true),"cerrar el modo edicion"); }
  else if(q==L"abrir"){ for(int i=2;i+1<c;i+=2){ auto a=ventanas(); HWND f=GetForegroundWindow(); ULONGLONG t=GetTickCount64(); raton(WM_LBUTTONDBLCLK,_wtoi(v[i]),_wtoi(v[i+1]),1); HWND n=nullptr; bool nueva=false;
      hasta([&]{ for(HWND h:ventanas()) if(!a.count(h)&&proceso(h)!=L"comprobar.exe"){ n=h; nueva=true; return true;} HWND g=GetForegroundWindow(); if(g&&g!=f&&a.count(g)){ n=g; return true;} return false; },15000);
      wchar_t k[128]{}; if(n)GetClassNameW(n,k,128); printf("acceso en (%ls,%ls): %s  proceso=%ls clase=%ls  %llu ms  delante=%d\n",v[i],v[i+1],n?(nueva?"ventana nueva":"activa una ya abierta"):"NADA",n?proceso(n).c_str():L"-",k,GetTickCount64()-t,n&&hasta([&]{return GetForegroundWindow()==n;},1500)); ok(n!=nullptr,"se abre");
      if(nueva){ PostMessageW(n,WM_CLOSE,0,0); hasta([&]{return !IsWindow(n)||!IsWindowVisible(n);}); } } info("Tras abrir"); }
  else if(q==L"reposo"){ DWORD s=c>2?_wtoi(v[2]):300; auto a=datos(); info("Inicio"); Sleep(s*1000); auto b=datos(); info("Final"); printf("CPU usada en %lu s: %.3f ms\n",s,b.cpu-a.cpu); ok(b.cpu==a.cpu,"0 % de CPU en reposo"); }
  else if(q==L"recrear"){ HWND a=panel(); RECT r=caja(); DWORD p=pid(); PostMessageW(control(),RegisterWindowMessageW(L"TaskbarCreated"),0,0); quieto(); RECT s=caja(); ok(pid()==p&&IsWindow(panel())&&EqualRect(&r,&s),"aviso TaskbarCreated simulado"); printf("misma ventana=%d\n",a==panel()); PostMessageW(control(),WM_DISPLAYCHANGE,32,0); hasta([]{return false;},2000); s=caja(); ok(EqualRect(&r,&s)&&IsWindowVisible(panel()),"aviso de cambio de pantallas simulado: conserva la posicion"); info("Despues"); }
  else if(q==L"salir"){ ok(menu(-1,true)&&hasta([]{return !control();}),"Salir desde el menu"); }
  return malos?1:0; }
