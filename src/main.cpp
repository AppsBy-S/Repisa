// Repisa, fase 1. Un panel de accesos directos anclado al escritorio.
//
// Hay dos ventanas:
//  - Control: oculta. Sobrevive a los reinicios del Explorador y recibe los avisos del sistema.
//  - Panel: ventana con capas cuyo dueño es Progman (el escritorio). Por eso queda sobre el fondo,
//    detrás de las demás ventanas y visible con Win+D. Windows la destruye si muere el Explorador;
//    Control la vuelve a crear al recibir «TaskbarCreated».
// En reposo no hay temporizadores: los que se usan son de un solo disparo.
#include "config.h"
#include "iconos.h"
#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <wrl/client.h>
#pragma comment(lib, "d2d1")
#pragma comment(lib, "dwrite")
#pragma comment(lib, "shcore")
#pragma comment(lib, "advapi32")
using Microsoft::WRL::ComPtr;
using namespace distribucion;

namespace {

constexpr wchar_t kClaseControl[] = L"RepisaControl", kClasePanel[] = L"RepisaPanel";
constexpr UINT WM_PAPELERA = WM_APP + 1;
enum Reloj : UINT_PTR { RelojColocar = 1, RelojRepaso, RelojConectar, RelojPapelera };
enum Orden : UINT { OrdenEditar = 1, OrdenSalir };

HINSTANCE g_inst;
HWND g_control, g_panel;
UINT g_barraCreada;
std::wstring g_ruta, g_exe;
Config g_cfg;
ULONG g_avisoPapelera = 0;
int g_reintentos = 0;

// Estado en pantalla. `g_caja` va en píxeles relativos a la pantalla integrada.
Caja g_caja, g_zona;
POINT g_origen{};
int g_ppp = 96;
Medidas g_medidas;
std::vector<Icono> g_iconos;
std::vector<Caja> g_celdas;

int g_encima = -1;
bool g_raton = false, g_edicion = false, g_saliendo = false;
bool g_arrastre = false; unsigned g_bordes = 0; POINT g_inicio{}; Caja g_cajaInicio;

ComPtr<ID2D1Factory> g_d2d;
ComPtr<IDWriteFactory> g_dw;

int cuantos() { return int(g_cfg.panel.accesos.size()); }
Metrica medida() { return metrica(g_medidas, g_ppp); }

// ---------------------------------------------------------------- Pantalla integrada

// Se reconoce por el tipo de conexión, no por su número ni por ser la principal.
HMONITOR pantallaIntegrada() {
    std::vector<DISPLAYCONFIG_PATH_INFO> rutas; std::vector<DISPLAYCONFIG_MODE_INFO> modos;
    UINT32 nr = 0, nm = 0; LONG e;
    do {
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &nr, &nm) != ERROR_SUCCESS) return nullptr;
        rutas.resize(nr); modos.resize(nm);
        e = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &nr, rutas.data(), &nm, modos.data(), nullptr);
    } while (e == ERROR_INSUFFICIENT_BUFFER);
    if (e != ERROR_SUCCESS) return nullptr;
    for (UINT32 i = 0; i < nr; ++i) {
        switch (rutas[i].targetInfo.outputTechnology) {
            case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL: case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS:
            case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED: case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED: break;
            default: continue;
        }
        DISPLAYCONFIG_SOURCE_DEVICE_NAME s{};
        s.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof s, rutas[i].sourceInfo.adapterId, rutas[i].sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&s.header) != ERROR_SUCCESS) continue;
        struct Busca { const wchar_t* nombre; HMONITOR mon; } b{s.viewGdiDeviceName, nullptr};
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR h, HDC, LPRECT, LPARAM p) -> BOOL {
            auto& q = *reinterpret_cast<Busca*>(p);
            MONITORINFOEXW mi{}; mi.cbSize = sizeof mi;
            if (GetMonitorInfoW(h, &mi) && !wcscmp(mi.szDevice, q.nombre)) { q.mon = h; return FALSE; }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&b));
        if (b.mon) return b.mon;
    }
    return nullptr;
}

// ---------------------------------------------------------------- Dibujo

D2D1_COLOR_F color(unsigned rgb, double alfa) { return D2D1::ColorF(rgb, float(alfa)); }

void textos(ID2D1RenderTarget* rt, ID2D1SolidColorBrush* pincel, const Metrica& m) {
    if (!g_medidas.nombres) return;
    if (!g_dw) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(g_dw.GetAddressOf()));
    ComPtr<IDWriteTextFormat> f;
    const float e = g_ppp / 96.0f;
    if (!g_dw || FAILED(g_dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12 * e, L"es-ES", &f))) return;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, 16 * e, 12.5f * e);
    ComPtr<IDWriteInlineObject> puntos; g_dw->CreateEllipsisTrimmingSign(f.Get(), &puntos);
    const DWRITE_TRIMMING corte{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; f->SetTrimming(&corte, puntos.Get());

    const auto& p = g_cfg.panel;
    const double luz = (0.299 * (p.fondo >> 16 & 255) + 0.587 * (p.fondo >> 8 & 255) + 0.114 * (p.fondo & 255)) / 255;
    const bool oscuro = p.opacidad > 0.5 && luz > 0.6;   // texto oscuro sobre paneles claros
    for (int i = 0; i < cuantos(); ++i) {
        const auto& t = p.accesos[i].nombre; const auto& c = g_celdas[i];
        ComPtr<IDWriteTextLayout> l;
        if (t.empty() || FAILED(g_dw->CreateTextLayout(t.c_str(), UINT32(t.size()), f.Get(), float(c.w), float(kAltoNombre * e), &l))) continue;
        const float x = float(c.x), y = float(c.y + m.icono + px(kHuecoNombre, g_ppp)), a = g_iconos[i].existe ? 1.0f : 0.5f;
        if (!oscuro) { pincel->SetColor(color(0, 0.55 * a)); rt->DrawTextLayout({x, y + e}, l.Get(), pincel, D2D1_DRAW_TEXT_OPTIONS_CLIP); }
        pincel->SetColor(oscuro ? color(0x101418, a) : color(0xFFFFFF, a));
        rt->DrawTextLayout({x, y}, l.Get(), pincel, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
}

void dibujar(ID2D1RenderTarget* rt) {
    const auto& p = g_cfg.panel; const auto m = medida(); const float e = g_ppp / 96.0f;
    const float W = float(g_caja.w), H = float(g_caja.h);
    ComPtr<ID2D1SolidColorBrush> pincel;
    if (FAILED(rt->CreateSolidColorBrush(color(0, 1), &pincel))) return;
    const float marco = float(g_medidas.marco) * e, r = std::min({float(g_medidas.radio) * e, W / 2, H / 2});
    // Con opacidad 0 queda un alfa de 1/255: no se ve, pero Windows sigue enviando los clics.
    pincel->SetColor(color(p.fondo, std::max(p.opacidad, 1.4 / 255)));
    rt->FillRoundedRectangle({{0, 0, W, H}, r, r}, pincel.Get());
    if (marco > 0) {
        pincel->SetColor(color(p.colorMarco, p.opacidadMarco));
        const float k = marco / 2, rk = std::max(0.0f, r - k);
        rt->DrawRoundedRectangle({{k, k, W - k, H - k}, rk, rk}, pincel.Get(), marco);
    }
    for (int i = 0; i < int(g_celdas.size()); ++i) {
        const auto& c = g_celdas[i];
        if (i == g_encima && !g_edicion) {
            const float o = std::min(4 * e, float(m.margen));
            pincel->SetColor(color(0xFFFFFF, 0.16));
            rt->FillRoundedRectangle({{c.x - o, c.y - o, c.x + c.w + o, c.y + c.h + o}, 6 * e, 6 * e}, pincel.Get());
        }
        const auto& ic = g_iconos[i]; ComPtr<ID2D1Bitmap> b;
        const auto props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (ic.lado && SUCCEEDED(rt->CreateBitmap({UINT32(ic.lado), UINT32(ic.lado)}, ic.px.data(), ic.lado * 4, props, &b))) {
            const float x = float(c.x + (c.w - ic.lado) / 2), y = float(c.y);
            rt->DrawBitmap(b.Get(), D2D1::RectF(x, y, x + ic.lado, y + ic.lado), ic.existe ? 1.0f : 0.4f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }
    }
    if (!g_celdas.empty()) textos(rt, pincel.Get(), m);
    if (g_edicion) {
        ComPtr<ID2D1StrokeStyle> rayas;
        g_d2d->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_ROUND, 10, D2D1_DASH_STYLE_DASH), nullptr, 0, &rayas);
        pincel->SetColor(color(0x4CC2FF, 1));
        const float k = e;
        rt->DrawRoundedRectangle({{k, k, W - k, H - k}, std::max(0.0f, r - k), std::max(0.0f, r - k)}, pincel.Get(), 2 * e, rayas.Get());
        const float a = 5 * e, mx = W / 2, my = H / 2;
        for (auto q : {D2D1::Point2F(mx, a), D2D1::Point2F(mx, H - a), D2D1::Point2F(a, my), D2D1::Point2F(W - a, my)})
            rt->FillEllipse({q, 4 * e, 4 * e}, pincel.Get());
    }
}

void pintar() {
    if (!g_panel || g_caja.w < 1) return;
    if (!g_d2d && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_d2d.GetAddressOf()))) return;
    g_celdas = distribuir(cuantos(), {g_caja.w, g_caja.h}, medida());
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO b{}; b.bmiHeader = {sizeof(BITMAPINFOHEADER), g_caja.w, -g_caja.h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    if (HBITMAP bmp = CreateDIBSection(dc, &b, DIB_RGB_COLORS, &bits, nullptr, 0)) {
        HGDIOBJ viejo = SelectObject(dc, bmp);
        {
            ComPtr<ID2D1DCRenderTarget> rt;
            const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
            const RECT r{0, 0, g_caja.w, g_caja.h};
            if (SUCCEEDED(g_d2d->CreateDCRenderTarget(&props, &rt)) && SUCCEEDED(rt->BindDC(dc, &r))) {
                rt->BeginDraw(); rt->Clear(D2D1::ColorF(0, 0)); rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
                dibujar(rt.Get());
                if (SUCCEEDED(rt->EndDraw())) {
                    POINT pos{g_origen.x + g_caja.x, g_origen.y + g_caja.y}, cero{}; SIZE tam{g_caja.w, g_caja.h};
                    BLENDFUNCTION f{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
                    UpdateLayeredWindow(g_panel, nullptr, &pos, &tam, dc, &cero, 0, &f, ULW_ALPHA);
                }
            }
        }
        SelectObject(dc, viejo); DeleteObject(bmp);
    }
    DeleteDC(dc);
}

// ---------------------------------------------------------------- Colocación

void cargarIconos(bool todos) {
    const int lado = medida().icono;
    g_iconos.resize(cuantos());
    for (int i = 0; i < cuantos(); ++i)
        if (todos || g_iconos[i].lado != lado) g_iconos[i] = cargarIcono(g_cfg.panel.accesos[i].destino, lado);
}

void soltarArrastre() { g_arrastre = false; if (g_panel && GetCapture() == g_panel) ReleaseCapture(); }

// Calcula dónde va el panel ahora. No cambia lo guardado, así que al volver el monitor,
// la resolución o la escala de antes, el panel vuelve exactamente a su sitio.
void colocarPanel() {
    if (!g_panel) return;
    soltarArrastre();
    MONITORINFO mi{sizeof mi}; UINT px_ = 96, py_ = 96;
    const HMONITOR mon = pantallaIntegrada();
    if (!mon || !GetMonitorInfoW(mon, &mi)) { ShowWindow(g_panel, SW_HIDE); return; }
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &px_, &py_);
    g_ppp = int(px_);
    g_origen = {mi.rcMonitor.left, mi.rcMonitor.top};
    g_zona = {mi.rcWork.left - g_origen.x, mi.rcWork.top - g_origen.y, mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top};
    const auto c = colocar(cuantos(), g_cfg.panel.caja, g_cfg.panel.ppp, g_ppp, g_zona, g_cfg.panel.medidas);
    if (!c) { ShowWindow(g_panel, SW_HIDE); return; }
    g_caja = c->caja; g_medidas = c->medidas;
    cargarIconos(false);
    pintar();
    SetWindowPos(g_panel, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void conectar() {
    HWND escritorio = FindWindowW(L"Progman", nullptr);
    if (!escritorio) {   // el Explorador aún está arrancando: unos pocos reintentos y, después, a esperar su aviso
        if (g_reintentos++ < 60) SetTimer(g_control, RelojConectar, 500, nullptr);
        return;
    }
    g_reintentos = 0;
    if (g_panel && GetWindow(g_panel, GW_OWNER) != escritorio) DestroyWindow(g_panel);
    if (!g_panel) {
        g_panel = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClasePanel, L"Repisa", WS_POPUP, 0, 0, 1, 1, escritorio, nullptr, g_inst, nullptr);
        if (!g_panel) { if (g_reintentos++ < 60) SetTimer(g_control, RelojConectar, 500, nullptr); return; }
    }
    if (g_avisoPapelera) SHChangeNotifyDeregister(g_avisoPapelera);
    g_avisoPapelera = 0;
    PIDLIST_ABSOLUTE id = nullptr;
    if (SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_RecycleBinFolder, 0, nullptr, &id))) {
        SHChangeNotifyEntry en{id, TRUE};
        g_avisoPapelera = SHChangeNotifyRegister(g_control, SHCNRF_ShellLevel | SHCNRF_NewDelivery, SHCNE_CREATE | SHCNE_DELETE | SHCNE_MKDIR | SHCNE_RMDIR | SHCNE_UPDATEDIR | SHCNE_UPDATEITEM | SHCNE_UPDATEIMAGE, WM_PAPELERA, 1, &en);
        CoTaskMemFree(id);
    }
    colocarPanel();
}

void programarColocacion() {
    SetTimer(g_control, RelojColocar, 250, nullptr);
    SetTimer(g_control, RelojRepaso, 1500, nullptr);   // Windows a veces termina de ajustar las pantallas algo después
}

// ---------------------------------------------------------------- Acciones

void abrir(int i) {
    if (i < 0 || i >= cuantos()) return;
    // Otro proceso breve hace la apertura: así las extensiones del sistema no se quedan en nuestra memoria
    // y una apertura lenta nunca bloquea el panel ni el escritorio.
    std::wstring d = g_cfg.panel.accesos[i].destino;
    if (d.ends_with(L'\\')) d += L'\\';
    std::wstring orden = L"\"" + g_exe + L"\" --abrir \"" + d + L"\"";
    STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(g_exe.c_str(), orden.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return;
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
}

void ponerEdicion(bool si) {
    soltarArrastre();
    g_edicion = si; g_encima = -1;
    pintar();
}

void menu(POINT p) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, OrdenEditar, g_edicion ? L"Terminar edición" : L"Modo edición");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, OrdenSalir, L"Salir");
    HWND antes = GetForegroundWindow();
    SetForegroundWindow(g_control);   // necesario para que el menú se cierre al hacer clic fuera
    const UINT o = TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, g_control, nullptr);
    DestroyMenu(m);
    if (antes && GetForegroundWindow() == g_control) SetForegroundWindow(antes);
    if (o == OrdenEditar) ponerEdicion(!g_edicion);
    else if (o == OrdenSalir) DestroyWindow(g_control);
}

int accesoEn(POINT p) {
    for (int i = 0; i < int(g_celdas.size()); ++i) {
        const auto& c = g_celdas[i];
        if (p.x >= c.x && p.y >= c.y && p.x < c.x + c.w && p.y < c.y + c.h) return i;
    }
    return -1;
}

unsigned bordesEn(POINT p) {
    const int lado = px(10, g_ppp), esq = px(20, g_ppp); unsigned b = 0;
    if (p.x < lado) b |= Izq; else if (p.x >= g_caja.w - lado) b |= Der;
    if (p.y < lado) b |= Arriba; else if (p.y >= g_caja.h - lado) b |= Abajo;
    if ((b & (Arriba | Abajo)) && !(b & (Izq | Der))) { if (p.x < esq) b |= Izq; else if (p.x >= g_caja.w - esq) b |= Der; }
    else if ((b & (Izq | Der)) && !(b & (Arriba | Abajo))) { if (p.y < esq) b |= Arriba; else if (p.y >= g_caja.h - esq) b |= Abajo; }
    return b;
}

LPCWSTR cursorDe(unsigned b) {
    if (!b) return IDC_SIZEALL;
    if (b == (Izq | Arriba) || b == (Der | Abajo)) return IDC_SIZENWSE;
    if (b == (Der | Arriba) || b == (Izq | Abajo)) return IDC_SIZENESW;
    return (b & (Izq | Der)) ? IDC_SIZEWE : IDC_SIZENS;
}

void terminarArrastre() {
    if (!g_arrastre) return;
    soltarArrastre();
    if (g_caja == g_cajaInicio) return;
    g_cfg.panel.caja = g_caja; g_cfg.panel.ppp = g_ppp;
    if (!guardarCaja(g_cfg, g_ruta)) MessageBoxW(g_control, L"No se ha podido guardar la posición en config.json.", L"Repisa", MB_ICONWARNING);
}

// ---------------------------------------------------------------- Ventanas

LRESULT CALLBACK procPanel(HWND h, UINT msg, WPARAM w, LPARAM l) {
    const POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_WINDOWPOSCHANGING: {   // siempre al fondo, justo encima del escritorio
            auto* q = reinterpret_cast<WINDOWPOS*>(l);
            if (!(q->flags & SWP_NOZORDER)) q->hwndInsertAfter = HWND_BOTTOM;
            return 0;
        }
        case WM_SETCURSOR: {
            POINT c; GetCursorPos(&c); ScreenToClient(h, &c);
            SetCursor(LoadCursorW(nullptr, g_edicion ? cursorDe(g_arrastre ? g_bordes : bordesEn(c)) : IDC_ARROW));
            return TRUE;
        }
        case WM_MOUSEMOVE: {
            if (!g_raton) { TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; g_raton = TrackMouseEvent(&t); }
            if (g_arrastre && !(w & MK_LBUTTON)) terminarArrastre();   // se soltó el botón sin que llegara el aviso
            if (g_arrastre) {
                POINT s = p; ClientToScreen(h, &s);
                const int dx = s.x - g_inicio.x, dy = s.y - g_inicio.y;
                Caja c = g_cajaInicio;
                if (g_bordes) c = redimensionar(cuantos(), c, g_bordes, dx, dy, g_zona, medida());
                else { c.x += dx; c.y += dy; c = encajar(c, g_zona); }
                if (c == g_caja) return 0;
                const bool soloMover = c.w == g_caja.w && c.h == g_caja.h;
                g_caja = c;
                if (soloMover) SetWindowPos(h, nullptr, g_origen.x + c.x, g_origen.y + c.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                else pintar();
                return 0;
            }
            if (const int i = g_edicion ? -1 : accesoEn(p); i != g_encima) { g_encima = i; pintar(); }
            return 0;
        }
        case WM_MOUSELEAVE:
            g_raton = false;
            if (g_encima != -1) { g_encima = -1; pintar(); }
            return 0;
        case WM_LBUTTONDOWN:
            if (g_edicion) {
                g_inicio = p; ClientToScreen(h, &g_inicio);
                g_cajaInicio = g_caja; g_bordes = bordesEn(p); g_arrastre = true;
                SetCapture(h);
            }
            return 0;
        case WM_LBUTTONUP:
            if (g_arrastre) terminarArrastre();
            else if (!g_edicion && g_cfg.unClic) abrir(accesoEn(p));
            return 0;
        case WM_LBUTTONDBLCLK:
            if (!g_edicion && !g_cfg.unClic) abrir(accesoEn(p));
            return 0;
        case WM_CAPTURECHANGED: terminarArrastre(); return 0;
        case WM_RBUTTONUP: { POINT s = p; ClientToScreen(h, &s); terminarArrastre(); menu(s); return 0; }
        case WM_DPICHANGED: programarColocacion(); return 0;
        case WM_CLOSE: return 0;   // solo se sale desde el menú
        case WM_NCDESTROY:
            if (g_panel == h) g_panel = nullptr;
            g_arrastre = g_edicion = g_raton = false; g_encima = -1;
            break;
    }
    return DefWindowProcW(h, msg, w, l);
}

LRESULT CALLBACK procControl(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == g_barraCreada && g_barraCreada) { g_reintentos = 0; conectar(); return 0; }
    switch (msg) {
        case WM_DISPLAYCHANGE: case WM_DPICHANGED: programarColocacion(); return 0;
        case WM_SETTINGCHANGE: if (w == SPI_SETWORKAREA || w == SPI_SETDESKWALLPAPER) programarColocacion(); return 0;
        case WM_PAPELERA: SetTimer(h, RelojPapelera, 300, nullptr); return 0;
        case WM_TIMER:
            KillTimer(h, w);
            if (w == RelojColocar || (w == RelojRepaso && !g_arrastre)) colocarPanel();
            else if (w == RelojConectar) conectar();
            else if (w == RelojPapelera && g_panel && !g_iconos.empty()) {
                bool hay = false;
                for (int i = 0; i < cuantos(); ++i)
                    if (!_wcsicmp(g_cfg.panel.accesos[i].destino.c_str(), L"shell:RecycleBinFolder")) { g_iconos[i] = cargarIcono(g_cfg.panel.accesos[i].destino, medida().icono); hay = true; }
                if (hay) pintar();
            }
            return 0;
        case WM_DESTROY:
            g_saliendo = true;
            if (g_avisoPapelera) SHChangeNotifyDeregister(g_avisoPapelera);
            if (g_panel) DestroyWindow(g_panel);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return 1;
    int n = 0; LPWSTR* args = CommandLineToArgvW(GetCommandLineW(), &n);
    if (args && n == 3 && !wcscmp(args[1], L"--abrir")) return abrirDestino(args[2]);
    LocalFree(args);

    CreateMutexW(nullptr, TRUE, L"Local\\AppsBy-S.Repisa");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;   // una sola instancia

    g_inst = inst;
    g_exe.resize(32768); g_exe.resize(GetModuleFileNameW(nullptr, g_exe.data(), 32768)); g_exe.shrink_to_fit();
    g_ruta = g_exe.substr(0, g_exe.rfind(L'\\') + 1) + L"config.json";
    g_cfg = cargarConfig(g_ruta);

    WNDCLASSEXW c{sizeof c};
    c.hInstance = inst; c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.lpfnWndProc = procControl; c.lpszClassName = kClaseControl; RegisterClassExW(&c);
    c.lpfnWndProc = procPanel; c.lpszClassName = kClasePanel; c.style = CS_DBLCLKS; RegisterClassExW(&c);
    g_barraCreada = RegisterWindowMessageW(L"TaskbarCreated");
    // No es una ventana «solo de mensajes» porque esas no reciben los avisos generales de Windows.
    g_control = CreateWindowExW(WS_EX_TOOLWINDOW, kClaseControl, L"Repisa", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!g_control) return 1;
    conectar();

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    g_dw.Reset(); g_d2d.Reset();
    CoUninitialize();
    return 0;
}
