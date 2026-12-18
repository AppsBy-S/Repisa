// Repisa. Paneles de accesos directos anclados al escritorio.
//
// Ventanas:
//  - Control: oculta. Sobrevive a los reinicios del Explorador y recibe los avisos del sistema y del editor.
//  - Un panel y, si la lleva, una sombra por cada panel: ventanas con capas cuyo dueño es Progman (el
//    escritorio). Por eso quedan sobre el fondo, detrás de las demás y visibles con Win+D. Windows las
//    destruye si muere el Explorador; Control las vuelve a crear al recibir «TaskbarCreated».
// El editor es otro proceso (Repisa.exe --editor), para que al cerrarse libere toda su memoria.
// En reposo no hay temporizadores: los que se usan son de un solo disparo. La excepción es el Tracker con
// «Siempre actualizado», que vuelve a armar el suyo mientras la pantalla está encendida y la sesión abierta.
#include "config.h"
#include "copia.h"
#include "cristal.h"
#include "dibujo.h"
#include "escritorio.h"
#include "iconos.h"
#include "mensajes.h"
#include "tracker.h"
#include <windowsx.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <wtsapi32.h>
#include <memory>
#pragma comment(lib, "dwmapi")
#pragma comment(lib, "wtsapi32")
#pragma comment(lib, "shcore")
#pragma comment(lib, "advapi32")
using Microsoft::WRL::ComPtr;
using namespace distribucion;
using json::Valor;

namespace {

constexpr wchar_t kClaseSombra[] = L"RepisaSombra", kClaseGuia[] = L"RepisaGuia", kClaseAviso[] = L"RepisaAviso";
constexpr unsigned kAcento = 0x4CC2FF;
constexpr UINT WM_PAPELERA = WM_APP + 1, WM_APPS = WM_APP + 2;
enum Reloj : UINT_PTR { RelojColocar = 1, RelojRepaso, RelojConectar, RelojPapelera, RelojGuardar, RelojArchivo, RelojAviso, RelojTracker, RelojApps, RelojFondo };
enum Orden : UINT { OrdenEditar = 1, OrdenPersonalizar, OrdenNuevo, OrdenEliminar, OrdenSalir, OrdenAbrir, OrdenQuitar, OrdenNuevoArchivos, OrdenNuevoTracker, OrdenSiempre, OrdenAlPulsar, OrdenIconos, OrdenInicio, OrdenImportar, OrdenCopiar, OrdenRestaurar, OrdenNombres };

struct Vivo {
    Valor json; Panel p;             // lo guardado
    HWND h = nullptr, sombra = nullptr;
    Caja caja; Medidas medidas;      // lo que se ve, en píxeles relativos a la pantalla integrada
    bool reducido = false;
    std::optional<Caja> base;        // tamaño antes de usar el editor: al bajar un valor, el panel vuelve a él
    std::vector<Icono> iconos; std::vector<Caja> celdas;
    EstadoTracker estado; mutable std::vector<ZonaTitulo> titulos;   // solo en el Tracker
    int encima = -1; bool raton = false, recibiendo = false;
    int n() const { return int(p.accesos.size()); }
};

HINSTANCE g_inst;
HWND g_control, g_aviso, g_guias[2];
UINT g_barraCreada;
std::wstring g_ruta, g_exe;
Config g_cfg;
std::vector<std::unique_ptr<Vivo>> g_vivos;
ULONG g_avisoPapelera = 0, g_avisoApps = 0;
int g_reintentos = 0;
HKEY g_claveFondo = nullptr; HANDLE g_cambioFondo = nullptr;   // solo si algún panel lleva el efecto cristal
bool g_edicion = false, g_pendiente = false;

std::unique_ptr<Medidor> g_medidor; bool g_midiendo = false, g_frio = true, g_apagada = false, g_bloqueada = false;
HPOWERNOTIFY g_avisoPantalla = nullptr;

bool g_hayPantalla = false;
RECT g_pantalla{}; Caja g_zona; POINT g_origen{}; int g_ppp = 96;

// Arrastre en modo edición: de un panel (mover o cambiar tamaño) o de un acceso (reordenar).
struct { Vivo* v = nullptr; int acceso = -1; unsigned bordes = 0; POINT inicio{}; Caja caja; Valor json; bool movido = false; } g_arr;

Metrica medida(const Vivo& v) { return metrica(v.medidas, g_ppp); }
void recargarDeDisco(bool avisar);
void arrancarTracker();
void lanzar(const std::wstring& opciones);
bool marcado(const char* clave) { auto v = g_cfg.doc.buscar(clave); return v && v->tipo == Valor::Logico && v->logico; }
bool esTracker(const Vivo& v) { return v.p.tipo == Tipo::Tracker; }

Vivo* porId(int id) { for (auto& v : g_vivos) if (v->p.id == id) return v.get(); return nullptr; }

// Los nombres que ocupan dos líneas necesitan más alto. No depende de la escala.
Panel interpretar(const Valor& j) {
    Panel p = leerPanel(j); ComPtr<IDWriteTextFormat> f; IDWriteFactory* dw = fabricaTexto();
    if (p.medidas.forma != Forma::Cuadricula || !dw || FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12, L"es-ES", &f))) return p;
    p.medidas.lineas = 1;
    for (auto& a : p.accesos) {
        ComPtr<IDWriteTextLayout> l; DWRITE_TEXT_METRICS m{};
        if (SUCCEEDED(dw->CreateTextLayout(a.nombre.c_str(), UINT32(a.nombre.size()), f.Get(), float(std::max(p.medidas.icono, kAnchoNombre)), 1000, &l)) && SUCCEEDED(l->GetMetrics(&m)) && m.lineCount > 1) p.medidas.lineas = 2;
    }
    return p;
}
HWND editor() { return FindWindowW(kClaseEditor, nullptr); }

// ---------------------------------------------------------------- Avisos breves

void avisar(const std::wstring& texto) {
    if (!g_hayPantalla) return;
    const float e = g_ppp / 96.0f; IDWriteFactory* dw = fabricaTexto();
    ComPtr<IDWriteTextFormat> f; ComPtr<IDWriteTextLayout> l; DWRITE_TEXT_METRICS m{};
    if (!dw || FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14 * e, L"es-ES", &f)) ||
        FAILED(dw->CreateTextLayout(texto.c_str(), UINT32(texto.size()), f.Get(), 420 * e, 400 * e, &l)) || FAILED(l->GetMetrics(&m))) return;
    if (!g_aviso) g_aviso = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, kClaseAviso, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, g_inst, nullptr);
    SetWindowTextW(g_aviso, texto.c_str());
    const float mx = 18 * e, my = 12 * e;
    const SIZE t{LONG(std::ceil(m.width + 2 * mx)), LONG(std::ceil(m.height + 2 * my))};
    const POINT pos{g_origen.x + g_zona.x + (g_zona.w - t.cx) / 2, g_origen.y + g_zona.y + g_zona.h - t.cy - px(72, g_ppp)};
    componer(g_aviso, pos, t, [&](ID2D1RenderTarget* rt) {
        ComPtr<ID2D1SolidColorBrush> b; if (FAILED(rt->CreateSolidColorBrush(color(0x202328, 0.96), &b))) return;
        const D2D1_ROUNDED_RECT r{{0.5f, 0.5f, t.cx - 0.5f, t.cy - 0.5f}, 8 * e, 8 * e};
        rt->FillRoundedRectangle(r, b.Get()); b->SetColor(color(0xFFFFFF, 0.2)); rt->DrawRoundedRectangle(r, b.Get());
        b->SetColor(color(0xFFFFFF, 1)); rt->DrawTextLayout({mx, my}, l.Get(), b.Get());
    });
    ShowWindow(g_aviso, SW_SHOWNOACTIVATE);
    SetTimer(g_control, RelojAviso, 3500, nullptr);
}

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

bool textoOscuro(const Panel& p) {   // sobre paneles claros
    const double luz = (0.299 * (p.fondo >> 16 & 255) + 0.587 * (p.fondo >> 8 & 255) + 0.114 * (p.fondo & 255)) / 255;
    return p.opacidad > 0.5 && luz > 0.6;
}

Caja cajaIcono(const Vivo& v, int i) {
    const int k = medida(v).icono; const auto& c = v.celdas[i];
    if (v.medidas.forma == Forma::Lista) return {c.x, c.y + (c.h - k) / 2, k, k};
    return {c.x + (c.w - k) / 2, c.y, k, k};
}

void textos(const Vivo& v, ID2D1RenderTarget* rt, ID2D1SolidColorBrush* pincel, const Metrica& m) {
    IDWriteFactory* dw = fabricaTexto(); ComPtr<IDWriteTextFormat> f; const float e = g_ppp / 96.0f;
    if (!dw || FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12 * e, L"es-ES", &f))) return;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, 16 * e, 12.5f * e);
    const auto& p = v.p; const bool oscuro = textoOscuro(p), lista = v.medidas.forma == Forma::Lista;
    auto escribir = [&](const std::wstring& t, float x, float y, float w, float h, float a) {
        ComPtr<IDWriteTextLayout> l;
        if (t.empty() || FAILED(dw->CreateTextLayout(t.c_str(), UINT32(t.size()), f.Get(), w, h, &l))) return;
        if (!oscuro) { pincel->SetColor(color(0, 0.55 * a)); rt->DrawTextLayout({x, y + e}, l.Get(), pincel, D2D1_DRAW_TEXT_OPTIONS_CLIP); }
        pincel->SetColor(oscuro ? color(0x101418, a) : color(0xFFFFFF, a));
        rt->DrawTextLayout({x, y}, l.Get(), pincel, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    };
    if (!v.n()) {   // panel vacío
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        escribir(lista ? L"Arrastra aquí tus archivos" : L"Arrastra aquí tus accesos", 6 * e, 0, std::max(1.0f, v.caja.w - 12 * e), float(v.caja.h), 0.9f);
        return;
    }
    if (!v.medidas.nombres) return;
    ComPtr<IDWriteInlineObject> puntos; dw->CreateEllipsisTrimmingSign(f.Get(), &puntos);
    const DWRITE_TRIMMING corte{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; f->SetTrimming(&corte, puntos.Get());
    if (lista) { f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING); f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); }
    for (int i = 0; i < int(v.celdas.size()); ++i) {
        const auto& c = v.celdas[i];
        if (lista) { const int x = m.icono + px(kHuecoNombreLista, g_ppp); escribir(p.accesos[i].nombre, float(c.x + x), float(c.y), float(c.w - x), float(c.h), v.iconos[i].existe ? 1.0f : 0.5f); }
        else escribir(p.accesos[i].nombre, float(c.x), float(c.y + m.icono + px(kHuecoNombre, g_ppp)), float(c.w), float(kAltoLinea * v.medidas.lineas * e), v.iconos[i].existe ? 1.0f : 0.5f);
    }
}

// Botón «×» para quitar un acceso en modo edición.
Caja botonQuitar(const Vivo& v, int i) {
    const auto c = cajaIcono(v, i); const int d = px(18, g_ppp);
    return {c.x + c.w - d * 2 / 3, std::max(0, c.y - d / 3), d, d};
}

void dibujar(const Vivo& v, ID2D1RenderTarget* rt) {
    const auto& p = v.p; const auto m = medida(v); const float e = g_ppp / 96.0f, W = float(v.caja.w), H = float(v.caja.h);
    ComPtr<ID2D1SolidColorBrush> pincel;
    if (FAILED(rt->CreateSolidColorBrush(color(0, 1), &pincel))) return;
    const float marco = float(v.medidas.marco) * e, r = std::min({float(v.medidas.radio) * e, W / 2, H / 2});
    // Con opacidad 0 queda un alfa de 1/255: no se ve, pero Windows sigue enviando clics y archivos arrastrados.
    if (const auto& k = cristal(); p.cristal && !k.px.empty()) {   // el trozo del fondo de pantalla que queda debajo, ya desenfocado
        ComPtr<ID2D1Bitmap> b; ComPtr<ID2D1BitmapBrush> t;
        if (SUCCEEDED(rt->CreateBitmap({UINT32(k.w), UINT32(k.h)}, k.px.data(), k.w * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &b)) && SUCCEEDED(rt->CreateBitmapBrush(b.Get(), &t))) {
            t->SetTransform(D2D1::Matrix3x2F::Scale(float(kPasoCristal), float(kPasoCristal)) * D2D1::Matrix3x2F::Translation(-float(v.caja.x), -float(v.caja.y)));
            rt->FillRoundedRectangle({{0, 0, W, H}, r, r}, t.Get());
        }
    }
    pincel->SetColor(color(p.fondo, std::max(p.opacidad, 1.4 / 255)));
    rt->FillRoundedRectangle({{0, 0, W, H}, r, r}, pincel.Get());
    if (marco > 0 && p.opacidadMarco > 0) {
        pincel->SetColor(color(p.colorMarco, p.opacidadMarco));
        const float k = marco / 2, rk = std::max(0.0f, r - k);
        rt->DrawRoundedRectangle({{k, k, W - k, H - k}, rk, rk}, pincel.Get(), marco);
    }
    if (esTracker(v)) v.titulos = dibujarTracker(rt, p, v.estado, v.caja.w, v.caja.h, g_ppp, textoOscuro(p));
    for (int i = 0; i < int(v.celdas.size()); ++i) {
        const auto& c = v.celdas[i]; const bool llevado = g_arr.v == &v && g_arr.acceso == i;
        if ((i == v.encima && !g_edicion) || llevado) {
            const float o = std::min(4 * e, float(m.margen));
            pincel->SetColor(llevado ? color(kAcento, 0.35) : color(0xFFFFFF, 0.16));
            rt->FillRoundedRectangle({{c.x - o, c.y - o, c.x + c.w + o, c.y + c.h + o}, 6 * e, 6 * e}, pincel.Get());
        }
        const auto& ic = v.iconos[i]; ComPtr<ID2D1Bitmap> b;
        const auto props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (ic.lado && SUCCEEDED(rt->CreateBitmap({UINT32(ic.lado), UINT32(ic.lado)}, ic.px.data(), ic.lado * 4, props, &b))) {
            const auto q = cajaIcono(v, i); const float x = float(q.x), y = float(q.y);
            rt->DrawBitmap(b.Get(), D2D1::RectF(x, y, x + ic.lado, y + ic.lado), ic.existe ? 1.0f : 0.4f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }
    }
    if (!esTracker(v)) textos(v, rt, pincel.Get(), m);
    if (g_edicion) {
        for (int i = 0; i < int(v.celdas.size()); ++i) {
            const auto q = botonQuitar(v, i); const float cx = q.x + q.w / 2.0f, cy = q.y + q.h / 2.0f, k = q.w * 0.2f;
            pincel->SetColor(color(0xC42B1C, 1)); rt->FillEllipse({{cx, cy}, q.w / 2.0f, q.h / 2.0f}, pincel.Get());
            pincel->SetColor(color(0xFFFFFF, 1));
            rt->DrawLine({cx - k, cy - k}, {cx + k, cy + k}, pincel.Get(), 1.5f * e); rt->DrawLine({cx - k, cy + k}, {cx + k, cy - k}, pincel.Get(), 1.5f * e);
        }
    }
    if (g_edicion || v.recibiendo) {
        ComPtr<ID2D1StrokeStyle> rayas;
        fabricaD2D()->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_ROUND, 10, v.recibiendo ? D2D1_DASH_STYLE_SOLID : D2D1_DASH_STYLE_DASH), nullptr, 0, &rayas);
        pincel->SetColor(color(kAcento, 1));
        const float k = e, a = 5 * e, mx = W / 2, my = H / 2;
        rt->DrawRoundedRectangle({{k, k, W - k, H - k}, std::max(0.0f, r - k), std::max(0.0f, r - k)}, pincel.Get(), 2 * e, rayas.Get());
        if (g_edicion) for (auto q : {D2D1::Point2F(mx, a), D2D1::Point2F(mx, H - a), D2D1::Point2F(a, my), D2D1::Point2F(W - a, my)})
            rt->FillEllipse({q, 4 * e, 4 * e}, pincel.Get());
    }
}

void pintarSombra(Vivo& v) {
    if (!v.h) return;
    if (v.p.opacidadSombra <= 0) { if (v.sombra) DestroyWindow(v.sombra); v.sombra = nullptr; return; }
    if (!v.sombra) {
        // Ventana aparte y transparente al ratón: así la sombra no tapa los clics del escritorio.
        v.sombra = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClaseSombra, L"", WS_POPUP, 0, 0, 1, 1, GetWindow(v.h, GW_OWNER), nullptr, g_inst, nullptr);
        SetWindowPos(v.sombra, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | (IsWindowVisible(v.h) ? SWP_SHOWWINDOW : 0));
    }
    const double e = g_ppp / 96.0; const LONG x = g_origen.x + v.caja.x, y = g_origen.y + v.caja.y;
    componerSombra(v.sombra, {x, y, x + v.caja.w, y + v.caja.h}, v.medidas.radio * e, v.p.tamSombra * e, v.p.opacidadSombra);
}

void pintar(Vivo& v, bool conSombra = false) {
    if (!v.h || v.caja.w < 1) return;
    v.celdas = distribuir(v.n(), {v.caja.w, v.caja.h}, medida(v));
    if (conSombra) pintarSombra(v);
    componer(v.h, {g_origen.x + v.caja.x, g_origen.y + v.caja.y}, {v.caja.w, v.caja.h}, [&](ID2D1RenderTarget* rt) { dibujar(v, rt); });
}

// Prepara o suelta lo necesario para el efecto cristal. Devuelve si hay que repintar los paneles que lo llevan.
bool ponerCristal() {
    const bool hace = std::any_of(g_vivos.begin(), g_vivos.end(), [](auto& v) { return v->p.cristal; });
    if (hace && !g_claveFondo && RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", 0, KEY_NOTIFY, &g_claveFondo) == ERROR_SUCCESS) {
        // Windows apunta aquí cada cambio de fondo, también los de una presentación. Es un aviso, no un sondeo.
        if (!g_cambioFondo) g_cambioFondo = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        RegNotifyChangeKeyValue(g_claveFondo, FALSE, REG_NOTIFY_CHANGE_LAST_SET, g_cambioFondo, TRUE);
    }
    if (hace) return g_hayPantalla && prepararCristal(g_pantalla);
    if (g_claveFondo) { RegCloseKey(g_claveFondo); g_claveFondo = nullptr; }
    soltarCristal(); KillTimer(g_control, RelojFondo);
    return false;
}

// ---------------------------------------------------------------- Datos y guardado

void cargarIconos(Vivo& v) {
    const int lado = medida(v).icono; std::vector<Icono> viejos = std::move(v.iconos); v.iconos.clear();
    for (auto& a : v.p.accesos) {
        auto i = std::find_if(viejos.begin(), viejos.end(), [&](const Icono& k) { return k.lado == lado && k.destino == a.destino; });
        v.iconos.push_back(i != viejos.end() ? *i : cargarIcono(a.destino, lado));
    }
}

// Vuelve a pedir los iconos a Windows. Si ahora no da uno que ya teníamos, se conserva.
void repasarIconos() {
    for (auto& v : g_vivos) {
        bool cambia = false;
        for (auto& i : v->iconos) {
            Icono n = cargarIcono(i.destino, i.lado);
            if (!n.seguro && i.seguro && n.existe) continue;
            cambia = cambia || n.px != i.px || n.existe != i.existe; i = std::move(n);
        }
        if (cambia) pintar(*v);
    }
}

void guardarYa() {
    KillTimer(g_control, RelojGuardar); g_pendiente = false;
    Valor l = Valor::vacia();
    for (auto& v : g_vivos) l.lista.push_back(v->json);
    g_cfg.doc.poner("paneles", std::move(l));
    switch (guardarConfig(g_cfg, g_ruta)) {
        case Guardado::Bien: break;
        case Guardado::Error: avisar(L"No se ha podido guardar config.json."); break;
        case Guardado::CambiadoFuera: recargarDeDisco(true); break;   // mandan los cambios hechos a mano
    }
}
void guardarPronto() { g_pendiente = true; SetTimer(g_control, RelojGuardar, 400, nullptr); }

// `mostrar` hace que el editor pase a este panel; si no, solo se actualiza si ya lo está mostrando.
void avisarEditor(const Vivo& v, bool mostrar = false) {
    HWND e = editor(); if (!e) return;
    Valor m; m.poner("id", v.p.id); m.poner("mostrar", mostrar); m.poner("panel", v.json);
    for (auto k : {"abrir_con", "guias", "estilos"}) if (auto x = g_cfg.doc.buscar(k)) m.poner(k, *x);
    enviar(e, m, 1000);
}

void ponerCaja(Vivo& v, Caja c) {
    v.p.caja = c; v.p.ppp = g_ppp;
    v.json.poner("x", c.x); v.json.poner("y", c.y); v.json.poner("ancho", c.w); v.json.poner("alto", c.h); v.json.poner("ppp", g_ppp);
}

// Único camino para cambiar el contenido o el aspecto de un panel. El panel crece lo justo;
// si no cabe en la pantalla, no cambia nada y sale un aviso.
bool cambiar(Vivo& v, Valor nuevo, bool desdeEditor = false) {
    Panel p = interpretar(nuevo); const bool otroCristal = p.cristal != v.p.cristal;
    if (g_hayPantalla && (p.accesos.size() != v.p.accesos.size() || !(p.medidas == v.p.medidas))) {
        if (!desdeEditor) v.base.reset();
        const Caja pedido = v.base.value_or(v.caja);
        const auto t = ajustar(int(p.accesos.size()), {pedido.w, pedido.h}, {g_zona.w, g_zona.h}, metrica(p.medidas, g_ppp));
        if (!t) { avisar(L"No cabe: el panel no puede crecer más en esta pantalla."); return false; }
        if (desdeEditor) v.base = pedido;
        v.json = std::move(nuevo); v.p = std::move(p); v.medidas = v.p.medidas; v.reducido = false;
        v.caja = encajar({pedido.x, pedido.y, t->w, t->h}, g_zona);
        ponerCaja(v, v.caja);
    } else {
        v.json = std::move(nuevo); v.p = std::move(p);
        if (!v.reducido) v.medidas = v.p.medidas;
    }
    v.encima = -1;
    if (otroCristal) ponerCristal();
    cargarIconos(v); pintar(v, true); guardarPronto(); arrancarTracker();
    return true;
}

Valor* accesosDe(Valor& j) {
    if (auto l = j.buscar("accesos"); !l || l->tipo != Valor::Lista) j.poner("accesos", Valor::vacia());
    return j.buscar("accesos");
}

bool anadir(Vivo& v, const std::vector<Acceso>& nuevos) {
    Valor j = v.json; auto* l = accesosDe(j);
    for (auto& a : nuevos) { Valor x; x.poner("nombre", estrecho(a.nombre)); x.poner("destino", estrecho(a.destino)); l->lista.push_back(std::move(x)); }
    if (!cambiar(v, std::move(j))) return false;
    avisarEditor(v);
    return true;
}

void quitar(Vivo& v, int i) {   // solo lo quita de la lista: ni el original ni la copia propia se borran
    if (i < 0 || i >= v.n()) return;
    Valor j = v.json; auto* l = accesosDe(j); l->lista.erase(l->lista.begin() + i);
    if (cambiar(v, std::move(j))) avisarEditor(v);
}

// ---------------------------------------------------------------- Colocación

void colocarPanel(Vivo& v) {
    if (!v.h) return;
    const auto c = colocar(v.n(), v.p.caja, v.p.ppp, g_ppp, g_zona, v.p.medidas);
    if (!c) { for (HWND h : {v.h, v.sombra}) if (h) ShowWindow(h, SW_HIDE); return; }
    if (!(c->caja == v.caja)) v.base.reset();
    v.caja = c->caja; v.medidas = c->medidas; v.reducido = c->reducido;
    cargarIconos(v); pintar(v, true);
    for (HWND h : {v.h, v.sombra}) if (h) SetWindowPos(h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void quitarGuias() { for (auto& g : g_guias) if (g) { DestroyWindow(g); g = nullptr; } }

void soltarArrastre() {
    HWND h = g_arr.v ? g_arr.v->h : nullptr;
    g_arr.v = nullptr; g_arr.acceso = -1; quitarGuias();
    if (h && GetCapture() == h) ReleaseCapture();
}

// Calcula dónde va cada panel ahora. No cambia lo guardado, así que al volver el monitor,
// la resolución o la escala de antes, todo vuelve exactamente a su sitio.
void colocarTodo() {
    soltarArrastre();
    MONITORINFO mi{sizeof mi}; UINT x = 96, y = 96;
    const HMONITOR mon = pantallaIntegrada();
    g_hayPantalla = mon && GetMonitorInfoW(mon, &mi);
    if (!g_hayPantalla) { for (auto& v : g_vivos) for (HWND h : {v->h, v->sombra}) if (h) ShowWindow(h, SW_HIDE); return; }
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &x, &y);
    g_ppp = int(x); g_origen = {mi.rcMonitor.left, mi.rcMonitor.top}; g_pantalla = mi.rcMonitor;
    g_zona = {mi.rcWork.left - g_origen.x, mi.rcWork.top - g_origen.y, mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top};
    ponerCristal();
    for (auto& v : g_vivos) colocarPanel(*v);
    arrancarTracker();
}

// ---------------------------------------------------------------- Tracker

// Si otras ventanas tapan el panel entero, no hace falta leer nada. Solo cuentan las que seguro son opacas.
bool tapado(const Vivo& v) {
#ifdef REPISA_PRUEBA
    if (GetEnvironmentVariableW(L"REPISA_SIEMPRE_VISIBLE", nullptr, 0)) return false;   // para medir el consumo sin despejar el escritorio
#endif
    RECT r; if (!v.h || !IsWindowVisible(v.h) || !GetWindowRect(v.h, &r)) return true;
    HRGN queda = CreateRectRgnIndirect(&r), otra = CreateRectRgn(0, 0, 0, 0); bool si = false;
    for (HWND h = GetTopWindow(nullptr); h && h != v.h && !si; h = GetWindow(h, GW_HWNDNEXT)) {
        const auto ex = GetWindowLongPtrW(h, GWL_EXSTYLE); RECT k; BOOL oculta = FALSE;
        if (!IsWindowVisible(h) || IsIconic(h) || (ex & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOREDIRECTIONBITMAP))) continue;
        if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &oculta, sizeof oculta)) && oculta) continue;
        if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &k, sizeof k))) continue;
        SetRectRgn(otra, k.left, k.top, k.right, k.bottom);
        si = CombineRgn(queda, queda, otra, RGN_DIFF) == NULLREGION;
    }
    DeleteObject(queda); DeleteObject(otra);
    return si;
}

void pararTracker() { KillTimer(g_control, RelojTracker); g_midiendo = false; g_frio = true; g_medidor.reset(); }

// Los porcentajes salen de comparar dos lecturas. Por eso la primera solo prepara y el dato llega un poco después.
void latido() {
    g_midiendo = false;
    if (!g_hayPantalla || g_apagada || g_bloqueada) { pararTracker(); return; }
    std::vector<Vivo*> tocan_; int espera = 0;
    for (auto& v : g_vivos) if (esTracker(*v)) {
        if (v->p.siempre) espera = espera ? std::min(espera, v->p.intervalo) : v->p.intervalo;
        if (v->estado.midiendo || !v->estado.datos.valida || (v->p.siempre && !tapado(*v))) tocan_.push_back(v.get());
    }
    if (tocan_.empty() && !espera) { pararTracker(); return; }
    UINT ms = UINT(espera) * 1000;
    if (tocan_.empty()) g_frio = true;   // todo tapado: solo se mira si sigue así
    else if (g_frio || !g_medidor) {
        if (!g_medidor) g_medidor = std::make_unique<Medidor>();
        g_medidor->empezar(); g_frio = false; ms = 700;
    } else {
        const Instantanea d = g_medidor->leer(); SYSTEMTIME t; GetLocalTime(&t); wchar_t hora[16]; swprintf_s(hora, L"%02d:%02d:%02d", t.wHour, t.wMinute, t.wSecond);
        for (auto* v : tocan_) {
            auto& e = v->estado; e.datos = d; e.hora = hora; e.midiendo = false;
            e.cpu.push_back(d.cpu); while (e.cpu.size() > kHistorial) e.cpu.pop_front();
            pintar(*v);
        }
        if (!espera) { pararTracker(); return; }   // «Actualizar al pulsar»: no queda nada en marcha
    }
    g_midiendo = true; SetTimer(g_control, RelojTracker, ms, nullptr);
}

void arrancarTracker() { if (!g_midiendo && std::any_of(g_vivos.begin(), g_vivos.end(), [](auto& v) { return esTracker(*v) && (v->p.siempre || !v->estado.datos.valida); })) latido(); }

void medirAhora(Vivo& v) {
    if (v.estado.midiendo) return;
    v.estado.midiendo = true; pintar(v);
    if (!g_midiendo) latido();
}

void ajustarTracker(Vivo& v, const char* clave, Valor x) {
    Valor j = v.json, t; if (auto k = j.buscar("tracker"); k && k->tipo == Valor::Objeto) t = *k;
    t.poner(clave, std::move(x)); j.poner("tracker", std::move(t));
    if (cambiar(v, std::move(j))) avisarEditor(v);
}

const ZonaTitulo* tituloEn(const Vivo& v, POINT p) {
    for (auto& z : v.titulos) if (p.x >= z.r.left && p.x < z.r.right && p.y >= z.r.top && p.y < z.r.bottom) return &z;
    return nullptr;
}

void pulsarTracker(Vivo& v, POINT p) {
    if (auto* z = tituloEn(v, p)) ajustarTracker(v, "orden", z->columna == Columna::Ram ? "ram" : z->columna == Columna::Gpu ? "gpu" : z->columna == Columna::Es ? "es" : "cpu");
    else if (!v.p.siempre) medirAhora(v);
}

// ---------------------------------------------------------------- Arrastrar y soltar desde fuera

class Destino : public IDropTarget {
public:
    explicit Destino(int id) : id_(id) {}
    STDMETHODIMP QueryInterface(REFIID i, void** p) override {
        if (i != IID_IUnknown && i != IID_IDropTarget) { *p = nullptr; return E_NOINTERFACE; }
        *p = static_cast<IDropTarget*>(this); AddRef(); return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++n_; }
    STDMETHODIMP_(ULONG) Release() override { const ULONG n = --n_; if (!n) delete this; return n; }

    STDMETHODIMP DragEnter(IDataObject* d, DWORD, POINTL p, DWORD* e) override {
        vale_ = tiene(d, CF_HDROP) || tiene(d, formato(CFSTR_SHELLIDLIST)) || tiene(d, formato(CFSTR_INETURLW));
        Vivo* v = porId(id_); if (v && esTracker(*v)) vale_ = false;
        *e = efecto(*e);
        if (v && SUCCEEDED(CoCreateInstance(CLSID_DragDropHelper, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&ayuda_)))) { POINT q{p.x, p.y}; ayuda_->DragEnter(v->h, d, &q, *e); }
        if (v && *e) { v->recibiendo = true; pintar(*v); }
        return S_OK;
    }
    STDMETHODIMP DragOver(DWORD, POINTL p, DWORD* e) override { *e = efecto(*e); if (ayuda_) { POINT q{p.x, p.y}; ayuda_->DragOver(&q, *e); } return S_OK; }
    STDMETHODIMP DragLeave() override { if (ayuda_) ayuda_->DragLeave(); fin(); return S_OK; }
    STDMETHODIMP Drop(IDataObject* d, DWORD, POINTL p, DWORD* e) override {
        *e = efecto(*e);
        if (ayuda_) { POINT q{p.x, p.y}; ayuda_->Drop(d, &q, *e); }
        fin();
        if (!*e) return S_OK;
        std::vector<Acceso> a; const bool leido = leer(d, a); Vivo* v = porId(id_);
        if (!leido || a.empty()) { avisar(L"No se ha podido añadir ese elemento."); *e = DROPEFFECT_NONE; }
        else if (!v || !anadir(*v, a)) *e = DROPEFFECT_NONE;
        return S_OK;
    }
private:
    int id_; ULONG n_ = 1; bool vale_ = false; ComPtr<IDropTargetHelper> ayuda_;
    void fin() { ayuda_.Reset(); if (Vivo* v = porId(id_); v && v->recibiendo) { v->recibiendo = false; pintar(*v); } }
    // Nunca «mover»: el original se queda donde está.
    DWORD efecto(DWORD permitidos) const { return !vale_ ? DROPEFFECT_NONE : permitidos & DROPEFFECT_LINK ? DROPEFFECT_LINK : permitidos & DROPEFFECT_COPY; }
    static CLIPFORMAT formato(const wchar_t* n) { return CLIPFORMAT(RegisterClipboardFormatW(n)); }
    static bool tiene(IDataObject* d, CLIPFORMAT f) { FORMATETC e{f, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL}; return d->QueryGetData(&e) == S_OK; }
    template <class F> static void con(IDataObject* d, CLIPFORMAT f, F&& uso) {
        FORMATETC e{f, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL}; STGMEDIUM m{};
        if (FAILED(d->GetData(&e, &m))) return;
        if (const void* p = GlobalLock(m.hGlobal)) { uso(p, GlobalSize(m.hGlobal)); GlobalUnlock(m.hGlobal); }
        ReleaseStgMedium(&m);
    }
    static bool leer(IDataObject* d, std::vector<Acceso>& a) {
        if (!tiene(d, CF_HDROP) && tiene(d, formato(CFSTR_INETURLW))) {   // enlace arrastrado desde un navegador
            std::wstring url, nombre;
            con(d, formato(CFSTR_INETURLW), [&](const void* p, size_t n) { auto s = static_cast<const wchar_t*>(p); url.assign(s, wcsnlen(s, n / 2)); });
            con(d, formato(CFSTR_FILEDESCRIPTORW), [&](const void* p, size_t n) {
                auto g = static_cast<const FILEGROUPDESCRIPTORW*>(p);
                if (n >= sizeof *g && g->cItems) nombre.assign(g->fgd[0].cFileName, wcsnlen(g->fgd[0].cFileName, MAX_PATH));
            });
            if (!esWeb(url)) return false;
            nombre = nombreBonito(nombre);
            if (nombre.empty()) { nombre = url.substr(url.find(L"//") + 2); nombre = nombre.substr(0, nombre.find(L'/')); }
            a.push_back({nombre, url});
            return true;
        }
        ComPtr<IShellItemArray> l; DWORD n = 0;
        if (FAILED(SHCreateShellItemArrayFromDataObject(d, IID_PPV_ARGS(&l))) || FAILED(l->GetCount(&n)) || n > 200) return false;
        for (DWORD i = 0; i < n; ++i) {
            ComPtr<IShellItem> s; PWSTR ruta = nullptr, nombre = nullptr;
            if (FAILED(l->GetItemAt(i, &s))) continue;
            if (SUCCEEDED(s->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &ruta)) && SUCCEEDED(s->GetDisplayName(SIGDN_NORMALDISPLAY, &nombre)))
                if (auto k = importarDestino(ruta); !k.empty()) a.push_back({nombreBonito(nombre), k});
            CoTaskMemFree(ruta); CoTaskMemFree(nombre);
        }
        return true;
    }
};

// ---------------------------------------------------------------- Crear, recargar y conectar

void crearVentana(Vivo& v, HWND escritorio) {
    v.h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClasePanel, (L"Repisa " + std::to_wstring(v.p.id)).c_str(), WS_POPUP, 0, 0, 1, 1, escritorio, nullptr, g_inst, &v);
    if (!v.h) return;
    auto* d = new Destino(v.p.id); RegisterDragDrop(v.h, d); d->Release();
}

void cerrarVentanas(Vivo& v) {
    if (g_arr.v == &v) soltarArrastre();
    if (v.sombra) DestroyWindow(v.sombra);
    if (v.h) DestroyWindow(v.h);
}

void conectar() {
    HWND escritorio = FindWindowW(L"Progman", nullptr); bool bien = escritorio != nullptr;
    if (bien) for (auto& v : g_vivos) {
        if (v->h && GetWindow(v->h, GW_OWNER) != escritorio) cerrarVentanas(*v);
        if (!v->h) crearVentana(*v, escritorio);
        bien = bien && v->h;
    }
    if (!bien) {   // el Explorador aún está arrancando: unos pocos reintentos y, después, a esperar su aviso
        if (g_reintentos++ < 60) SetTimer(g_control, RelojConectar, 500, nullptr);
        return;
    }
    g_reintentos = 0;
    if (g_avisoPapelera) SHChangeNotifyDeregister(g_avisoPapelera);
    if (g_avisoApps) SHChangeNotifyDeregister(g_avisoApps);
    g_avisoPapelera = g_avisoApps = 0; PIDLIST_ABSOLUTE id = nullptr;
    if (SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_RecycleBinFolder, 0, nullptr, &id))) {
        SHChangeNotifyEntry en{id, TRUE};
        g_avisoPapelera = SHChangeNotifyRegister(g_control, SHCNRF_ShellLevel | SHCNRF_NewDelivery, SHCNE_CREATE | SHCNE_DELETE | SHCNE_MKDIR | SHCNE_RMDIR | SHCNE_UPDATEDIR | SHCNE_UPDATEITEM | SHCNE_UPDATEIMAGE, WM_PAPELERA, 1, &en);
        CoTaskMemFree(id);
    }
    if (!g_avisoApps && SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_Desktop, 0, nullptr, &id))) {   // apps instaladas, actualizadas o quitadas
        SHChangeNotifyEntry en{id, FALSE};
        g_avisoApps = SHChangeNotifyRegister(g_control, SHCNRF_ShellLevel | SHCNRF_NewDelivery, SHCNE_ASSOCCHANGED, WM_APPS, 1, &en);
        CoTaskMemFree(id);
    }
    colocarTodo();
}

void poblar() {
    std::vector<std::pair<int, EstadoTracker>> antes;   // el historial sobrevive a la recarga
    for (auto& v : g_vivos) { cerrarVentanas(*v); if (esTracker(*v)) antes.emplace_back(v->p.id, std::move(v->estado)); }
    g_vivos.clear();
    for (auto& j : g_cfg.doc.buscar("paneles")->lista) { auto v = std::make_unique<Vivo>(); v->json = j; v->p = interpretar(j); for (auto& [id, e] : antes) if (id == v->p.id) v->estado = std::move(e); g_vivos.push_back(std::move(v)); }
}

// Alguien ha cambiado config.json con otro programa: se aplica al momento.
void recargarDeDisco(bool perdido) {
    Config n;
    switch (releer(g_ruta, g_cfg.enDisco, n)) {
        case Lectura::SinCambios: return;
        case Lectura::Danada: avisar(L"config.json tiene un error. Sigo con los ajustes anteriores."); return;
        case Lectura::Nueva: break;
    }
    perdido = perdido || g_pendiente;
    KillTimer(g_control, RelojGuardar); g_pendiente = false;
    soltarArrastre();
    const bool ocultos = marcado("ocultar_iconos");
    g_cfg = std::move(n); poblar(); conectar();
    if (marcado("ocultar_iconos") != ocultos) lanzar(ocultos ? L"--iconos mostrar" : L"--iconos ocultar");
    if (perdido) avisar(L"config.json ha cambiado fuera de Repisa. He cargado esa versión.");
    for (auto& v : g_vivos) avisarEditor(*v);
}

void programarColocacion() {
    SetTimer(g_control, RelojColocar, 250, nullptr);
    SetTimer(g_control, RelojRepaso, 1500, nullptr);   // Windows a veces termina de ajustar las pantallas algo después
}

// ---------------------------------------------------------------- Acciones

void lanzar(const std::wstring& opciones) {
    std::wstring orden = L"\"" + g_exe + L"\" " + opciones;
    STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(g_exe.c_str(), orden.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { avisar(L"No se ha podido abrir."); return; }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
}

// Otro proceso breve hace la apertura: así las extensiones del sistema no se quedan en nuestra memoria
// y una apertura lenta nunca bloquea el panel ni el escritorio.
void abrir(const Vivo& v, int i) {
    if (i < 0 || i >= v.n()) return;
    std::wstring d = v.p.accesos[i].destino;
    if (d.ends_with(L'\\')) d += L'\\';
    lanzar(L"--abrir \"" + d + L"\"");
}

void ponerEdicion(bool si) {
    soltarArrastre(); g_edicion = si;
    for (auto& v : g_vivos) { v->encima = -1; pintar(*v); }
}

void personalizar(const Vivo& v) {
    if (HWND e = editor()) { avisarEditor(v, true); if (IsIconic(e)) ShowWindow(e, SW_RESTORE); SetForegroundWindow(e); }
    else lanzar(L"--editor " + std::to_wstring(v.p.id));
}

bool nuevoPanel(const Vivo& modelo, Tipo tipo, Valor accesos = Valor::vacia()) {
    Valor j; int id = 1;
    for (auto& v : g_vivos) id = std::max(id, v->p.id + 1);
    for (auto k : kClavesEstilo) if (auto x = modelo.json.buscar(k)) j.poner(k, *x);
    j.poner("id", id); j.poner("accesos", std::move(accesos));
    if (tipo == Tipo::Archivos) { j.poner("tipo", "archivos"); j.poner("icono", 32); j.poner("separacion", 8); j.poner("nombres", true); }
    if (tipo == Tipo::Tracker) {
        Valor t; t.poner("siempre", true); t.poner("cada", 2); t.poner("orden", "cpu"); t.poner("texto", 12); t.poner("acento", "#FC4D0A");
        j.poner("tipo", "tracker"); j.poner("tracker", std::move(t)); j.poner("fondo", "#000000"); j.poner("opacidad", 70);
    }
    auto v = std::make_unique<Vivo>(); v->json = std::move(j); v->p = interpretar(v->json);
    const auto m = metrica(v->p.medidas, g_ppp);
    Caja c{0, 0, std::min(g_zona.w, anchoPara(tipo == Tipo::Accesos ? 2 : 1, m)), std::min(g_zona.h, altoPara(tipo == Tipo::Archivos ? 4 : 1, m))};
    if (tipo == Tipo::Tracker) c = {0, 0, std::min(g_zona.w, px(400, g_ppp)), std::min(g_zona.h, px(460, g_ppp))};
    if (const int n = v->n()) {   // importado: proporción parecida a la de la pantalla
        const int col = tipo == Tipo::Archivos ? filasPara(n, 10) : std::max(2, int(std::ceil(std::sqrt(n * 1.5))));
        const auto t = ajustar(n, {std::min(g_zona.w, anchoPara(col, m)), std::min(g_zona.h, altoPara(filasPara(n, col), m))}, {g_zona.w, g_zona.h}, m);
        if (!t) return false;
        c.w = t->w; c.h = t->h;
    }
    const int s = px(20, g_ppp); bool libre = false;
    for (int y = g_zona.y + s; !libre && y + c.h <= g_zona.y + g_zona.h; y += s) for (int x = g_zona.x + s; !libre && x + c.w <= g_zona.x + g_zona.w; x += s) {
        libre = std::none_of(g_vivos.begin(), g_vivos.end(), [&](auto& o) { return tocan({x - s / 2, y - s / 2, c.w + s, c.h + s}, o->caja); });
        if (libre) { c.x = x; c.y = y; }
    }
    if (!libre) { c.x = modelo.caja.x + s; c.y = modelo.caja.y + s; }
    ponerCaja(*v, encajar(c, g_zona));
    g_vivos.push_back(std::move(v));
    ponerEdicion(tipo != Tipo::Tracker || g_edicion); conectar(); guardarYa();
    return true;
}

// Al salir se vuelven a mostrar, salvo que ya estuvieran ocultos antes de usar esta opción.
void alternarIconos() {
    const bool si = !marcado("ocultar_iconos");
    if (si) g_cfg.doc.poner("iconos_ya_ocultos", iconosOcultos());
    g_cfg.doc.poner("ocultar_iconos", si); guardarYa();
    if (si || !marcado("iconos_ya_ocultos")) lanzar(si ? L"--iconos ocultar" : L"--iconos mostrar");
    if (si) avisar(L"Iconos ocultos. Vuelven al salir de Repisa. También puedes mostrarlos con clic derecho en el escritorio, en «Ver».");
}

void alternarInicio() {
    const Inicio e = inicioConWindows();
    if (e == Inicio::Desactivado) { avisar(L"Windows lo tiene desactivado. Actívalo en Configuración > Aplicaciones > Inicio."); return; }
    if (!ponerInicio(e == Inicio::No)) avisar(L"No se ha podido cambiar el arranque.");
}

void eliminarPanel(int id) {
    if (MessageBoxW(g_control, L"¿Eliminar este panel?\n\nSe pierde el panel con su lista de accesos. Los programas y archivos originales no se tocan.", L"Repisa", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2 | MB_SETFOREGROUND) != IDYES) return;
    Vivo* v = porId(id);   // puede haber cambiado mientras se preguntaba
    if (!v || g_vivos.size() < 2) return;
    cerrarVentanas(*v);
    std::erase_if(g_vivos, [&](auto& x) { return x.get() == v; }); ponerCristal();
    guardarYa();
    if (HWND e = editor()) PostMessageW(e, WM_CLOSE, 0, 0);
}

void menu(Vivo& v, POINT p, int acceso) {
    const int id = v.p.id; const bool tracker = esTracker(v); HMENU m = CreatePopupMenu();
    if (tracker) {
        AppendMenuW(m, v.p.siempre ? MF_STRING | MF_CHECKED : MF_STRING, OrdenSiempre, L"Siempre actualizado");
        AppendMenuW(m, v.p.siempre ? MF_STRING : MF_STRING | MF_CHECKED, OrdenAlPulsar, L"Actualizar al pulsar");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    }
    const std::wstring nombre = acceso >= 0 ? v.p.accesos[acceso].nombre : L""; std::wstring visible;
    for (wchar_t c : nombre) { visible += c; if (c == L'&') visible += c; }
    if (acceso >= 0) {
        if (g_edicion) AppendMenuW(m, MF_STRING, OrdenQuitar, (L"Quitar «" + visible + L"»").c_str());
        else AppendMenuW(m, MF_STRING, OrdenAbrir, (L"Abrir «" + visible + L"»").c_str());
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    }
    AppendMenuW(m, MF_STRING, OrdenEditar, g_edicion ? L"Terminar edición" : L"Modo edición");
    AppendMenuW(m, MF_STRING, OrdenPersonalizar, L"Personalizar…");
    if (!tracker) AppendMenuW(m, v.p.medidas.nombres ? MF_STRING | MF_CHECKED : MF_STRING, OrdenNombres, L"Mostrar los nombres");
    AppendMenuW(m, MF_STRING, OrdenNuevo, L"Nuevo panel de accesos");
    AppendMenuW(m, MF_STRING, OrdenNuevoArchivos, L"Nuevo panel de archivos");
    AppendMenuW(m, MF_STRING, OrdenNuevoTracker, L"Nuevo Tracker");
    AppendMenuW(m, g_vivos.size() > 1 ? MF_STRING : MF_STRING | MF_GRAYED, OrdenEliminar, L"Eliminar panel…");
    HMENU win = CreatePopupMenu();   // DestroyMenu lo destruye con el principal
    AppendMenuW(win, marcado("ocultar_iconos") ? MF_STRING | MF_CHECKED : MF_STRING, OrdenIconos, L"Ocultar los iconos del escritorio");
    AppendMenuW(win, inicioConWindows() == Inicio::Si ? MF_STRING | MF_CHECKED : MF_STRING, OrdenInicio, L"Iniciar con Windows");
    AppendMenuW(win, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(win, MF_STRING, OrdenImportar, L"Importar lo que hay en el escritorio…");
    HMENU copia = CreatePopupMenu();
    AppendMenuW(copia, MF_STRING, OrdenCopiar, L"Guardar una copia…");
    AppendMenuW(copia, MF_STRING, OrdenRestaurar, L"Restaurar una copia…");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(copia), L"Copia de seguridad");
    AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(win), L"Windows");
    AppendMenuW(m, MF_STRING, OrdenSalir, L"Salir");
    HWND antes = GetForegroundWindow();
    SetForegroundWindow(g_control);   // necesario para que el menú se cierre al hacer clic fuera
    const UINT o = TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, g_control, nullptr);
    DestroyMenu(m);
    if (antes && GetForegroundWindow() == g_control) SetForegroundWindow(antes);
    if (o == OrdenSalir) { DestroyWindow(g_control); return; }
    Vivo* w = porId(id);   // los paneles pueden haberse recargado con el menú abierto
    if (!w) return;
    const bool mismo = acceso >= 0 && acceso < w->n() && w->p.accesos[acceso].nombre == nombre;
    switch (o) {
        case OrdenEditar: ponerEdicion(!g_edicion); break;
        case OrdenPersonalizar: personalizar(*w); break;
        case OrdenNombres: if (!esTracker(*w)) { Valor j = w->json; j.poner("nombres", !w->p.medidas.nombres); if (cambiar(*w, std::move(j))) avisarEditor(*w); } break;
        case OrdenNuevo: if (g_hayPantalla) nuevoPanel(*w, Tipo::Accesos); break;
        case OrdenNuevoArchivos: if (g_hayPantalla) nuevoPanel(*w, Tipo::Archivos); break;
        case OrdenNuevoTracker: if (g_hayPantalla) nuevoPanel(*w, Tipo::Tracker); break;
        case OrdenSiempre: case OrdenAlPulsar: if (tracker) ajustarTracker(*w, "siempre", o == OrdenSiempre); break;
        case OrdenEliminar: eliminarPanel(id); break;
        case OrdenIconos: alternarIconos(); break;
        case OrdenInicio: alternarInicio(); break;
        case OrdenImportar: lanzar(L"--importar"); break;
        case OrdenCopiar: if (g_pendiente) guardarYa(); lanzar(L"--copia guardar"); break;
        case OrdenRestaurar: if (g_pendiente) guardarYa(); lanzar(L"--copia restaurar"); break;
        case OrdenAbrir: if (mismo) abrir(*w, acceso); break;
        case OrdenQuitar: if (mismo) quitar(*w, acceso); break;
    }
}

// Peticiones del editor. Devuelve si se aceptan; si no, el editor recibe el estado real para corregirse.
bool peticion(const Valor& m) {
    const Valor *o = m.buscar("orden"), *i = m.buscar("id");
    if (!o || o->tipo != Valor::Texto) return false;
    Vivo* v = i && i->tipo == Valor::Numero ? porId(int(i->numero)) : nullptr;
    if (o->texto == "leer") {
        for (auto& w : g_vivos) w->base.reset();
        avisarEditor(v ? *v : *g_vivos.front(), true); return true;
    }
    if (o->texto == "panel" && v) {
        const Valor* c = m.buscar("panel"); if (!c || c->tipo != Valor::Objeto) return false;
        Valor j = v->json;
        for (auto& [k, x] : c->objeto) if (k == "accesos" || k == "tracker" || std::find(std::begin(kClavesEstilo), std::end(kClavesEstilo), k) != std::end(kClavesEstilo)) j.poner(k, x);
        if (cambiar(*v, std::move(j), true)) return true;
        avisarEditor(*v); return false;
    }
    if (o->texto == "todos") {
        const Valor* e = m.buscar("estilo"); if (!e) return false;
        bool todos = true;
        for (auto& w : g_vivos) {
            Valor j = w->json;
            for (auto k : kClavesEstilo) if (auto x = e->buscar(k)) j.poner(k, *x);
            todos = cambiar(*w, std::move(j), true) && todos;
        }
        if (v) avisarEditor(*v);
        return todos;
    }
    if (o->texto == "importar" && g_hayPantalla) {
        bool bien = true; auto modelo = [&]() -> const Vivo& { for (auto& w : g_vivos) if (!esTracker(*w)) return *w; return *g_vivos.front(); };
        for (auto [k, t] : {std::pair{"accesos", Tipo::Accesos}, {"archivos", Tipo::Archivos}})
            if (auto l = m.buscar(k); l && l->tipo == Valor::Lista && !l->lista.empty()) bien = nuevoPanel(modelo(), t, *l) && bien;
        return bien;
    }
    if (o->texto == "raiz") {
        for (auto k : {"abrir_con", "guias", "estilos"}) if (auto x = m.buscar(k)) g_cfg.doc.poner(k, *x);
        leerGeneral(g_cfg); guardarPronto(); return true;
    }
    return false;
}

// ---------------------------------------------------------------- Ratón

bool dentro(const Caja& c, POINT p) { return p.x >= c.x && p.y >= c.y && p.x < c.x + c.w && p.y < c.y + c.h; }

int accesoEn(const Vivo& v, POINT p) {
    for (int i = 0; i < int(v.celdas.size()); ++i) if (dentro(v.celdas[i], p)) return i;
    return -1;
}
int iconoEn(const Vivo& v, POINT p) {
    const int i = accesoEn(v, p);
    return i >= 0 && dentro(cajaIcono(v, i), p) ? i : -1;
}
int quitarEn(const Vivo& v, POINT p) {
    for (int i = 0; i < int(v.celdas.size()); ++i) if (dentro(botonQuitar(v, i), p)) return i;
    return -1;
}

unsigned bordesEn(const Vivo& v, POINT p) {
    const int lado = px(10, g_ppp), esq = px(20, g_ppp); unsigned b = 0;
    if (p.x < lado) b |= Izq; else if (p.x >= v.caja.w - lado) b |= Der;
    if (p.y < lado) b |= Arriba; else if (p.y >= v.caja.h - lado) b |= Abajo;
    if ((b & (Arriba | Abajo)) && !(b & (Izq | Der))) { if (p.x < esq) b |= Izq; else if (p.x >= v.caja.w - esq) b |= Der; }
    else if ((b & (Izq | Der)) && !(b & (Arriba | Abajo))) { if (p.y < esq) b |= Arriba; else if (p.y >= v.caja.h - esq) b |= Abajo; }
    return b;
}

LPCWSTR cursorEn(const Vivo& v, POINT p) {
    if (!g_edicion) return esTracker(v) && (!v.p.siempre || tituloEn(v, p)) ? IDC_HAND : IDC_ARROW;
    unsigned b = g_arr.bordes;
    if (g_arr.v) { if (g_arr.acceso >= 0) return IDC_HAND; }
    else { if (quitarEn(v, p) >= 0) return IDC_ARROW; b = bordesEn(v, p); if (!b && iconoEn(v, p) >= 0) return IDC_HAND; }
    if (!b) return IDC_SIZEALL;
    if (b == (Izq | Arriba) || b == (Der | Abajo)) return IDC_SIZENWSE;
    if (b == (Der | Arriba) || b == (Izq | Abajo)) return IDC_SIZENESW;
    return (b & (Izq | Der)) ? IDC_SIZEWE : IDC_SIZENS;
}

void guia(int cual, std::optional<int> en) {
    HWND& g = g_guias[cual];
    if (!en) { if (g) ShowWindow(g, SW_HIDE); return; }
    if (!g) {
        g = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, kClaseGuia, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, g_inst, nullptr);
        SetLayeredWindowAttributes(g, 0, 200, LWA_ALPHA);
    }
    const int x = g_origen.x + (cual ? g_zona.x : std::min(*en, g_zona.x + g_zona.w - 1)), y = g_origen.y + (cual ? std::min(*en, g_zona.y + g_zona.h - 1) : g_zona.y);
    SetWindowPos(g, HWND_TOPMOST, x, y, cual ? g_zona.w : 1, cual ? 1 : g_zona.h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void empezarArrastre(Vivo& v, POINT p) {
    if (const int q = quitarEn(v, p); q >= 0) { quitar(v, q); return; }
    g_arr.v = &v; g_arr.bordes = bordesEn(v, p); g_arr.acceso = g_arr.bordes ? -1 : iconoEn(v, p);
    g_arr.inicio = p; ClientToScreen(v.h, &g_arr.inicio);
    g_arr.caja = v.caja; g_arr.json = v.json; g_arr.movido = false;
    SetCapture(v.h);
    if (g_arr.acceso >= 0) pintar(v);
}

void seguirArrastre(Vivo& v, POINT p) {
    if (g_arr.acceso >= 0) {   // reordenar: el icono ocupa el sitio por el que pasa
        const int i = accesoEn(v, p);
        if (i < 0 || i == g_arr.acceso) return;
        auto mover = [&](auto& l) { auto a = l.begin() + g_arr.acceso, b = l.begin() + i; if (a < b) std::rotate(a, a + 1, b + 1); else std::rotate(b, a, a + 1); };
        mover(accesosDe(v.json)->lista); mover(v.p.accesos); mover(v.iconos);
        g_arr.acceso = i; g_arr.movido = true; pintar(v);
        return;
    }
    POINT s = p; ClientToScreen(v.h, &s);
    int dx = s.x - g_arr.inicio.x, dy = s.y - g_arr.inicio.y;
    auto calcular = [&] {
        if (g_arr.bordes) return redimensionar(v.n(), g_arr.caja, g_arr.bordes, dx, dy, g_zona, medida(v));
        return encajar({g_arr.caja.x + dx, g_arr.caja.y + dy, g_arr.caja.w, g_arr.caja.h}, g_zona);
    };
    Caja c = calcular();
    if (g_cfg.guias && GetKeyState(VK_MENU) >= 0) {   // con Alt pulsado no se alinea
        std::vector<Caja> otros; for (auto& o : g_vivos) if (o.get() != &v) otros.push_back(o->caja);
        const Iman k = alinear(c, otros, g_zona, px(6, g_ppp), g_arr.bordes);
        dx = ((g_arr.bordes & Der) ? c.w - g_arr.caja.w : c.x - g_arr.caja.x) + k.dx;
        dy = ((g_arr.bordes & Abajo) ? c.h - g_arr.caja.h : c.y - g_arr.caja.y) + k.dy;
        c = calcular();
        auto toca = [](std::optional<int> l, int a, int t) { return l && (*l == a || *l == a + t || *l == a + t / 2) ? l : std::nullopt; };
        guia(0, toca(k.lineaX, c.x, c.w)); guia(1, toca(k.lineaY, c.y, c.h));
    } else quitarGuias();
    if (c == v.caja) return;
    const bool soloMover = c.w == v.caja.w && c.h == v.caja.h; const int mx = c.x - v.caja.x, my = c.y - v.caja.y;
    v.caja = c; g_arr.movido = true;
    if (!soloMover) { pintar(v, true); return; }
    for (HWND h : {v.h, v.sombra}) if (h) { RECT r; GetWindowRect(h, &r); SetWindowPos(h, nullptr, r.left + mx, r.top + my, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); }
    if (v.p.cristal) pintar(v);   // debajo hay otro trozo del fondo
}

void terminarArrastre() {
    Vivo* v = g_arr.v; if (!v) return;
    const int acceso = g_arr.acceso; const bool movido = g_arr.movido; Valor antes = std::move(g_arr.json);
    soltarArrastre();
    if (acceso >= 0) {
        POINT s; GetCursorPos(&s); HWND h = WindowFromPoint(s); Vivo* otro = nullptr;
        for (auto& o : g_vivos) if (o->h == h && o.get() != v && !esTracker(*o)) otro = o.get();
        if (otro) {   // soltado sobre otro panel: pasa allí, si cabe
            Valor x = accesosDe(v->json)->lista[acceso], j = otro->json; accesosDe(j)->lista.push_back(x);
            if (cambiar(*otro, std::move(j))) { avisarEditor(*otro); quitar(*v, acceso); }
            else { v->json = std::move(antes); v->p = interpretar(v->json); cargarIconos(*v); pintar(*v); }
            guardarYa(); return;
        }
        pintar(*v);
        if (movido) { avisarEditor(*v); guardarYa(); }
        return;
    }
    if (!movido || v->caja == g_arr.caja) return;
    v->base.reset(); ponerCaja(*v, v->caja);
    guardarYa();
}

// ---------------------------------------------------------------- Ventanas

LRESULT CALLBACK procPanel(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* v = reinterpret_cast<Vivo*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!v) return DefWindowProcW(h, msg, w, l);
    const POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    switch (msg) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_WINDOWPOSCHANGING: {   // siempre al fondo, justo encima del escritorio
            auto* q = reinterpret_cast<WINDOWPOS*>(l);
            if (!(q->flags & SWP_NOZORDER)) q->hwndInsertAfter = HWND_BOTTOM;
            return 0;
        }
        case WM_SETCURSOR: { POINT c; GetCursorPos(&c); ScreenToClient(h, &c); SetCursor(LoadCursorW(nullptr, cursorEn(*v, c))); return TRUE; }
        case WM_MOUSEMOVE: {
            if (!v->raton) { TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; v->raton = TrackMouseEvent(&t); }
            if (g_arr.v && !(w & MK_LBUTTON)) { terminarArrastre(); return 0; }   // se soltó el botón sin que llegara el aviso
            if (g_arr.v) { seguirArrastre(*g_arr.v, p); return 0; }
            if (const int i = g_edicion ? -1 : accesoEn(*v, p); i != v->encima) { v->encima = i; pintar(*v); }
            return 0;
        }
        case WM_MOUSELEAVE:
            v->raton = false;
            if (v->encima != -1) { v->encima = -1; pintar(*v); }
            return 0;
        case WM_LBUTTONDOWN: if (g_edicion) empezarArrastre(*v, p); return 0;
        case WM_LBUTTONUP:
            if (g_arr.v) terminarArrastre();
            else if (esTracker(*v)) { if (!g_edicion) pulsarTracker(*v, p); }
            else if (!g_edicion && g_cfg.unClic) abrir(*v, accesoEn(*v, p));
            return 0;
        case WM_LBUTTONDBLCLK:
            if (g_edicion) empezarArrastre(*v, p);
            else if (!g_cfg.unClic) abrir(*v, accesoEn(*v, p));
            return 0;
        case WM_CAPTURECHANGED: terminarArrastre(); return 0;
        case WM_RBUTTONUP: { POINT s = p; ClientToScreen(h, &s); const int i = accesoEn(*v, p); if (g_arr.v) { terminarArrastre(); return 0; } menu(*v, s, i); return 0; }
        case WM_DPICHANGED: programarColocacion(); return 0;
        case WM_CLOSE: return 0;   // solo se sale desde el menú
        case WM_DESTROY: RevokeDragDrop(h); if (g_arr.v == v) soltarArrastre(); return 0;
        case WM_NCDESTROY: v->h = nullptr; v->raton = v->recibiendo = false; v->encima = -1; SetWindowLongPtrW(h, GWLP_USERDATA, 0); break;
    }
    return DefWindowProcW(h, msg, w, l);
}

LRESULT CALLBACK procSombra(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_WINDOWPOSCHANGING) { auto* q = reinterpret_cast<WINDOWPOS*>(l); if (!(q->flags & SWP_NOZORDER)) q->hwndInsertAfter = HWND_BOTTOM; return 0; }
    if (msg == WM_CLOSE) return 0;
    if (msg == WM_NCDESTROY) for (auto& v : g_vivos) if (v->sombra == h) v->sombra = nullptr;
    return DefWindowProcW(h, msg, w, l);
}

LRESULT CALLBACK procControl(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == g_barraCreada && g_barraCreada) { g_reintentos = 0; conectar(); if (marcado("ocultar_iconos")) lanzar(L"--iconos ocultar"); return 0; }
    switch (msg) {
        case WM_COPYDATA: { const auto m = recibir(l); return m && !g_vivos.empty() && peticion(*m) ? 1 : 0; }
        case WM_DISPLAYCHANGE: case WM_DPICHANGED: programarColocacion(); return 0;
        case WM_SETTINGCHANGE: if (w == SPI_SETWORKAREA || w == SPI_SETDESKWALLPAPER) programarColocacion(); return 0;
        case WM_PAPELERA: SetTimer(h, RelojPapelera, 300, nullptr); return 0;
        case WM_APPS: SetTimer(h, RelojApps, 3000, nullptr); return 0;   // suelen llegar varios seguidos
        case WM_TIMER:
            KillTimer(h, w);
            switch (w) {
                case RelojColocar: colocarTodo(); break;
                case RelojRepaso: if (!g_arr.v) colocarTodo(); break;
                case RelojConectar: conectar(); break;
                case RelojGuardar: if (g_pendiente) guardarYa(); break;
                case RelojTracker: latido(); break;
                case RelojApps: repasarIconos(); break;
                case RelojFondo: if (ponerCristal()) for (auto& v : g_vivos) if (v->p.cristal) pintar(*v); break;
                case RelojArchivo: recargarDeDisco(false); break;
                case RelojAviso: if (g_aviso) { DestroyWindow(g_aviso); g_aviso = nullptr; } break;
                case RelojPapelera:
                    for (auto& v : g_vivos) {
                        bool hay = false;
                        for (auto& i : v->iconos) if (esPapelera(i.destino)) { i = cargarIcono(i.destino, i.lado); hay = true; }
                        if (hay) pintar(*v);
                    }
                    break;
            }
            return 0;
        case WM_POWERBROADCAST:
            if (w == PBT_POWERSETTINGCHANGE && l) {
                const auto* s = reinterpret_cast<const POWERBROADCAST_SETTING*>(l);
                if (s->PowerSetting == GUID_CONSOLE_DISPLAY_STATE && s->DataLength >= sizeof(DWORD)) { g_apagada = *reinterpret_cast<const DWORD*>(s->Data) == 0; if (g_apagada) pararTracker(); else arrancarTracker(); }
            }
            return TRUE;
        case WM_WTSSESSION_CHANGE:
            if (w == WTS_SESSION_LOCK) { g_bloqueada = true; pararTracker(); }
            if (w == WTS_SESSION_UNLOCK) { g_bloqueada = false; arrancarTracker(); }
            return 0;
        case WM_QUERYENDSESSION: if (g_pendiente) guardarYa(); return TRUE;
        case WM_ENDSESSION:   // si Repisa no va a arrancar con Windows, los iconos no pueden quedarse ocultos
            if (w && marcado("ocultar_iconos") && !marcado("iconos_ya_ocultos") && inicioConWindows() != Inicio::Si) mostrarIconosAlReiniciar();
            return 0;
        case WM_DESTROY:
            if (g_pendiente) guardarYa();
            if (marcado("ocultar_iconos") && !marcado("iconos_ya_ocultos")) lanzar(L"--iconos mostrar");
            if (g_avisoPapelera) SHChangeNotifyDeregister(g_avisoPapelera);
            if (g_avisoApps) SHChangeNotifyDeregister(g_avisoApps);
            pararTracker(); WTSUnRegisterSessionNotification(h); if (g_avisoPantalla) UnregisterPowerSettingNotification(g_avisoPantalla);
            if (HWND e = editor()) PostMessageW(e, WM_CLOSE, 0, 0);
            for (auto& v : g_vivos) cerrarVentanas(*v);
            if (g_aviso) DestroyWindow(g_aviso);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

void registrar(const wchar_t* nombre, WNDPROC p, UINT estilo = 0, HBRUSH fondo = nullptr) {
    WNDCLASSEXW c{sizeof c}; c.hInstance = g_inst; c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.lpszClassName = nombre; c.lpfnWndProc = p; c.style = estilo; c.hbrBackground = fondo; RegisterClassExW(&c);
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (FAILED(OleInitialize(nullptr))) return 1;
    int n = 0; LPWSTR* args = CommandLineToArgvW(GetCommandLineW(), &n);
    if (args && n == 3 && !wcscmp(args[1], L"--abrir")) return abrirDestino(args[2]);
    if (args && n == 3 && !wcscmp(args[1], L"--editor")) return ejecutarEditor(inst, _wtoi(args[2]));
    if (args && n == 3 && !wcscmp(args[1], L"--iconos")) return ponerIconos(!wcscmp(args[2], L"ocultar"));
    if (args && n == 2 && !wcscmp(args[1], L"--importar")) return importarEscritorio();
    if (args && n == 2 && !wcscmp(args[1], L"--desinstalar")) return desinstalar();
    if (args && n == 2 && !wcscmp(args[1], L"--restaurar")) return restaurarWindows();
    if (args && (n == 3 || n == 4) && !wcscmp(args[1], L"--copia")) return copiaDeSeguridad(args[2], n == 4 ? args[3] : L"");
    LocalFree(args);

    CreateMutexW(nullptr, TRUE, REPISA_NOMBRE(L"Local\\AppsBy-S.Repisa"));
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxW(nullptr, L"Repisa ya está en marcha.\n\nLos cambios de config.json se aplican solos. Para cerrarla: clic derecho en un panel y «Salir».", L"Repisa", MB_ICONINFORMATION | MB_SETFOREGROUND);
        return 0;
    }
    g_inst = inst;
    const std::wstring carpeta = carpetaPrograma();
    g_exe.resize(32768); g_exe.resize(GetModuleFileNameW(nullptr, g_exe.data(), 32768)); g_exe.shrink_to_fit();
    g_ruta = carpeta + L"config.json";
    g_cfg = cargarConfig(g_ruta);

    registrar(kClaseControl, procControl); registrar(kClasePanel, procPanel, CS_DBLCLKS); registrar(kClaseSombra, procSombra);
    registrar(kClaseGuia, DefWindowProcW, 0, CreateSolidBrush(RGB(0x4C, 0xC2, 0xFF))); registrar(kClaseAviso, DefWindowProcW);
    g_barraCreada = RegisterWindowMessageW(L"TaskbarCreated");
    // No es una ventana «solo de mensajes» porque esas no reciben los avisos generales de Windows.
    g_control = CreateWindowExW(WS_EX_TOOLWINDOW, kClaseControl, L"Repisa", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!g_control) return 1;
    WTSRegisterSessionNotification(g_control, NOTIFY_FOR_THIS_SESSION);
    g_avisoPantalla = RegisterPowerSettingNotification(g_control, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
    poblar(); conectar();
    if (marcado("ocultar_iconos")) lanzar(L"--iconos ocultar");
    lanzar(L"--copia auto");

    // Windows avisa cuando cambia algo en la carpeta de config.json. Es una espera, no un sondeo.
    HANDLE cambios = FindFirstChangeNotificationW(carpeta.c_str(), FALSE, FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME);
    if (cambios == INVALID_HANDLE_VALUE) cambios = nullptr;
    for (bool fin = false; !fin;) {
        HANDLE e[2]; DWORD hay = 0;
        if (cambios) e[hay++] = cambios;
        if (g_cambioFondo) e[hay++] = g_cambioFondo;
        if (const DWORD k = MsgWaitForMultipleObjectsEx(hay, e, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE); k < WAIT_OBJECT_0 + hay) {
            if (e[k] == cambios) {
                SetTimer(g_control, RelojArchivo, 250, nullptr);
                if (!FindNextChangeNotification(cambios)) { FindCloseChangeNotification(cambios); cambios = nullptr; }
            } else if (g_claveFondo) {
                RegNotifyChangeKeyValue(g_claveFondo, FALSE, REG_NOTIFY_CHANGE_LAST_SET, g_cambioFondo, TRUE);
                SetTimer(g_control, RelojFondo, 1500, nullptr);
            }
        }
        for (MSG m; !fin && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) {
            if (m.message == WM_QUIT) fin = true; else { TranslateMessage(&m); DispatchMessageW(&m); }
        }
    }
    if (cambios) FindCloseChangeNotification(cambios);
    g_vivos.clear(); soltarDibujo();
    OleUninitialize();
    return 0;
}
