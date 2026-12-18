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

std::string estrecho(std::wstring_view s) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string r(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), r.data(), n, nullptr, nullptr);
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

static Valor estilo(const char* nombre, const char* fondo, int opacidad, const char* marco, int opMarco, int sombra) {
    Valor e, m, s;
    m.poner("color", marco); m.poner("grosor", 1); m.poner("opacidad", opMarco);
    s.poner("opacidad", sombra); s.poner("tamano", 18);
    e.poner("nombre", nombre); e.poner("fondo", fondo); e.poner("opacidad", opacidad); e.poner("radio", 18);
    e.poner("marco", m); e.poner("sombra", s); e.poner("icono", 48); e.poner("separacion", 16); e.poner("margen", 14); e.poner("nombres", true);
    return e;
}

static Valor estilosIniciales() {
    Valor l = Valor::vacia();
    l.lista = {estilo("Oscuro", "#1E2430", 72, "#FFFFFF", 35, 30), estilo("Claro", "#FFFFFF", 92, "#000000", 25, 30),
               estilo("Transparente", "#000000", 0, "#FFFFFF", 0, 0), estilo("Verde", "#8CC63F", 100, "#000000", 60, 30),
               estilo("Turquesa", "#00A99D", 100, "#000000", 60, 30), estilo("Naranja", "#F7931E", 100, "#000000", 60, 30),
               estilo("Arena", "#C69C6D", 100, "#000000", 60, 30)};
    return l;
}

static Valor porDefecto() {
    Valor panel = estilosIniciales().lista[0], accesos = Valor::vacia(), raiz, paneles = Valor::vacia();
    std::erase_if(panel.objeto, [](auto& k) { return k.first == "nombre"; });
    for (auto [n, d] : {std::pair{"Papelera", "shell:RecycleBinFolder"}, {"Escritorio", "shell:Desktop"},
                        {"Explorador", "%windir%\\explorer.exe"}, {"Calculadora", "shell:AppsFolder\\Microsoft.WindowsCalculator_8wekyb3d8bbwe!App"}}) {
        Valor a; a.poner("nombre", n); a.poner("destino", d); accesos.lista.push_back(a);
    }
    for (auto [k, v] : {std::pair{"x", 60}, {"y", 60}, {"ancho", 320}, {"alto", 230}, {"ppp", 96}}) panel.poner(k, v);
    panel.poner("accesos", accesos);
    paneles.lista.push_back(panel);
    raiz.poner("version", 1); raiz.poner("abrir_con", "doble_clic"); raiz.poner("guias", true); raiz.poner("paneles", paneles);
    return raiz;
}

bool configValida(const Valor& doc) {
    const Valor* l = doc.buscar("paneles");
    return l && l->tipo == Valor::Lista && !l->lista.empty() &&
           std::all_of(l->lista.begin(), l->lista.end(), [](const Valor& p) { return p.tipo == Valor::Objeto; });
}

Panel leerPanel(const Valor& p) {
    const Panel d; Panel r;
    r.id = int(num(&p, "id", 0, 0, 1e9));
    r.caja = {int(num(&p, "x", d.caja.x, -32768, 32767)), int(num(&p, "y", d.caja.y, -32768, 32767)),
              int(num(&p, "ancho", d.caja.w, 1, 32767)), int(num(&p, "alto", d.caja.h, 1, 32767))};
    r.ppp = int(num(&p, "ppp", 96, 48, 960));
    r.medidas.icono = num(&p, "icono", 48, 16, 256);
    r.medidas.separacion = num(&p, "separacion", 16, 0, 200);
    r.medidas.margen = num(&p, "margen", 14, 0, 200);
    r.medidas.radio = num(&p, "radio", 18, 0, 200);
    r.fondo = color(&p, "fondo", d.fondo);
    r.opacidad = num(&p, "opacidad", 72, 0, 100) / 100;
    const Valor *m = p.buscar("marco"), *s = p.buscar("sombra");
    r.colorMarco = color(m, "color", d.colorMarco);
    r.medidas.marco = num(m, "grosor", 1, 0, 20);
    r.opacidadMarco = num(m, "opacidad", 35, 0, 100) / 100;
    r.opacidadSombra = num(s, "opacidad", 0, 0, 100) / 100;
    r.tamSombra = num(s, "tamano", 18, 1, 80);
    if (auto v = p.buscar("cristal"); v && v->tipo == Valor::Logico) r.cristal = v->logico;
    if (auto v = p.buscar("nombres"); v && v->tipo == Valor::Logico) r.medidas.nombres = v->logico;
    auto es = [](const Valor* v, const char* t) { return v && v->tipo == Valor::Texto && v->texto == t; };
    const Valor *tipo = p.buscar("tipo"), *k = p.buscar("tracker");
    if (es(tipo, "archivos")) { r.tipo = Tipo::Archivos; r.medidas.forma = distribucion::Forma::Lista; }
    if (es(tipo, "tracker")) {
        r.tipo = Tipo::Tracker; r.medidas.forma = distribucion::Forma::Monitor;
        if (auto v = k ? k->buscar("siempre") : nullptr; v && v->tipo == Valor::Logico) r.siempre = v->logico;
        r.intervalo = int(num(k, "cada", 2, 1, 60)); r.texto = r.medidas.texto = num(k, "texto", 12, 9, 24); r.acento = color(k, "acento", d.acento);
        const Valor* o = k ? k->buscar("orden") : nullptr;
        r.orden = es(o, "ram") ? Columna::Ram : es(o, "gpu") ? Columna::Gpu : es(o, "es") ? Columna::Es : Columna::Cpu;
        return r;   // no lleva accesos
    }
    // Se conservan todos los elementos, también los incompletos, para que los índices coincidan con el JSON.
    if (auto l = p.buscar("accesos"); l && l->tipo == Valor::Lista)
        for (auto& a : l->lista) {
            auto n = a.buscar("nombre"), t = a.buscar("destino");
            r.accesos.push_back({n && n->tipo == Valor::Texto ? ancho(n->texto) : L"", t && t->tipo == Valor::Texto ? ancho(t->texto) : L""});
        }
    return r;
}

void leerGeneral(Config& c) {
    const Valor *a = c.doc.buscar("abrir_con"), *g = c.doc.buscar("guias");
    c.unClic = a && a->tipo == Valor::Texto && a->texto == "un_clic";
    c.guias = !(g && g->tipo == Valor::Logico && !g->logico);
}

// Cada panel necesita un número propio para que el editor sepa cuál cambia.
static void completar(Config& c) {
    std::vector<int> usados; int siguiente = 1;
    auto& l = c.doc.buscar("paneles")->lista;
    for (auto& p : l) siguiente = std::max(siguiente, leerPanel(p).id + 1);
    for (auto& p : l) {
        int id = leerPanel(p).id;
        if (id < 1 || std::find(usados.begin(), usados.end(), id) != usados.end()) p.poner("id", id = siguiente++);
        usados.push_back(id);
    }
    if (auto e = c.doc.buscar("estilos"); !e || e->tipo != Valor::Lista) c.doc.poner("estilos", estilosIniciales());
    leerGeneral(c);
}

DWORD leerArchivo(const std::wstring& ruta, std::string& s) {
    HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return GetLastError();
    LARGE_INTEGER t{}; DWORD n = 0, e = ERROR_FILE_TOO_LARGE;
    if (GetFileSizeEx(h, &t) && t.QuadPart <= 4 * 1024 * 1024) {
        s.resize(size_t(t.QuadPart));
        e = ReadFile(h, s.data(), DWORD(s.size()), &n, nullptr) && n == s.size() ? ERROR_SUCCESS : ERROR_READ_FAULT;
    }
    CloseHandle(h);
    return e;
}

bool escribirArchivo(const std::wstring& ruta, const std::string& s) {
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

static bool apartarDanado(const std::wstring& ruta) {
    SYSTEMTIME t; GetLocalTime(&t); wchar_t s[64];
    swprintf_s(s, L".danado-%04d%02d%02d-%02d%02d%02d-%03d.json", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    return CopyFileW(ruta.c_str(), (ruta.substr(0, ruta.rfind(L'.')) + s).c_str(), TRUE);
}

Config cargarConfig(const std::wstring& ruta) {
    Config c; std::string s;
    const DWORD e = leerArchivo(ruta, s);
    if (e == ERROR_SUCCESS)
        if (auto v = json::Lector(s).leer(); v && configValida(*v)) { c.doc = std::move(*v); c.enDisco = std::move(s); completar(c); return c; }
    c.doc = porDefecto(); completar(c);
    // Si no se pudo leer (por ejemplo, está bloqueado), no se pisa lo que haya.
    c.sePuedeGuardar = e == ERROR_FILE_NOT_FOUND || e == ERROR_SUCCESS;
    c.enDisco = s;
    if (c.sePuedeGuardar) guardarConfig(c, ruta);
    return c;
}

Lectura releer(const std::wstring& ruta, const std::string& conocido, Config& nueva) {
    std::string s;
    if (leerArchivo(ruta, s) != ERROR_SUCCESS || s == conocido) return Lectura::SinCambios;
    auto v = json::Lector(s).leer();
    if (!v || !configValida(*v)) return Lectura::Danada;
    nueva = Config(); nueva.doc = std::move(*v); nueva.enDisco = std::move(s); completar(nueva);
    return Lectura::Nueva;
}

Guardado guardarConfig(Config& c, const std::wstring& ruta) {
    if (!c.sePuedeGuardar) return Guardado::Error;
    std::string o, hay; json::escribir(o, c.doc); o += '\n';
    const DWORD e = leerArchivo(ruta, hay);
    if (e == ERROR_SUCCESS) {
        auto v = json::Lector(hay).leer();
        const bool sano = v && configValida(*v);
        if (sano && hay != c.enDisco) return Guardado::CambiadoFuera;
        if (!sano && !apartarDanado(ruta)) return Guardado::Error;
        if (hay == o) return Guardado::Bien;
    } else if (e != ERROR_FILE_NOT_FOUND) return Guardado::Error;
    if (!escribirArchivo(ruta, o)) return Guardado::Error;
    c.enDisco = std::move(o);
    return Guardado::Bien;
}
