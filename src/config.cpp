#include "config.h"
#include <windows.h>
#include <cstdio>

using json::Valor;

std::wstring ancho(std::string_view s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring r(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), r.data(), n);
    return r;
}

static double num(const Valor* o, const char* k, double defecto, double min, double max) {
    const Valor* v = o ? o->buscar(k) : nullptr;
    return v && v->tipo == Valor::Numero ? std::clamp(v->numero, min, max) : defecto;
}
static unsigned color(const Valor* o, const char* k, unsigned defecto) {
    const Valor* v = o ? o->buscar(k) : nullptr;
    if (!v || v->tipo != Valor::Texto || v->texto.size() != 7 || v->texto[0] != '#') return defecto;
    unsigned c = 0; const char* f = v->texto.data() + 7;
    auto [p, e] = std::from_chars(v->texto.data() + 1, f, c, 16);
    return e == std::errc() && p == f ? c : defecto;
}

static Valor porDefecto() {
    Valor marco, panel, accesos, raiz, paneles;
    marco.poner("color", "#FFFFFF"); marco.poner("grosor", 1); marco.poner("opacidad", 35);
    accesos.tipo = Valor::Lista;
    for (auto [n, d] : {std::pair{"Papelera", "shell:RecycleBinFolder"}, {"Escritorio", "shell:Desktop"},
                        {"Explorador", "%windir%\\explorer.exe"}, {"Calculadora", "shell:AppsFolder\\Microsoft.WindowsCalculator_8wekyb3d8bbwe!App"}}) {
        Valor a; a.poner("nombre", n); a.poner("destino", d); accesos.lista.push_back(a);
    }
    for (auto [k, v] : {std::pair{"x", 60}, {"y", 60}, {"ancho", 320}, {"alto", 230}, {"ppp", 96}}) panel.poner(k, v);
    panel.poner("fondo", "#1E2430"); panel.poner("opacidad", 72); panel.poner("radio", 18);
    panel.poner("marco", marco); panel.poner("icono", 48); panel.poner("separacion", 16); panel.poner("margen", 14);
    panel.poner("nombres", true); panel.poner("accesos", accesos);
    paneles.tipo = Valor::Lista; paneles.lista.push_back(panel);
    raiz.poner("version", 1); raiz.poner("abrir_con", "doble_clic"); raiz.poner("paneles", paneles);
    return raiz;
}

static const Valor* primerPanel(const Valor& doc) {
    const Valor* l = doc.buscar("paneles");
    return l && l->tipo == Valor::Lista && !l->lista.empty() && l->lista[0].tipo == Valor::Objeto ? &l->lista[0] : nullptr;
}

static bool escribirAtomico(const std::wstring& ruta, const std::string& s) {
    const std::wstring tmp = ruta + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    const bool ok = WriteFile(h, s.data(), DWORD(s.size()), &n, nullptr) && n == s.size() && FlushFileBuffers(h);
    CloseHandle(h);
    if (ok && MoveFileExW(tmp.c_str(), ruta.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}

static void interpretar(Config& c) {
    const Valor& p = *primerPanel(c.doc);
    const Panel d;
    Panel& r = c.panel;
    r.caja = {int(num(&p, "x", d.caja.x, -32768, 32767)), int(num(&p, "y", d.caja.y, -32768, 32767)),
              int(num(&p, "ancho", d.caja.w, 1, 32767)), int(num(&p, "alto", d.caja.h, 1, 32767))};
    r.ppp = int(num(&p, "ppp", 96, 48, 960));
    r.medidas.icono = num(&p, "icono", 48, 16, 256);
    r.medidas.separacion = num(&p, "separacion", 16, 0, 200);
    r.medidas.margen = num(&p, "margen", 14, 0, 200);
    r.medidas.radio = num(&p, "radio", 18, 0, 200);
    r.fondo = color(&p, "fondo", d.fondo);
    r.opacidad = num(&p, "opacidad", 72, 0, 100) / 100;
    const Valor* m = p.buscar("marco");
    r.colorMarco = color(m, "color", d.colorMarco);
    r.medidas.marco = num(m, "grosor", 1, 0, 20);
    r.opacidadMarco = num(m, "opacidad", 35, 0, 100) / 100;
    if (auto v = p.buscar("nombres"); v && v->tipo == Valor::Logico) r.medidas.nombres = v->logico;
    if (auto l = p.buscar("accesos"); l && l->tipo == Valor::Lista)
        for (auto& a : l->lista) {
            auto n = a.buscar("nombre"), t = a.buscar("destino");
            if (t && t->tipo == Valor::Texto && !t->texto.empty())
                r.accesos.push_back({n && n->tipo == Valor::Texto ? ancho(n->texto) : L"", ancho(t->texto)});
        }
    if (auto v = c.doc.buscar("abrir_con"); v && v->tipo == Valor::Texto) c.unClic = v->texto == "un_clic";
}

Config cargarConfig(const std::wstring& ruta) {
    Config c;
    HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    const DWORD error = h == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    std::string s; bool leido = false;
    if (h != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER t{};
        if (GetFileSizeEx(h, &t) && t.QuadPart <= 4 * 1024 * 1024) {
            s.resize(size_t(t.QuadPart)); DWORD n = 0;
            leido = ReadFile(h, s.data(), DWORD(s.size()), &n, nullptr) && n == s.size();
        }
        CloseHandle(h);
    }
    if (leido) if (auto v = json::Lector(s).leer(); v && primerPanel(*v)) { c.doc = std::move(*v); interpretar(c); return c; }

    c.doc = porDefecto();
    interpretar(c);
    bool escribir = error == ERROR_FILE_NOT_FOUND;
    if (leido) {   // el archivo está dañado: se conserva una copia antes de sustituirlo
        SYSTEMTIME t; GetLocalTime(&t);
        wchar_t sufijo[64]; swprintf_s(sufijo, L".danado-%04d%02d%02d-%02d%02d%02d-%03d.json", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        escribir = CopyFileW(ruta.c_str(), (ruta.substr(0, ruta.rfind(L'.')) + sufijo).c_str(), TRUE);
    }
    c.sePuedeGuardar = escribir;   // si no se pudo leer o copiar, no se pisa lo que haya
    if (escribir) { std::string o; json::escribir(o, c.doc); o += '\n'; escribirAtomico(ruta, o); }
    return c;
}

bool guardarCaja(Config& c, const std::wstring& ruta) {
    if (!c.sePuedeGuardar) return false;
    for (auto& [k, v] : c.doc.objeto) if (k == "paneles") {
        Valor& p = v.lista[0]; const auto& b = c.panel.caja;
        p.poner("x", b.x); p.poner("y", b.y); p.poner("ancho", b.w); p.poner("alto", b.h); p.poner("ppp", c.panel.ppp);
    }
    std::string o; json::escribir(o, c.doc); o += '\n';
    return escribirAtomico(ruta, o);
}
