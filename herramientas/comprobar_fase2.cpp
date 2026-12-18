// Amplía comprobar.cpp con las pruebas de la fase 2: editor, soltar y varios paneles.
#define wmain comprobar_fase1
#include "comprobar.cpp"
#undef wmain
#include <commctrl.h>
#include <shlobj.h>
#include <thread>
#include <atomic>
#pragma comment(lib,"shell32")
struct Fuente : IDropSource { int n=0; STDMETHODIMP QueryInterface(REFIID i,void**p)override{ if(i==IID_IUnknown||i==IID_IDropSource){*p=this;return S_OK;} *p=nullptr; return E_NOINTERFACE; } STDMETHODIMP_(ULONG) AddRef()override{return 2;} STDMETHODIMP_(ULONG) Release()override{return 1;}
  STDMETHODIMP QueryContinueDrag(BOOL e,DWORD k)override{ if(e)return DRAGDROP_S_CANCEL; return k&MK_LBUTTON?S_OK:DRAGDROP_S_DROP; } STDMETHODIMP GiveFeedback(DWORD)override{ return DRAGDROP_S_USEDEFAULTCURSORS; } };
static void boton(DWORD f){ INPUT m{}; m.type=INPUT_MOUSE; m.mi.dwFlags=f; SendInput(1,&m,sizeof m); }
// Arrastre real: pulsa el boton en una ventana propia junto al panel, va hasta el panel y suelta.
static void soltar(IDataObject* d){ POINT antes; GetCursorPos(&antes); bool mio=!alcanzable(); if(mio)winD(); ok(hasta(alcanzable),"panel a la vista"); RECT r=caja(); const int x0=r.left-40,y0=r.top+20,x1=(r.left+r.right)/2,y1=r.top+8;
  HWND o=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP|WS_VISIBLE|WS_BORDER|SS_NOTIFY,x0-15,y0-15,30,30,nullptr,nullptr,nullptr,nullptr); bombear(); SetCursorPos(x0,y0); boton(MOUSEEVENTF_LEFTDOWN); bool abajo=hasta([]{return GetAsyncKeyState(VK_LBUTTON)<0;},1000); ok(abajo,"boton pulsado");
  std::atomic<bool> fin=false; std::thread t([&]{ for(int i=1;i<=20;i++){ SetCursorPos(x0+(x1-x0)*i/20,y0+(y1-y0)*i/20); Sleep(10);} Sleep(60); boton(MOUSEEVENTF_LEFTUP); for(int i=0;i<100&&!fin;i++){ boton(MOUSEEVENTF_MOVE); Sleep(50);} if(!fin){ puts("FALLO  el arrastre no termina"); fflush(stdout); winD(); TerminateProcess(GetCurrentProcess(),3);} });
  Fuente f; DWORD e=0; HRESULT h=DoDragDrop(d,&f,DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK,&e); fin=true; t.join(); DestroyWindow(o); quieto(); printf("DoDragDrop=%08lX efecto=%lu\n",(unsigned long)h,e); ok(h==DRAGDROP_S_DROP&&e==DROPEFFECT_LINK,"soltado sin mover el original"); SetCursorPos(antes.x,antes.y); if(mio){ winD(); hasta([]{return !alcanzable();}); } }
static HWND hijo(HWND e,int id){ struct B{int id;HWND h;} b{id,nullptr}; EnumChildWindows(e,[](HWND h,LPARAM p)->BOOL{ auto&q=*(B*)p; if(GetDlgCtrlID(h)==q.id){q.h=h;return FALSE;} return TRUE; },(LPARAM)&b); return b.h; }
static void foto(HWND h,const std::wstring& f){ Gdiplus::GdiplusStartupInput in; ULONG_PTR t; Gdiplus::GdiplusStartup(&t,&in,nullptr); { RECT r; GetWindowRect(h,&r); HDC s=GetDC(nullptr),d=CreateCompatibleDC(s); HBITMAP b=CreateCompatibleBitmap(s,r.right-r.left,r.bottom-r.top); auto o=SelectObject(d,b); PrintWindow(h,d,2); SelectObject(d,o); Gdiplus::Bitmap g(b,nullptr); CLSID c; CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&c); g.Save(f.c_str(),&c); DeleteObject(b); DeleteDC(d); ReleaseDC(nullptr,s);} Gdiplus::GdiplusShutdown(t); }
static HWND abrirEditor(){ if(!menu(2,true))return nullptr; HWND e=nullptr; hasta([&]{e=FindWindowW(kClaseEditor,nullptr);return e&&IsWindowVisible(e);},10000); return e; }
static void barra(HWND e,int id,int v){ HWND b=hijo(e,id); SendMessageW(b,TBM_SETPOS,TRUE,v); SendMessageW(GetParent(b),WM_HSCROLL,MAKEWPARAM(TB_ENDTRACK,0),(LPARAM)b); quieto(); }
static void pulsar(HWND e,int pag,int id){ (void)pag; HWND b=hijo(e,id); SendMessageW(b,BM_CLICK,0,0); quieto(); }
static void pestana(HWND e,int i){ const int x[]={30,98,190}; HWND t=GetDlgItem(e,200); SendMessageW(t,WM_LBUTTONDOWN,1,MAKELPARAM(x[i],12)); SendMessageW(t,WM_LBUTTONUP,0,MAKELPARAM(x[i],12)); UpdateWindow(e); hasta([]{return false;},200); }
static HWND lista(HWND e,int cual){ struct B{int n;HWND h;} b{cual,nullptr}; EnumChildWindows(e,[](HWND h,LPARAM p)->BOOL{ auto&q=*(B*)p; if(GetDlgCtrlID(h)==260&&!q.n--){q.h=h;return FALSE;} return TRUE; },(LPARAM)&b); return b.h; }
static void elegir(HWND l,int i){ SendMessageW(l,LB_SETCURSEL,i,0); SendMessageW(GetParent(l),WM_COMMAND,MAKEWPARAM(260,LBN_SELCHANGE),(LPARAM)l); }
static void en(HWND l,int id){ SendMessageW(GetDlgItem(GetParent(l),id),BM_CLICK,0,0); quieto(); }
static void cerrarEditor(HWND e){ DWORD p; GetWindowThreadProcessId(e,&p); HANDLE h=OpenProcess(SYNCHRONIZE,FALSE,p); PostMessageW(e,WM_CLOSE,0,0); ok(WaitForSingleObject(h,5000)==WAIT_OBJECT_0,"el editor termina y libera su memoria"); CloseHandle(h); }
static int cuantosPaneles(){ int n=0; for(HWND h=nullptr;(h=FindWindowExW(nullptr,h,kClasePanel,nullptr));)n++; return n; }
int wmain(int c,wchar_t**v){ SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); OleInitialize(nullptr); if(c<2)return 2; std::wstring q=v[1];
  if(q==L"soltar"||q==L"soltarweb"||q==L"editor"||q==L"paneles"||q==L"ciclosEditor"||q==L"captura"||q==L"reordenar"||q==L"quitar"||q==L"restaurar"||q==L"editor2"||q==L"rechazo"||q==L"pasar"){
    if(!hasta([]{return control()&&panel()&&IsWindowVisible(panel());},10000)){ puts("Repisa no esta en marcha"); return 1; } quieto(); }
  else return comprobar_fase1(c,v);
  if(q==L"soltar"){ PIDLIST_ABSOLUTE id=nullptr; HRESULT h=SHParseDisplayName(v[2],nullptr,&id,0,nullptr); IShellFolder*f=nullptr; PCUITEMID_CHILD k; IDataObject*d=nullptr; if(SUCCEEDED(h)&&SUCCEEDED(SHBindToParent(id,IID_PPV_ARGS(&f),&k)))f->GetUIObjectOf(nullptr,1,&k,IID_IDataObject,nullptr,(void**)&d); ok(d!=nullptr,"objeto preparado"); if(d)soltar(d); }
  else if(q==L"soltarweb"){ IDataObject*d=nullptr; SHCreateDataObject(nullptr,0,nullptr,nullptr,IID_PPV_ARGS(&d)); size_t n=(wcslen(v[2])+1)*2; HGLOBAL g=GlobalAlloc(GMEM_MOVEABLE,n); memcpy(GlobalLock(g),v[2],n); GlobalUnlock(g); FORMATETC e{(CLIPFORMAT)RegisterClipboardFormatW(CFSTR_INETURLW),nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL}; STGMEDIUM m{}; m.tymed=TYMED_HGLOBAL; m.hGlobal=g; d->SetData(&e,&m,TRUE); soltar(d); }
  else if(q==L"editor2"){ HWND e=abrirEditor(); if(!e)return 1; HWND a=lista(e,0),b=lista(e,1); if(GetDlgItem(GetParent(a),270))std::swap(a,b); int n=(int)SendMessageW(a,LB_GETCOUNT,0,0); printf("accesos=%d estilos=%d\n",n,(int)SendMessageW(b,LB_GETCOUNT,0,0)); ok(!IsWindowEnabled(GetDlgItem(GetParent(a),268)),"sin eleccion, Quitar desactivado");
    pestana(e,1); elegir(a,0); en(a,267); ok(SendMessageW(a,LB_GETCURSEL,0,0)==1,"Bajar"); elegir(a,n-1); en(a,268); ok(SendMessageW(a,LB_GETCOUNT,0,0)==n-1,"Quitar"); pestana(e,2); elegir(b,5); en(b,271); en(b,274); RECT r=caja(); (void)r; hasta([]{return false;},700); cerrarEditor(e); }
  else if(q==L"rechazo"){ HWND e=abrirEditor(); if(!e)return 1; RECT a=caja(); barra(e,226,128); RECT b=caja(); HWND av=FindWindowW(L"RepisaAviso",nullptr); ok(av&&IsWindowVisible(av),"sale el aviso"); ok(EqualRect(&a,&b),"el panel no cambia"); ok(SendMessageW(hijo(e,226),TBM_GETPOS,0,0)==48,"la barra vuelve a 48"); if(c>2&&av)foto(av,v[2]); ok(hasta([&]{return !IsWindow(av);},6000),"el aviso desaparece"); cerrarEditor(e); }
  else if(q==L"pasar"){ HWND p1=FindWindowW(kClasePanel,L"Repisa 1"),p2=FindWindowW(kClasePanel,L"Repisa 2"); int x=_wtoi(v[2]),y=_wtoi(v[3]); POINT antes; GetCursorPos(&antes); bool mio=!alcanzable(); if(mio)winD(); ok(hasta(alcanzable),"a la vista"); ok(menu(1,true),"edicion"); RECT r; GetWindowRect(p2,&r); PostMessageW(p1,WM_LBUTTONDOWN,1,MAKELPARAM(x,y)); SetCursorPos((r.left+r.right)/2,(r.top+r.bottom)/2); PostMessageW(p1,WM_LBUTTONUP,0,MAKELPARAM(x,y)); quieto(); if(c>4){ hasta([]{return false;},300); captura(v[4]); } ok(menu(1,true),"fin"); SetCursorPos(antes.x,antes.y); if(mio){winD(); hasta([]{return !alcanzable();});} }
  else if(q==L"restaurar"){ if(alcanzable()){ winD(); hasta([]{return !alcanzable();}); } puts("hecho"); }
  else if(q==L"captura"){ winD(); ok(hasta(alcanzable),"panel a la vista"); hasta([]{return false;},600); captura(v[2]); winD(); hasta([]{return !alcanzable();}); }
  else if(q==L"editor"){ HWND e=abrirEditor(); ok(e!=nullptr,"se abre el editor"); if(!e)return 1; RECT a=caja(); std::wstring d=v[2];
    for(int i=0;i<3;i++){ pestana(e,i); foto(e,d+L"\\editor"+std::to_wstring(i+1)+L".png"); }
    barra(e,220,100); barra(e,221,30); barra(e,222,4); barra(e,223,100); barra(e,224,60); barra(e,225,30);
    barra(e,226,96); RECT g=caja(); printf("icono 96: %ldx%ld\n",g.right-g.left,g.bottom-g.top); ok(g.right-g.left>=a.right-a.left&&g.bottom-g.top>a.bottom-a.top,"el panel crece con los iconos");
    barra(e,228,80); barra(e,227,80); barra(e,226,128); LRESULT pos=SendMessageW(hijo(e,226),TBM_GETPOS,0,0); printf("icono 128 con margen y separacion 80: la barra queda en %lld\n",(long long)pos); HWND av=FindWindowW(L"RepisaAviso",nullptr); printf("aviso visible=%d\n",av&&IsWindowVisible(av));
    barra(e,228,14); barra(e,227,16); barra(e,226,48); barra(e,221,18); barra(e,222,1); RECT b=caja(); ok(EqualRect(&a,&b),"al volver a los valores, el panel recupera su tamano");
    ok(SendMessageW(hijo(e,226),TBM_GETPOS,0,0)==48,"barra de tamano en 48"); hasta([]{return false;},700); info("Editor abierto"); cerrarEditor(e); info("Editor cerrado"); }
  else if(q==L"ciclosEditor"){ info("Antes"); for(int i=0;i<20;i++){ HWND e=abrirEditor(); if(!e){ok(false,"abrir editor");break;} DWORD p; GetWindowThreadProcessId(e,&p); HANDLE h=OpenProcess(SYNCHRONIZE,FALSE,p); PostMessageW(e,WM_CLOSE,0,0); WaitForSingleObject(h,5000); CloseHandle(h); } info("Tras 20 editores"); }
  else if(q==L"paneles"){ int n=cuantosPaneles(); ok(menu(3,true)&&hasta([&]{return cuantosPaneles()==n+1;}),"nuevo panel"); ok(menu(1,true),"terminar edicion"); info("Con un panel mas"); }
  else if(q==L"reordenar"){ int x1=_wtoi(v[2]),y1=_wtoi(v[3]),x2=_wtoi(v[4]),y2=_wtoi(v[5]); ok(menu(1,true),"edicion"); raton(WM_LBUTTONDOWN,x1,y1,1); raton(WM_MOUSEMOVE,x2,y2,1); raton(WM_LBUTTONUP,x2,y2); quieto(); ok(menu(1,true),"fin de edicion"); }
  else if(q==L"quitar"){ ok(menu(1,true),"edicion"); raton(WM_LBUTTONDOWN,_wtoi(v[2]),_wtoi(v[3]),1); raton(WM_LBUTTONUP,_wtoi(v[2]),_wtoi(v[3])); quieto(); if(c>4){ winD(); hasta(alcanzable); hasta([]{return false;},600); captura(v[4]); winD(); hasta([]{return !alcanzable();}); } ok(menu(1,true),"fin de edicion"); }
  return malos?1:0; }
