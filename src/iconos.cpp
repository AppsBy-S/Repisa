#include "iconos.h"
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <algorithm>
#pragma comment(lib, "shell32")
#pragma comment(lib, "ole32")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "user32")
using Microsoft::WRL::ComPtr;

std::wstring expandir(const std::wstring& d) {
    const DWORD n = ExpandEnvironmentStringsW(d.c_str(), nullptr, 0);
    if (!n) return d;
    std::wstring r(n, L'\0');
    ExpandEnvironmentStringsW(d.c_str(), r.data(), n);
    r.resize(n - 1);
    return r;
}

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

Icono cargarIcono(const std::wstring& destino, int lado) {
    Icono ic; ic.lado = lado; ic.px.assign(size_t(lado) * lado, 0);
    ComPtr<IShellItemImageFactory> f;
    if (FAILED(SHCreateItemFromParsingName(expandir(destino).c_str(), nullptr, IID_PPV_ARGS(&f)))) {
        ic.existe = false; generico(ic); return ic;
    }
    HBITMAP bmp = nullptr;
    bool ok = SUCCEEDED(f->GetImage({lado, lado}, SIIGBF_ICONONLY, &bmp)) && copiar(bmp, ic);
    if (bmp) DeleteObject(bmp);
    if (!ok) generico(ic);
    return ic;
}

int abrirDestino(const std::wstring& destino) {
    const std::wstring d = expandir(destino);
    PIDLIST_ABSOLUTE id = nullptr;
    if (FAILED(SHParseDisplayName(d.c_str(), nullptr, &id, 0, nullptr))) {
        MessageBoxW(nullptr, (L"No se encuentra:\n" + d).c_str(), L"Repisa", MB_ICONWARNING | MB_SETFOREGROUND);
        return 1;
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
