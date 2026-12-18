#include "copia.h"
#include "base64.h"
#include "config.h"
#include "iconos.h"
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <algorithm>
using json::Valor;
using Microsoft::WRL::ComPtr;

static constexpr size_t kGuardadas = 10;   // copias automáticas que se conservan

static int decir(const std::wstring& t, UINT tipo) { return MessageBoxW(nullptr, t.c_str(), L"Repisa", tipo | MB_SETFOREGROUND); }

// Solo archivos de enlace sueltos: una copia manipulada no puede escribir fuera de «accesos\».
static bool nombreSeguro(const std::wstring& n) {
    if (n.size() < 5 || n.size() > 200 || n.find_first_of(L"\\/:*?\"<>|") != n.npos || std::any_of(n.begin(), n.end(), [](wchar_t c) { return c < 32; })) return false;
    const std::wstring e = n.substr(n.size() - 4); return !_wcsicmp(e.c_str(), L".lnk") || !_wcsicmp(e.c_str(), L".url");
}

static std::wstring propio(const std::wstring& destino) {   // nombre dentro de «accesos\», o vacío
    if (_wcsnicmp(destino.c_str(), L"accesos\\", 8)) return {};
    const std::wstring n = destino.substr(8); return nombreSeguro(n) ? n : L"";
}

static bool leerActual(Valor& copia) {
    const std::wstring base = carpetaPrograma(); Config c; Valor accesos; accesos.tipo = Valor::Objeto;
    if (releer(base + L"config.json", "", c) != Lectura::Nueva) return false;
    for (auto& p : c.doc.buscar("paneles")->lista) for (auto& a : leerPanel(p).accesos)
        if (const auto n = propio(a.destino); !n.empty()) if (std::string s; leerArchivo(base + L"accesos\\" + n, s) == ERROR_SUCCESS) accesos.poner(estrecho(n), aBase64(s));
    SYSTEMTIME t; GetLocalTime(&t); wchar_t f[32]; swprintf_s(f, L"%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    copia.poner("repisa_copia", 1); copia.poner("fecha", estrecho(f)); copia.poner("config", std::move(c.doc)); copia.poner("accesos", std::move(accesos));
    return true;
}

static std::string texto(const Valor& v) { std::string s; json::escribir(s, v); return s + "\n"; }

static bool leerCopia(const std::wstring& ruta, Valor& v) {
    std::string s; if (leerArchivo(ruta, s) != ERROR_SUCCESS) return false;
    auto l = json::Lector(s).leer(); const Valor* n = l ? l->buscar("repisa_copia") : nullptr; const Valor* c = l ? l->buscar("config") : nullptr;
    if (!n || n->tipo != Valor::Numero || n->numero != 1 || !c || !configValida(*c)) return false;
    v = std::move(*l); return true;
}

static std::vector<std::wstring> automaticas() {   // de la más antigua a la más reciente
    std::vector<std::wstring> r; const std::wstring c = carpetaPrograma() + L"copias\\"; WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((c + L"repisa-????????-??????.json").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return r;
    do r.push_back(c + d.cFileName); while (FindNextFileW(h, &d));
    FindClose(h); std::sort(r.begin(), r.end()); return r;
}

static bool copiaAutomatica() {
    Valor v, ultima; if (!leerActual(v)) return false;
    auto hay = automaticas();
    auto igual = [&](const char* k) { const Valor *a = v.buscar(k), *b = ultima.buscar(k); return a && b && texto(*a) == texto(*b); };
    if (!hay.empty() && leerCopia(hay.back(), ultima) && igual("config") && igual("accesos")) return true;
    const std::wstring c = carpetaPrograma() + L"copias"; CreateDirectoryW(c.c_str(), nullptr);
    SYSTEMTIME t; GetLocalTime(&t); wchar_t f[64]; swprintf_s(f, L"\\repisa-%04d%02d%02d-%02d%02d%02d.json", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    if (!escribirArchivo(c + f, texto(v))) return false;
    hay = automaticas();
    for (size_t i = 0; i + kGuardadas < hay.size(); ++i) DeleteFileW(hay[i].c_str());
    return true;
}

static std::wstring elegir(bool guardar) {
    ComPtr<IFileDialog> f; ComPtr<IShellItem> s; PWSTR r = nullptr; FILEOPENDIALOGOPTIONS o = 0; const COMDLG_FILTERSPEC tipos[] = {{L"Copia de Repisa", L"*.json"}};
    if (FAILED(CoCreateInstance(guardar ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) return {};
    f->GetOptions(&o); f->SetOptions(o | FOS_FORCEFILESYSTEM); f->SetFileTypes(1, tipos); f->SetDefaultExtension(L"json");
    f->SetTitle(guardar ? L"Guardar una copia de Repisa" : L"Restaurar una copia de Repisa");
    if (guardar) {
        SYSTEMTIME t; GetLocalTime(&t); wchar_t n[64]; swprintf_s(n, L"Copia de Repisa %04d-%02d-%02d.json", t.wYear, t.wMonth, t.wDay); f->SetFileName(n);
        if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&s)))) f->SetDefaultFolder(s.Get());
    } else if (SUCCEEDED(SHCreateItemFromParsingName((carpetaPrograma() + L"copias").c_str(), nullptr, IID_PPV_ARGS(&s)))) f->SetFolder(s.Get());
    s.Reset(); std::wstring ruta;
    if (f->Show(nullptr) == S_OK && SUCCEEDED(f->GetResult(&s)) && SUCCEEDED(s->GetDisplayName(SIGDN_FILESYSPATH, &r))) ruta = r;
    CoTaskMemFree(r); return ruta;
}

static int restaurar(const std::wstring& archivo) {
    Valor v; const std::wstring base = carpetaPrograma();
    if (!leerCopia(archivo, v)) { decir(L"Ese archivo no es una copia de Repisa o está dañado. No se ha cambiado nada.", MB_ICONWARNING); return 1; }
    const Valor* f = v.buscar("fecha"); const auto paneles = v.buscar("config")->buscar("paneles")->lista.size();
    const std::wstring t = L"¿Restaurar esta copia" + (f && f->tipo == Valor::Texto ? L" del " + ancho(f->texto) : L"") + L"?\n\nPaneles en la copia: " + std::to_wstring(paneles) +
                           L"\n\nSustituye los paneles, estilos y opciones actuales. Antes se guarda una copia de lo que tienes ahora en la carpeta «copias».";
    if (decir(t, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return 0;
    if (GetFileAttributesW((base + L"config.json").c_str()) != INVALID_FILE_ATTRIBUTES && !copiaAutomatica() &&
        decir(L"No se ha podido guardar la configuración actual, quizá porque está dañada.\n\n¿Restaurar la copia de todas formas?", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return 1;
    int fallos = 0;
    if (const Valor* a = v.buscar("accesos"); a && a->tipo == Valor::Objeto && !a->objeto.empty()) {
        CreateDirectoryW((base + L"accesos").c_str(), nullptr);
        for (auto& [n, x] : a->objeto) {
            const std::wstring nombre = ancho(n); const auto datos = x.tipo == Valor::Texto ? deBase64(x.texto) : std::nullopt; std::string hay;
            if (!nombreSeguro(nombre) || !datos) { ++fallos; continue; }
            const std::wstring ruta = base + L"accesos\\" + nombre;
            if (leerArchivo(ruta, hay) == ERROR_SUCCESS && hay == *datos) continue;
            if (!escribirArchivo(ruta, *datos)) ++fallos;
        }
    }
    if (!escribirArchivo(base + L"config.json", texto(*v.buscar("config")))) { decir(L"No se ha podido escribir config.json. Los paneles siguen como estaban.", MB_ICONWARNING); return 1; }
    if (fallos) decir(L"Copia restaurada. Accesos directos que no se han podido recuperar: " + std::to_wstring(fallos) + L".", MB_ICONWARNING);
    return 0;   // si Repisa está abierta, ve el cambio y lo aplica sola
}

int copiaDeSeguridad(const std::wstring& orden, const std::wstring& archivo) {
    if (orden == L"auto") return copiaAutomatica() ? 0 : 1;
    const bool guardar = orden == L"guardar"; if (!guardar && orden != L"restaurar") return 2;
    const std::wstring ruta = archivo.empty() ? elegir(guardar) : archivo;
    if (ruta.empty()) return 0;
    if (!guardar) return restaurar(ruta);
    Valor v; const bool bien = leerActual(v) && escribirArchivo(ruta, texto(v));
    decir(bien ? L"Copia guardada en:\n" + ruta : L"No se ha podido guardar la copia.", bien ? MB_ICONINFORMATION : MB_ICONWARNING);
    return bien ? 0 : 1;
}
