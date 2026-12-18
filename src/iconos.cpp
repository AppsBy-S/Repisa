#include "iconos.h"
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <algorithm>
#pragma comment(lib, "shell32")
#pragma comment(lib, "ole32")
#pragma comment(lib, "shlwapi")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "user32")
using Microsoft::WRL::ComPtr;

std::wstring carpetaPrograma() {
    std::wstring r(32768, 0);
    r.resize(GetModuleFileNameW(nullptr, r.data(), DWORD(r.size())));
    return r.substr(0, r.rfind(L'\\') + 1);
}

std::wstring expandir(const std::wstring& d) {
    std::wstring r = d;
    if (const DWORD n = ExpandEnvironmentStringsW(d.c_str(), nullptr, 0)) {
        r.resize(n); ExpandEnvironmentStringsW(d.c_str(), r.data(), n); r.resize(n - 1);
    }
    if (!r.empty() && r.find(L':') == r.npos && !r.starts_with(L"\\\\")) r = carpetaPrograma() + r;
    return r;
}

bool esWeb(const std::wstring& d) { return !_wcsnicmp(d.c_str(), L"https://", 8) || !_wcsnicmp(d.c_str(), L"http://", 7); }
bool esPapelera(const std::wstring& d) { return !_wcsicmp(d.c_str(), L"shell:RecycleBinFolder"); }

static BITMAPINFO formato(int w, int h) {
    BITMAPINFO b{};
    b.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    return b;
}

// Copia un mapa de bits de 32 bits, centrado, en un cuadrado de `lado`.
static bool copiar(HBITMAP bmp, Icono& ic) {
    BITMAP b{};
    if (!GetObjectW(bmp, sizeof b, &b) || b.bmWidth < 1 || b.bmHeight < 1) return false;
    std::vector<unsigned> t(size_t(b.bmWidth) * b.bmHeight);
    BITMAPINFO f = formato(b.bmWidth, b.bmHeight);
    HDC dc = GetDC(nullptr);
    const int lineas = GetDIBits(dc, bmp, 0, b.bmHeight, t.data(), &f, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    if (lineas != b.bmHeight) return false;
    const bool sinAlfa = std::all_of(t.begin(), t.end(), [](unsigned p) { return p >> 24 == 0; });
    const int ox = (ic.lado - b.bmWidth) / 2, oy = (ic.lado - b.bmHeight) / 2;
    for (int y = 0; y < b.bmHeight; ++y) for (int x = 0; x < b.bmWidth; ++x) {
        const int X = x + ox, Y = y + oy;
        if (X < 0 || Y < 0 || X >= ic.lado || Y >= ic.lado) continue;
        const unsigned p = t[size_t(y) * b.bmWidth + x], a = sinAlfa ? 255 : p >> 24;
        ic.px[size_t(Y) * ic.lado + X] = a << 24 | std::min(p >> 16 & 255, a) << 16 | std::min(p >> 8 & 255, a) << 8 | std::min(p & 255, a);
    }
    return true;
}

static void generico(Icono& ic) {
    SHSTOCKICONINFO s{sizeof s};
    if (FAILED(SHGetStockIconInfo(SIID_DOCNOASSOC, SHGSI_ICON | SHGSI_LARGEICON, &s))) return;
    BITMAPINFO f = formato(ic.lado, ic.lado); void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    if (HBITMAP bmp = CreateDIBSection(dc, &f, DIB_RGB_COLORS, &bits, nullptr, 0)) {
        HGDIOBJ viejo = SelectObject(dc, bmp);
        DrawIconEx(dc, 0, 0, s.hIcon, ic.lado, ic.lado, 0, nullptr, DI_NORMAL);
        GdiFlush(); SelectObject(dc, viejo);
        copiar(bmp, ic);
        DeleteObject(bmp);
    }
    DeleteDC(dc); DestroyIcon(s.hIcon);
}

// Un .lnk puede existir y apuntar a algo que ya no está.
static bool destinoPerdido(const std::wstring& ruta) {
    if (ruta.size() < 4 || _wcsicmp(ruta.c_str() + ruta.size() - 4, L".lnk")) return false;
    ComPtr<IShellLinkW> l; ComPtr<IPersistFile> a; wchar_t t[1024]{};
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) || FAILED(l.As(&a)) || FAILED(a->Load(ruta.c_str(), STGM_READ)) ||
        l->GetPath(t, 1024, nullptr, 0) != S_OK || !t[0] || t[1] != L':') return false;
    const wchar_t raiz[] = {t[0], L':', L'\\', 0};
    if (GetDriveTypeW(raiz) != DRIVE_FIXED) return false;   // una unidad extraible o de red puede volver
    return GetFileAttributesW(t) == INVALID_FILE_ATTRIBUTES && (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND);
}

Icono cargarIcono(const std::wstring& destino, int lado) {
    Icono ic; ic.destino = destino; ic.lado = lado; ic.px.assign(size_t(lado) * lado, 0);
    std::wstring ruta = expandir(destino);
    if (esWeb(destino)) {   // las webs llevan el icono del navegador predeterminado
        wchar_t exe[1024]; DWORD n = 1024;
        if (SUCCEEDED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, L"https", L"open", exe, &n))) ruta = exe;
    }
    ComPtr<IShellItemImageFactory> f;
    if (ruta.empty() || FAILED(SHCreateItemFromParsingName(ruta.c_str(), nullptr, IID_PPV_ARGS(&f)))) {
        ic.existe = false; generico(ic); return ic;
    }
    HBITMAP bmp = nullptr;
    bool ok = SUCCEEDED(f->GetImage({lado, lado}, SIIGBF_ICONONLY, &bmp)) && copiar(bmp, ic);
    if (bmp) DeleteObject(bmp);
    if (!ok) generico(ic);
    ic.existe = !destinoPerdido(ruta);
    return ic;
}

int abrirDestino(const std::wstring& destino) {
    const std::wstring d = expandir(destino);
    if (esWeb(destino)) return INT_PTR(ShellExecuteW(nullptr, L"open", destino.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32 ? 0 : 1;
    PIDLIST_ABSOLUTE id = nullptr; SFGAOF tipo = 0;
    if (FAILED(SHParseDisplayName(d.c_str(), nullptr, &id, SFGAO_FOLDER | SFGAO_FILESYSTEM, &tipo))) {
        MessageBoxW(nullptr, (L"No se encuentra:\n" + d).c_str(), L"Repisa", MB_ICONWARNING | MB_SETFOREGROUND);
        return 1;
    }
    if ((tipo & SFGAO_FOLDER) && !(tipo & SFGAO_FILESYSTEM)) {
        // Carpetas virtuales, como la Papelera: ShellExecuteEx puede terminar bien sin mostrar nada si otro
        // programa gestiona las carpetas. El Explorador siempre sabe abrirlas.
        CoTaskMemFree(id);
        wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH);
        return INT_PTR(ShellExecuteW(nullptr, nullptr, (std::wstring(win) + L"\\explorer.exe").c_str(), d.c_str(), nullptr, SW_SHOWNORMAL)) > 32 ? 0 : 1;
    }
    std::wstring carpeta;
    if (d.size() > 2 && d[1] == L':') carpeta = d.substr(0, d.rfind(L'\\') + 1);
    SHELLEXECUTEINFOW e{sizeof e};
    e.fMask = SEE_MASK_IDLIST | SEE_MASK_NOASYNC;
    e.lpIDList = id; e.nShow = SW_SHOWNORMAL;
    e.lpDirectory = carpeta.empty() ? nullptr : carpeta.c_str();
    const BOOL ok = ShellExecuteExW(&e);
    CoTaskMemFree(id);
    return ok ? 0 : 1;
}

std::wstring nombreBonito(std::wstring n) {
    for (auto ext : {L".lnk", L".url", L".exe"})
        if (n.size() > 4 && !_wcsicmp(n.c_str() + n.size() - 4, ext)) { n.resize(n.size() - 4); break; }
    return n;
}

static bool esEnlace(const std::wstring& r) { return r.size() > 4 && (!_wcsicmp(r.c_str() + r.size() - 4, L".lnk") || !_wcsicmp(r.c_str() + r.size() - 4, L".url")); }

static bool leerPequeno(const std::wstring& ruta, std::string& s) {
    HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER t{}; DWORD n = 0; bool ok = GetFileSizeEx(h, &t) && t.QuadPart <= 1024 * 1024;
    if (ok) { s.resize(size_t(t.QuadPart)); ok = ReadFile(h, s.data(), DWORD(s.size()), &n, nullptr) && n == s.size(); }
    CloseHandle(h); return ok;
}

std::wstring copiaIgual(const std::wstring& ruta) {
    std::string a, b; if (!esEnlace(ruta) || !leerPequeno(ruta, a)) return {};
    const std::wstring base = carpetaPrograma(); std::wstring r; WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((base + L"accesos\\*" + ruta.substr(ruta.size() - 4)).c_str(), &d); if (h == INVALID_HANDLE_VALUE) return {};
    do if (d.nFileSizeLow == a.size() && leerPequeno(base + L"accesos\\" + d.cFileName, b) && a == b) r = std::wstring(L"accesos\\") + d.cFileName; while (r.empty() && FindNextFileW(h, &d));
    FindClose(h); return r;
}

std::wstring importarDestino(const std::wstring& ruta) {
    constexpr std::wstring_view apps = L"::{4234D49B-0245-4DF3-B780-3893943456E1}\\";
    if (!_wcsnicmp(ruta.c_str(), apps.data(), apps.size())) return L"shell:AppsFolder\\" + ruta.substr(apps.size());
    if (!_wcsicmp(ruta.c_str(), L"::{645FF040-5081-101B-9F08-00AA002F954E}")) return L"shell:RecycleBinFolder";
    const std::wstring ext = ruta.size() > 4 ? ruta.substr(ruta.size() - 4) : L"";
    if (_wcsicmp(ext.c_str(), L".lnk") && _wcsicmp(ext.c_str(), L".url")) return ruta;

    const std::wstring base = carpetaPrograma(), carpeta = base + L"accesos\\";
    if (!_wcsnicmp(ruta.c_str(), carpeta.c_str(), carpeta.size())) return ruta.substr(base.size());
    if (auto c = copiaIgual(ruta); !c.empty()) return c;
    CreateDirectoryW(carpeta.c_str(), nullptr);
    std::wstring nombre = ruta.substr(ruta.rfind(L'\\') + 1); nombre.resize(nombre.size() - 4);
    for (int i = 1; i < 1000; ++i) {
        const std::wstring f = L"accesos\\" + nombre + (i > 1 ? L" (" + std::to_wstring(i) + L")" : L"") + ext;
        if (CopyFileW(ruta.c_str(), (base + f).c_str(), TRUE)) return f;
        if (GetLastError() != ERROR_FILE_EXISTS) return {};
    }
    return {};
}
