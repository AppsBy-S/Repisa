// Editor visual. Se ejecuta como proceso aparte (Repisa.exe --editor <id>), así que al cerrarlo
// se libera toda su memoria. No toca config.json: pide los cambios al programa, que los aplica y guarda.
#include "config.h"
#include "iconos.h"
#include "mensajes.h"
#include "recursos.h"
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <uxtheme.h>
#include <wrl/client.h>
#pragma comment(lib, "comctl32")
#pragma comment(lib, "comdlg32")
#pragma comment(lib, "uxtheme")
#pragma comment(lib, "ole32")
using json::Valor;
using Microsoft::WRL::ComPtr;

namespace {

HINSTANCE g_inst;
HWND g_dlg, g_pag[4];   // Aspecto, Accesos, Estilos y Tracker (que ocupa la pestaña de Accesos)
int g_id = 0;
Valor g_panel, g_raiz;
bool g_rellenando = false;

struct Barra { int pagina, id; const char *grupo, *clave; int min, max, defecto; const wchar_t* unidad; };
constexpr Barra kBarras[] = {
    {0, IDC_OPACIDAD, nullptr, "opacidad", 0, 100, 72, L" %"}, {0, IDC_RADIO, nullptr, "radio", 0, 60, 18, L""},
    {0, IDC_MARCO_GROSOR, "marco", "grosor", 0, 12, 1, L""}, {0, IDC_MARCO_OPACIDAD, "marco", "opacidad", 0, 100, 35, L" %"},
    {0, IDC_SOMBRA_OPACIDAD, "sombra", "opacidad", 0, 100, 0, L" %"}, {0, IDC_SOMBRA_TAM, "sombra", "tamano", 4, 60, 18, L""},
    {0, IDC_ICONO, nullptr, "icono", 16, 128, 48, L" px"}, {0, IDC_SEPARACION, nullptr, "separacion", 0, 80, 16, L" px"}, {0, IDC_MARGEN, nullptr, "margen", 0, 80, 14, L" px"},
    {3, IDC_INTERVALO, "tracker", "cada", 1, 10, 2, L" s"}, {3, IDC_TEXTO_TAM, "tracker", "texto", 9, 24, 12, L" px"},
};

HWND de(int pagina, int id) { return GetDlgItem(g_pag[pagina], id); }

Valor grupo(const char* g) {
    const Valor* v = g_panel.buscar(g);
    if (v && v->tipo == Valor::Objeto) return *v;
    Valor n; n.tipo = Valor::Objeto; return n;
}

// Devuelve si se aceptó. Si se rechaza, el programa ya ha devuelto el estado real y los controles vuelven a él.
bool pedir(Valor m) {
    HWND c = FindWindowW(kClaseControl, nullptr);
    if (!c) { EndDialog(g_dlg, 0); return false; }
    m.poner("id", g_id);
    return enviar(c, m, 10000);
}
bool cambiarPanel(const char* clave, Valor v) {
    Valor cambio, m; cambio.poner(clave, v);
    m.poner("orden", "panel"); m.poner("panel", cambio);
    if (!pedir(std::move(m))) return false;
    g_panel.poner(clave, std::move(v));
    return true;
}
void cambiarRaiz(const char* clave, Valor v) {
    g_raiz.poner(clave, v);
    Valor m; m.poner("orden", "raiz"); m.poner(clave, std::move(v)); pedir(std::move(m));
}

// ---------------------------------------------------------------- Mostrar el estado

std::vector<Acceso> accesos() { return leerPanel(g_panel).accesos; }
Valor listaAccesos() { const Valor* l = g_panel.buscar("accesos"); return l && l->tipo == Valor::Lista ? *l : Valor::vacia(); }
std::wstring nombreEstilo(const Valor& e) { auto n = e.buscar("nombre"); return n && n->tipo == Valor::Texto ? ancho(n->texto) : L"(sin nombre)"; }
Valor* estilos() {
    if (auto l = g_raiz.buscar("estilos"); !l || l->tipo != Valor::Lista) g_raiz.poner("estilos", Valor::vacia());
    return g_raiz.buscar("estilos");
}

constexpr const char* kOrdenes[] = {"cpu", "ram", "gpu", "es"};
unsigned colorDe(int id) { const Panel p = leerPanel(g_panel); return id == IDC_FONDO ? p.fondo : id == IDC_ACENTO ? p.acento : p.colorMarco; }
void colocarPaginas();

void ponerTextoBarra(const Barra& b, int v) { SetWindowTextW(de(b.pagina, b.id + 20), (std::to_wstring(v) + b.unidad).c_str()); }

void botones() {
    const int n = int(SendMessageW(de(1, IDC_LISTA), LB_GETCOUNT, 0, 0)), s = int(SendMessageW(de(1, IDC_LISTA), LB_GETCURSEL, 0, 0));
    for (int id : {IDC_CAMBIAR, IDC_QUITAR}) EnableWindow(de(1, id), s >= 0);
    EnableWindow(de(1, IDC_SUBIR), s > 0); EnableWindow(de(1, IDC_BAJAR), s >= 0 && s < n - 1);
    const bool e = SendMessageW(de(2, IDC_LISTA), LB_GETCURSEL, 0, 0) >= 0;
    for (int id : {IDC_APLICAR, IDC_TODOS, IDC_ELIMINAR}) EnableWindow(de(2, id), e);
}

void llenarLista(HWND l, const std::vector<std::wstring>& t, int elegido = -2) {
    if (elegido == -2) elegido = int(SendMessageW(l, LB_GETCURSEL, 0, 0));
    SendMessageW(l, WM_SETREDRAW, FALSE, 0); SendMessageW(l, LB_RESETCONTENT, 0, 0);
    for (auto& s : t) SendMessageW(l, LB_ADDSTRING, 0, LPARAM(s.c_str()));
    SendMessageW(l, LB_SETCURSEL, WPARAM(std::min(elegido, int(t.size()) - 1)), 0);
    SendMessageW(l, WM_SETREDRAW, TRUE, 0); InvalidateRect(l, nullptr, TRUE);
}
void llenarAccesos(int elegido = -2) { std::vector<std::wstring> t; for (auto& a : accesos()) t.push_back(a.nombre.empty() ? a.destino : a.nombre); llenarLista(de(1, IDC_LISTA), t, elegido); botones(); }
void llenarEstilos(int elegido = -2) { std::vector<std::wstring> t; for (auto& e : estilos()->lista) t.push_back(nombreEstilo(e)); llenarLista(de(2, IDC_LISTA), t, elegido); botones(); }

void rellenar() {
    g_rellenando = true;
    SetWindowTextW(g_dlg, (L"Personalizar panel " + std::to_wstring(g_id)).c_str());
    for (auto& b : kBarras) {
        const Valor g = b.grupo ? grupo(b.grupo) : Valor(); const Valor* v = (b.grupo ? g : g_panel).buscar(b.clave);
        const int n = v && v->tipo == Valor::Numero ? int(std::lround(std::clamp(v->numero, -1e6, 1e6))) : b.defecto;
        SendMessageW(de(b.pagina, b.id), TBM_SETPOS, TRUE, n); ponerTextoBarra(b, n);
    }
    const Panel p = leerPanel(g_panel);
    CheckDlgButton(g_pag[0], IDC_CRISTAL, p.cristal); CheckDlgButton(g_pag[0], IDC_NOMBRES, p.medidas.nombres); InvalidateRect(de(0, IDC_FONDO), nullptr, TRUE); InvalidateRect(de(0, IDC_MARCO), nullptr, TRUE);
    llenarAccesos(); llenarEstilos();
    const bool t = p.tipo == Tipo::Tracker;
    TCITEMW k{TCIF_TEXT}; k.pszText = const_cast<PWSTR>(t ? L"Tracker" : p.tipo == Tipo::Archivos ? L"Archivos" : L"Accesos"); TabCtrl_SetItem(GetDlgItem(g_dlg, IDC_PESTANAS), 1, &k);
    for (int id : {IDC_ICONO, IDC_SEPARACION, IDC_NOMBRES}) EnableWindow(de(0, id), !t);
    CheckRadioButton(g_pag[3], IDC_SIEMPRE, IDC_ALPULSAR, p.siempre ? IDC_SIEMPRE : IDC_ALPULSAR); EnableWindow(de(3, IDC_INTERVALO), p.siempre);
    SendMessageW(de(3, IDC_ORDEN), CB_SETCURSEL, WPARAM(p.orden), 0); InvalidateRect(de(3, IDC_ACENTO), nullptr, TRUE); colocarPaginas();
    Config c; c.doc = g_raiz; leerGeneral(c);
    CheckDlgButton(g_pag[2], IDC_UNCLIC, c.unClic); CheckDlgButton(g_pag[2], IDC_GUIAS, c.guias);
    g_rellenando = false;
}

// ---------------------------------------------------------------- Diálogos auxiliares

struct Pedido { const wchar_t *titulo, *etiqueta; std::wstring a, b; };

std::wstring textoDe(HWND d, int id) {
    HWND h = GetDlgItem(d, id); std::wstring s(size_t(GetWindowTextLengthW(h)) + 1, L'\0');
    s.resize(GetWindowTextW(h, s.data(), int(s.size())));
    const size_t i = s.find_first_not_of(L" \t\""); if (i == s.npos) return {};
    return s.substr(i, s.find_last_not_of(L" \t\"") - i + 1);
}

INT_PTR CALLBACK procPedir(HWND d, UINT m, WPARAM w, LPARAM l) {
    auto* p = reinterpret_cast<Pedido*>(GetWindowLongPtrW(d, DWLP_USER));
    if (m == WM_INITDIALOG) {
        SetWindowLongPtrW(d, DWLP_USER, l); p = reinterpret_cast<Pedido*>(l);
        SetWindowTextW(d, p->titulo); SetDlgItemTextW(d, IDC_TEXTO1, p->a.c_str()); SetDlgItemTextW(d, IDC_TEXTO2, p->b.c_str());
        if (p->etiqueta) SetDlgItemTextW(d, IDC_ETIQUETA2, p->etiqueta);
        else for (int id : {IDC_ETIQUETA2, IDC_TEXTO2}) ShowWindow(GetDlgItem(d, id), SW_HIDE);
        return TRUE;
    }
    if (m != WM_COMMAND) return FALSE;
    if (LOWORD(w) == IDCANCEL) EndDialog(d, 0);
    if (LOWORD(w) == IDOK) {
        p->a = textoDe(d, IDC_TEXTO1); p->b = textoDe(d, IDC_TEXTO2);
        if (p->etiqueta ? p->b.empty() : p->a.empty()) { MessageBeep(MB_ICONWARNING); SetFocus(GetDlgItem(d, p->etiqueta ? IDC_TEXTO2 : IDC_TEXTO1)); return TRUE; }
        EndDialog(d, 1);
    }
    return TRUE;
}
bool preguntar(Pedido& p) { return DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_PEDIR), g_dlg, procPedir, LPARAM(&p)) == 1; }

std::vector<Acceso> appsInstaladas() {
    std::vector<Acceso> r; ComPtr<IShellItem> f; ComPtr<IEnumShellItems> e;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&f))) || FAILED(f->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&e)))) return r;
    for (ComPtr<IShellItem> s; e->Next(1, &s, nullptr) == S_OK; s.Reset()) {
        PWSTR n = nullptr, id = nullptr;
        if (SUCCEEDED(s->GetDisplayName(SIGDN_NORMALDISPLAY, &n)) && SUCCEEDED(s->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &id))) r.push_back({n, std::wstring(L"shell:AppsFolder\\") + id});
        CoTaskMemFree(n); CoTaskMemFree(id);
    }
    return r;
}

struct Apps { std::vector<Acceso> todas, elegidas; };

void filtrar(HWND d, const Apps& a) {
    const std::wstring b = textoDe(d, IDC_TEXTO1); HWND l = GetDlgItem(d, IDC_LISTA);
    SendMessageW(l, WM_SETREDRAW, FALSE, 0); SendMessageW(l, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < a.todas.size(); ++i)
        if (b.empty() || FindNLSStringEx(LOCALE_NAME_USER_DEFAULT, FIND_FROMSTART | LINGUISTIC_IGNORECASE | LINGUISTIC_IGNOREDIACRITIC, a.todas[i].nombre.c_str(), -1, b.c_str(), -1, nullptr, nullptr, nullptr, 0) >= 0) {
            const auto k = SendMessageW(l, LB_ADDSTRING, 0, LPARAM(a.todas[i].nombre.c_str())); SendMessageW(l, LB_SETITEMDATA, WPARAM(k), LPARAM(i));
        }
    SendMessageW(l, WM_SETREDRAW, TRUE, 0); InvalidateRect(l, nullptr, TRUE);
}

INT_PTR CALLBACK procApps(HWND d, UINT m, WPARAM w, LPARAM l) {
    auto* a = reinterpret_cast<Apps*>(GetWindowLongPtrW(d, DWLP_USER));
    if (m == WM_INITDIALOG) { SetWindowLongPtrW(d, DWLP_USER, l); filtrar(d, *reinterpret_cast<Apps*>(l)); return TRUE; }
    if (m != WM_COMMAND) return FALSE;
    const int id = LOWORD(w);
    if (id == IDC_TEXTO1 && HIWORD(w) == EN_CHANGE && a) filtrar(d, *a);
    if (id == IDCANCEL) EndDialog(d, 0);
    if (id == IDOK || (id == IDC_LISTA && HIWORD(w) == LBN_DBLCLK)) {
        HWND h = GetDlgItem(d, IDC_LISTA); std::vector<int> s(size_t(std::max<LRESULT>(0, SendMessageW(h, LB_GETSELCOUNT, 0, 0))));
        if (s.empty() && SendMessageW(h, LB_GETCOUNT, 0, 0) == 1) s.push_back(0);   // solo queda un resultado
        else SendMessageW(h, LB_GETSELITEMS, s.size(), LPARAM(s.data()));
        for (int i : s) a->elegidas.push_back(a->todas[size_t(SendMessageW(h, LB_GETITEMDATA, WPARAM(i), 0))]);
        if (a->elegidas.empty()) MessageBeep(MB_ICONWARNING); else EndDialog(d, 1);
    }
    return TRUE;
}

// ---------------------------------------------------------------- Accesos

Valor aJson(const Acceso& a) { Valor x; x.poner("nombre", estrecho(a.nombre)); x.poner("destino", estrecho(a.destino)); return x; }

void anadir(const std::vector<Acceso>& nuevos) {
    Valor l = listaAccesos(); for (auto& a : nuevos) l.lista.push_back(aJson(a));
    const int n = int(l.lista.size());
    if (!nuevos.empty() && cambiarPanel("accesos", std::move(l))) llenarAccesos(n - 1);
}

void elegirArchivos(bool carpeta) {
    ComPtr<IFileOpenDialog> f; FILEOPENDIALOGOPTIONS o = 0; ComPtr<IShellItemArray> l; DWORD n = 0;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) return;
    f->GetOptions(&o); f->SetOptions(o | FOS_NODEREFERENCELINKS | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM | (carpeta ? FOS_PICKFOLDERS : 0));
    f->SetOkButtonLabel(L"Añadir");
    if (f->Show(g_dlg) != S_OK || FAILED(f->GetResults(&l))) return;
    l->GetCount(&n); std::vector<Acceso> a;
    for (DWORD i = 0; i < n; ++i) {
        ComPtr<IShellItem> s; PWSTR r = nullptr, t = nullptr;
        if (SUCCEEDED(l->GetItemAt(i, &s)) && SUCCEEDED(s->GetDisplayName(SIGDN_FILESYSPATH, &r)) && SUCCEEDED(s->GetDisplayName(SIGDN_NORMALDISPLAY, &t)))
            if (auto d = importarDestino(r); !d.empty()) a.push_back({nombreBonito(t), d});
        CoTaskMemFree(r); CoTaskMemFree(t);
    }
    anadir(a);
}

void ordenAccesos(int id) {
    const int s = int(SendMessageW(de(1, IDC_LISTA), LB_GETCURSEL, 0, 0)); Valor l = listaAccesos(); const int n = int(l.lista.size());
    switch (id) {
        case IDC_APP: {
            SetCursor(LoadCursorW(nullptr, IDC_WAIT)); Apps a; a.todas = appsInstaladas();
            if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_APPS), g_dlg, procApps, LPARAM(&a)) == 1) anadir(a.elegidas);
            return;
        }
        case IDC_ARCHIVO: elegirArchivos(false); return;
        case IDC_CARPETA: elegirArchivos(true); return;
        case IDC_WEB: {
            Pedido p{L"Añadir web", L"Dirección", L"", L"https://"};
            while (preguntar(p)) {
                if (p.b.find(L"://") == p.b.npos) p.b = L"https://" + p.b;
                if (!esWeb(p.b) || p.b.size() < 10) { MessageBoxW(g_dlg, L"Escribe una dirección web que empiece por https:// o http://.", L"Repisa", MB_ICONWARNING); continue; }
                if (p.a.empty()) { p.a = p.b.substr(p.b.find(L"//") + 2); p.a = p.a.substr(0, p.a.find(L'/')); }
                anadir({{p.a, p.b}}); return;
            }
            return;
        }
    }
    if (s < 0 || s >= n) return;
    int queda = s;
    if (id == IDC_QUITAR) l.lista.erase(l.lista.begin() + s);
    else if (id == IDC_SUBIR && s > 0) std::swap(l.lista[s], l.lista[queda = s - 1]);
    else if (id == IDC_BAJAR && s < n - 1) std::swap(l.lista[s], l.lista[queda = s + 1]);
    else if (id == IDC_CAMBIAR) {
        const Acceso a = accesos()[s]; Pedido p{L"Cambiar acceso", L"Destino", a.nombre, a.destino};
        if (!preguntar(p)) return;
        l.lista[s].poner("nombre", estrecho(p.a)); l.lista[s].poner("destino", estrecho(p.b));
    } else return;
    if (cambiarPanel("accesos", std::move(l))) llenarAccesos(queda);
}

// ---------------------------------------------------------------- Aspecto y estilos

void elegirColor(int id) {
    static COLORREF propios[16] = {RGB(0x1E, 0x24, 0x30), RGB(255, 255, 255), RGB(0x8C, 0xC6, 0x3F), RGB(0, 0xA9, 0x9D), RGB(0xF7, 0x93, 0x1E), RGB(0xC6, 0x9C, 0x6D), RGB(0xD4, 0x14, 0x5A), RGB(0x1B, 0x14, 0x64),
                                   RGB(0, 0x71, 0xBC), RGB(0x29, 0xAB, 0xE2), RGB(0, 0x92, 0x45), RGB(128, 128, 128), RGB(64, 64, 64), RGB(0, 0, 0), RGB(255, 255, 255), RGB(255, 255, 255)};
    const unsigned c = colorDe(id);
    CHOOSECOLORW k{sizeof k}; k.hwndOwner = g_dlg; k.lpCustColors = propios; k.rgbResult = RGB(c >> 16 & 255, c >> 8 & 255, c & 255); k.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&k)) return;
    char t[8]; sprintf_s(t, "#%02X%02X%02X", GetRValue(k.rgbResult), GetGValue(k.rgbResult), GetBValue(k.rgbResult));
    if (id == IDC_FONDO) cambiarPanel("fondo", t);
    else { const bool a = id == IDC_ACENTO; Valor g = grupo(a ? "tracker" : "marco"); g.poner(a ? "acento" : "color", t); cambiarPanel(a ? "tracker" : "marco", std::move(g)); }
    InvalidateRect(de(id == IDC_ACENTO ? 3 : 0, id), nullptr, TRUE);
}

void ordenEstilos(int id) {
    Valor* l = estilos(); const int s = int(SendMessageW(de(2, IDC_LISTA), LB_GETCURSEL, 0, 0));
    if (id == IDC_GUARDAR) {
        Pedido p{L"Guardar estilo", nullptr, s >= 0 ? nombreEstilo(l->lista[s]) : L"Mi estilo", L""};
        if (!preguntar(p)) return;
        Valor e; e.poner("nombre", estrecho(p.a));
        for (auto k : kClavesEstilo) if (auto x = g_panel.buscar(k)) e.poner(k, *x);
        auto i = std::find_if(l->lista.begin(), l->lista.end(), [&](const Valor& x) { return !_wcsicmp(nombreEstilo(x).c_str(), p.a.c_str()); });
        if (i != l->lista.end()) {
            if (MessageBoxW(g_dlg, (L"Ya existe «" + p.a + L"». ¿Quieres sustituirlo?").c_str(), L"Repisa", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
            *i = std::move(e);
        } else { l->lista.push_back(std::move(e)); i = l->lista.end() - 1; }
        const int queda = int(i - l->lista.begin());
        cambiarRaiz("estilos", Valor(*l)); llenarEstilos(queda); return;
    }
    if (s < 0 || s >= int(l->lista.size())) return;
    const Valor e = l->lista[s];
    if (id == IDC_ELIMINAR) {
        if (MessageBoxW(g_dlg, (L"¿Eliminar el estilo «" + nombreEstilo(e) + L"»? Los paneles que lo usan no cambian.").c_str(), L"Repisa", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        l->lista.erase(l->lista.begin() + s); cambiarRaiz("estilos", Valor(*l)); llenarEstilos(); return;
    }
    Valor m;
    if (id == IDC_TODOS) { m.poner("orden", "todos"); m.poner("estilo", e); pedir(std::move(m)); return; }   // el programa devuelve el estado nuevo
    Valor c; c.tipo = Valor::Objeto; for (auto k : kClavesEstilo) if (auto x = e.buscar(k)) c.poner(k, *x);
    m.poner("orden", "panel"); m.poner("panel", c);
    if (pedir(std::move(m))) { for (auto& [k, x] : c.objeto) g_panel.poner(k, x); rellenar(); }
}

// ---------------------------------------------------------------- Ventanas

INT_PTR CALLBACK procPagina(HWND d, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_INITDIALOG) { EnableThemeDialogTexture(d, ETDT_ENABLETAB); return FALSE; }
    if (m == WM_HSCROLL && l && !g_rellenando) {
        for (auto& b : kBarras) if (de(b.pagina, b.id) == HWND(l)) {
            const int v = int(SendMessageW(HWND(l), TBM_GETPOS, 0, 0)); ponerTextoBarra(b, v);
            if (b.grupo) { Valor g = grupo(b.grupo); if (auto x = g.buscar(b.clave); x && x->tipo == Valor::Numero && x->numero == v) break; g.poner(b.clave, v); cambiarPanel(b.grupo, std::move(g)); }
            else { if (auto x = g_panel.buscar(b.clave); x && x->tipo == Valor::Numero && x->numero == v) break; cambiarPanel(b.clave, v); }
        }
        return TRUE;
    }
    if (m == WM_DRAWITEM) {
        const auto& i = *reinterpret_cast<DRAWITEMSTRUCT*>(l); const unsigned c = colorDe(int(i.CtlID));
        HBRUSH b = CreateSolidBrush(RGB(c >> 16 & 255, c >> 8 & 255, c & 255)); FillRect(i.hDC, &i.rcItem, b); DeleteObject(b);
        FrameRect(i.hDC, &i.rcItem, GetSysColorBrush(COLOR_WINDOWTEXT));
        if (i.itemState & ODS_FOCUS) { RECT r = i.rcItem; InflateRect(&r, -3, -3); DrawFocusRect(i.hDC, &r); }
        return TRUE;
    }
    if (m != WM_COMMAND || g_rellenando) return FALSE;
    const int id = LOWORD(w), aviso = HIWORD(w);
    if (id == IDC_LISTA) {
        if (aviso == LBN_SELCHANGE) botones();
        if (aviso == LBN_DBLCLK) { if (d == g_pag[1]) ordenAccesos(IDC_CAMBIAR); else ordenEstilos(IDC_APLICAR); }
    } else if (id == IDC_ORDEN) {
        if (const auto s = SendMessageW(HWND(l), CB_GETCURSEL, 0, 0); aviso == CBN_SELCHANGE && s >= 0 && s < 4) { Valor g = grupo("tracker"); g.poner("orden", kOrdenes[s]); cambiarPanel("tracker", std::move(g)); }
    } else if (aviso == BN_CLICKED) {
        if (id == IDC_FONDO || id == IDC_MARCO || id == IDC_ACENTO) elegirColor(id);
        else if (id == IDC_SIEMPRE || id == IDC_ALPULSAR) { Valor g = grupo("tracker"); g.poner("siempre", id == IDC_SIEMPRE); cambiarPanel("tracker", std::move(g)); EnableWindow(de(3, IDC_INTERVALO), id == IDC_SIEMPRE); }
        else if (id == IDC_CRISTAL) cambiarPanel("cristal", IsDlgButtonChecked(d, id) == BST_CHECKED);
        else if (id == IDC_NOMBRES) cambiarPanel("nombres", IsDlgButtonChecked(d, id) == BST_CHECKED);
        else if (id == IDC_UNCLIC) cambiarRaiz("abrir_con", IsDlgButtonChecked(d, id) == BST_CHECKED ? "un_clic" : "doble_clic");
        else if (id == IDC_GUIAS) cambiarRaiz("guias", IsDlgButtonChecked(d, id) == BST_CHECKED);
        else if (id >= IDC_APP && id <= IDC_QUITAR) ordenAccesos(id);
        else if (id >= IDC_APLICAR && id <= IDC_ELIMINAR) ordenEstilos(id);
    }
    return TRUE;
}

void colocarPaginas() {
    HWND t = GetDlgItem(g_dlg, IDC_PESTANAS); RECT r; GetWindowRect(t, &r); MapWindowPoints(nullptr, g_dlg, reinterpret_cast<POINT*>(&r), 2);
    TabCtrl_AdjustRect(t, FALSE, &r); int s = TabCtrl_GetCurSel(t); if (s == 1 && leerPanel(g_panel).tipo == Tipo::Tracker) s = 3;
    for (int i = 0; i < 4; ++i) if (g_pag[i]) SetWindowPos(g_pag[i], HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | (i == s ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}

INT_PTR CALLBACK procEditor(HWND d, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_INITDIALOG: {
            g_dlg = d; HWND t = GetDlgItem(d, IDC_PESTANAS); int i = 0;
            for (auto n : {L"Aspecto", L"Accesos", L"Estilos y opciones"}) { TCITEMW k{TCIF_TEXT}; k.pszText = const_cast<PWSTR>(n); TabCtrl_InsertItem(t, i++, &k); }
            i = 0; for (int id : {IDD_ASPECTO, IDD_ACCESOS, IDD_ESTILOS, IDD_TRACKER}) g_pag[i++] = CreateDialogParamW(g_inst, MAKEINTRESOURCEW(id), d, procPagina, 0);
            for (auto& b : kBarras) SendMessageW(de(b.pagina, b.id), TBM_SETRANGE, TRUE, MAKELPARAM(b.min, b.max));
            for (auto n : {L"CPU", L"RAM", L"GPU", L"Lectura y escritura"}) SendMessageW(de(3, IDC_ORDEN), CB_ADDSTRING, 0, LPARAM(n));
            colocarPaginas();
            Valor q; q.poner("orden", "leer");
            if (!pedir(std::move(q))) { MessageBoxW(d, L"Repisa no está en marcha.", L"Repisa", MB_ICONWARNING); EndDialog(d, 0); return TRUE; }
            SetForegroundWindow(d);
            return TRUE;
        }
        case WM_COPYDATA: {
            const auto v = recibir(l); const Valor *id = v ? v->buscar("id") : nullptr, *p = v ? v->buscar("panel") : nullptr, *ver = v ? v->buscar("mostrar") : nullptr;
            if (id && p && id->tipo == Valor::Numero && (int(id->numero) == g_id || (ver && ver->logico))) {
                g_id = int(id->numero); g_panel = *p;
                for (auto k : {"abrir_con", "guias", "estilos"}) if (auto x = v->buscar(k)) g_raiz.poner(k, *x);
                rellenar();
            }
            SetWindowLongPtrW(d, DWLP_MSGRESULT, 1); return TRUE;
        }
        case WM_NOTIFY: if (reinterpret_cast<NMHDR*>(l)->code == TCN_SELCHANGE) colocarPaginas(); return FALSE;
        case WM_SIZE: if (w != SIZE_MINIMIZED && g_pag[3]) colocarPaginas(); return FALSE;
        case WM_COMMAND: if (LOWORD(w) == IDCANCEL) { EndDialog(d, 0); return TRUE; } return FALSE;
        case WM_CLOSE: EndDialog(d, 0); return TRUE;
    }
    return FALSE;
}

} // namespace

int ejecutarEditor(HINSTANCE inst, int id) {
    if (FindWindowW(kClaseEditor, nullptr)) return 0;
    g_inst = inst; g_id = id;
    INITCOMMONCONTROLSEX i{sizeof i, ICC_BAR_CLASSES | ICC_TAB_CLASSES | ICC_STANDARD_CLASSES}; InitCommonControlsEx(&i);
    WNDCLASSEXW c{sizeof c}; c.lpfnWndProc = DefDlgProcW; c.cbWndExtra = DLGWINDOWEXTRA; c.hInstance = inst; c.hCursor = LoadCursorW(nullptr, IDC_ARROW); c.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    c.hbrBackground = GetSysColorBrush(COLOR_BTNFACE); c.lpszClassName = kClaseEditor; RegisterClassExW(&c);
    return DialogBoxParamW(inst, MAKEINTRESOURCEW(IDD_EDITOR), nullptr, procEditor, 0) < 0 ? 1 : 0;
}
