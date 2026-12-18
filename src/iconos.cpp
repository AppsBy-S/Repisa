#include "iconos.h"
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <wincodec.h>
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

static bool esEnlace(const std::wstring& r) { return r.size() > 4 && (!_wcsicmp(r.c_str() + r.size() - 4, L".lnk") || !_wcsicmp(r.c_str() + r.size() - 4, L".url")); }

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

// Los accesos arrastrados desde Inicio no llevan ruta, sino el identificador de una app y una copia de dónde
// estaba su icono, que deja de valer cuando la app se actualiza. Se busca la app tal como está ahora y, si su
// identificador ha cambiado, por su nombre. Devuelve falso si ya no está.
static bool appDelEnlace(const std::wstring& ruta, std::wstring& app) {
    if (!esEnlace(ruta) || _wcsicmp(ruta.c_str() + ruta.size() - 4, L".lnk")) return true;
    ComPtr<IShellLinkW> l; ComPtr<IPersistFile> a; ComPtr<IShellItem> s, carpeta, padre, ahora; wchar_t t[1024]{}; PIDLIST_ABSOLUTE id = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) || FAILED(l.As(&a)) || FAILED(a->Load(ruta.c_str(), STGM_READ)) ||
        (l->GetPath(t, 1024, nullptr, SLGP_RAWPATH) == S_OK && t[0]) || l->GetIDList(&id) != S_OK || !id) return true;
    const HRESULT hr = SHCreateItemFromIDList(id, IID_PPV_ARGS(&s)); CoTaskMemFree(id);
    int orden = 1;
    if (FAILED(hr) || FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&carpeta))) ||
        FAILED(s->GetParent(&padre)) || padre->Compare(carpeta.Get(), SICHINT_CANONICAL, &orden) != S_OK) return true;   // no es una app
    auto texto = [](IShellItem* i, SIGDN tipo) { PWSTR n = nullptr; std::wstring r; if (SUCCEEDED(i->GetDisplayName(tipo, &n))) r = n; CoTaskMemFree(n); return r; };
    const std::wstring prefijo = L"shell:AppsFolder\\", clave = texto(s.Get(), SIGDN_PARENTRELATIVEPARSING), nombre = texto(s.Get(), SIGDN_NORMALDISPLAY);
    if (!clave.empty() && SUCCEEDED(SHCreateItemFromParsingName((prefijo + clave).c_str(), nullptr, IID_PPV_ARGS(&ahora)))) { app = prefijo + clave; return true; }
    ComPtr<IEnumShellItems> e;
    if (nombre.empty() || FAILED(carpeta->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&e)))) return true;
    for (ComPtr<IShellItem> x; e->Next(1, &x, nullptr) == S_OK; x.Reset())
        if (texto(x.Get(), SIGDN_NORMALDISPLAY) == nombre) { app = prefijo + texto(x.Get(), SIGDN_PARENTRELATIVEPARSING); return true; }
    return false;
}

// Con algunas escalas de pantalla, Windows da para ciertas apps una hoja en blanco en vez de su icono, sin avisar
// de ningún error. Cambia un poco con el tamaño, así que se reconoce por ser casi toda clara y sin ningún color.
// Si una app tiene de verdad un icono blanco, su logotipo también lo es y se deja el icono como está.
static bool pareceHoja(const Icono& ic) {
    int visibles = 0, claros = 0;
    for (const unsigned p : ic.px) {
        const int a = p >> 24, r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
        if (a <= 20) continue;
        const int menor = std::min({r, g, b});
        if (std::max({r, g, b}) - menor > 24) return false;
        ++visibles; claros += menor * 255 / a > 150;
    }
    return visibles && claros * 10 > visibles * 8;
}

// El logotipo que trae la propia app, recortado a lo que se ve y ajustado al tamaño pedido.
static bool logotipo(const std::wstring& app, Icono& ic) {
    static constexpr PROPERTYKEY kCarpeta{{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 15},
        kLogo{{0x86D40B4D, 0x9069, 0x443C, {0x81, 0x9A, 0x2A, 0x54, 0x09, 0x0D, 0xCC, 0xEC}}, 12};
    ComPtr<IShellItem2> s; PWSTR c = nullptr, l = nullptr; std::wstring ruta;
    if (SUCCEEDED(SHCreateItemFromParsingName(app.c_str(), nullptr, IID_PPV_ARGS(&s))) && SUCCEEDED(s->GetString(kCarpeta, &c)) && SUCCEEDED(s->GetString(kLogo, &l))) ruta = std::wstring(c) + L"\\" + l;
    CoTaskMemFree(c); CoTaskMemFree(l);
    ComPtr<IWICImagingFactory> w; ComPtr<IWICBitmapDecoder> d; ComPtr<IWICBitmapFrameDecode> m; ComPtr<IWICFormatConverter> k; UINT an = 0, al = 0;
    if (ruta.empty() || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&w))) ||
        FAILED(w->CreateDecoderFromFilename(ruta.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrame(0, &m)) ||
        FAILED(w->CreateFormatConverter(&k)) || FAILED(k->Initialize(m.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(k->GetSize(&an, &al)) || !an || !al || an > 2048 || al > 2048) return false;
    std::vector<unsigned> t(size_t(an) * al);
    if (FAILED(k->CopyPixels(nullptr, an * 4, UINT(t.size() * 4), reinterpret_cast<BYTE*>(t.data())))) return false;
    int x0 = int(an), y0 = int(al), x1 = -1, y1 = -1;
    for (int y = 0; y < int(al); ++y) for (int x = 0; x < int(an); ++x) if (t[size_t(y) * an + x] >> 24 > 8) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    if (x1 < 0) return false;
    const int lado = std::max(x1 - x0, y1 - y0) + 1, ox = (lado - (x1 - x0 + 1)) / 2, oy = (lado - (y1 - y0 + 1)) / 2;
    std::vector<unsigned> q(size_t(lado) * lado, 0);
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) q[size_t(y - y0 + oy) * lado + x - x0 + ox] = t[size_t(y) * an + x];
    ComPtr<IWICBitmap> b; ComPtr<IWICBitmapScaler> e; std::vector<unsigned> r(ic.px.size());
    if (FAILED(w->CreateBitmapFromMemory(lado, lado, GUID_WICPixelFormat32bppPBGRA, lado * 4, UINT(q.size() * 4), reinterpret_cast<BYTE*>(q.data()), &b)) || FAILED(w->CreateBitmapScaler(&e)) ||
        FAILED(e->Initialize(b.Get(), ic.lado, ic.lado, WICBitmapInterpolationModeFant)) || FAILED(e->CopyPixels(nullptr, ic.lado * 4, UINT(r.size() * 4), reinterpret_cast<BYTE*>(r.data())))) return false;
    ic.px = std::move(r); return true;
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
        ic.existe = ic.seguro = false; generico(ic); return ic;
    }
    std::wstring app;
    if (!appDelEnlace(ruta, app)) { ic.existe = ic.seguro = false; generico(ic); return ic; }
    if (!app.empty()) { ComPtr<IShellItemImageFactory> g; if (SUCCEEDED(SHCreateItemFromParsingName(app.c_str(), nullptr, IID_PPV_ARGS(&g)))) f = g; }
    HBITMAP bmp = nullptr;
    bool ok = SUCCEEDED(f->GetImage({lado, lado}, SIIGBF_ICONONLY, &bmp)) && copiar(bmp, ic);
    if (bmp) DeleteObject(bmp);
    if (ok && pareceHoja(ic)) {
        if (app.empty() && destino.starts_with(L"shell:AppsFolder\\")) app = destino;
        Icono otro = ic; HBITMAP mini = nullptr;
        if (!app.empty() && logotipo(app, otro) && !pareceHoja(otro)) ic.px = std::move(otro.px);
        else if (!app.empty()) {   // sin logotipo grande: la miniatura que da Windows, aunque sea más pequeña
            std::fill(otro.px.begin(), otro.px.end(), 0);
            if (SUCCEEDED(f->GetImage({lado, lado}, SIIGBF_RESIZETOFIT, &mini)) && copiar(mini, otro) && !pareceHoja(otro)) ic.px = std::move(otro.px);
            if (mini) DeleteObject(mini);
        }
    }
    if (!ok) { ic.seguro = false; generico(ic); }
    ic.existe = !destinoPerdido(ruta);
    return ic;
}

int abrirDestino(const std::wstring& destino) {
    std::wstring d = expandir(destino), app;
    if (!esWeb(destino) && appDelEnlace(d, app) && !app.empty()) d = app;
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
