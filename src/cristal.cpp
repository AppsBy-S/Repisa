#include "cristal.h"
#include <windows.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <string>
using Microsoft::WRL::ComPtr;

static Cristal g_cristal;
static std::wstring g_clave;   // de qué imagen, ajuste y pantalla salió

const Cristal& cristal() { return g_cristal; }
void soltarCristal() { g_cristal = {}; g_clave.clear(); }

// Tres pasadas de media móvil. Los bordes se prolongan para que no se oscurezcan.
static void desenfocar(std::vector<unsigned>& p, int w, int h, int r) {
    std::vector<unsigned> t(size_t(std::max(w, h)));
    auto linea = [&](unsigned* q, int n, int paso) {
        auto en = [&](int i) { return q[size_t(std::clamp(i, 0, n - 1)) * paso]; };
        int s[3]{}; const int ancho = 2 * r + 1;
        for (int i = -r; i <= r; ++i) for (int c = 0; c < 3; ++c) s[c] += en(i) >> 8 * c & 255;
        for (int i = 0; i < n; ++i) {
            t[i] = 0xFF000000;
            for (int c = 0; c < 3; ++c) { t[i] |= unsigned((s[c] + ancho / 2) / ancho) << 8 * c; s[c] += int(en(i + r + 1) >> 8 * c & 255) - int(en(i - r) >> 8 * c & 255); }
        }
        for (int i = 0; i < n; ++i) q[size_t(i) * paso] = t[i];
    };
    for (int k = 0; k < 3; ++k) {
        for (int y = 0; y < h; ++y) linea(&p[size_t(y) * w], w, 1);
        for (int x = 0; x < w; ++x) linea(&p[x], h, w);
    }
}

static std::wstring fechaDe(const std::wstring& ruta) {
    WIN32_FILE_ATTRIBUTE_DATA d; if (ruta.empty() || !GetFileAttributesExW(ruta.c_str(), GetFileExInfoStandard, &d)) return {};
    return std::to_wstring(ULONGLONG(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime) + L":" + std::to_wstring(d.nFileSizeLow);
}

static void ponerImagen(const std::wstring& ruta, DESKTOP_WALLPAPER_POSITION pos, const RECT& m, unsigned liso, Cristal& c) {
    ComPtr<IWICImagingFactory> f; ComPtr<IWICBitmapDecoder> d; ComPtr<IWICBitmapFrameDecode> q; ComPtr<IWICBitmapScaler> e; ComPtr<IWICFormatConverter> k; UINT iw = 0, ih = 0;
    if (ruta.empty() || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) ||
        FAILED(f->CreateDecoderFromFilename(ruta.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrame(0, &q)) || FAILED(q->GetSize(&iw, &ih)) || !iw || !ih) return;
    RECT z = m;   // «Extender» reparte una sola imagen entre todas las pantallas
    if (pos == DWPOS_SPAN) { z.left = GetSystemMetrics(SM_XVIRTUALSCREEN); z.top = GetSystemMetrics(SM_YVIRTUALSCREEN); z.right = z.left + GetSystemMetrics(SM_CXVIRTUALSCREEN); z.bottom = z.top + GetSystemMetrics(SM_CYVIRTUALSCREEN); }
    const Ajuste a = pos == DWPOS_CENTER ? Ajuste::Centrar : pos == DWPOS_TILE ? Ajuste::Mosaico : pos == DWPOS_STRETCH ? Ajuste::Estirar : pos == DWPOS_FIT ? Ajuste::Ajustar : Ajuste::Rellenar;
    Sitio s = sitioDelFondo(a, z.right - z.left, z.bottom - z.top, iw, ih); s.x += z.left - m.left; s.y += z.top - m.top;
    const int w = std::max(1, int(std::lround(s.w / kPasoCristal))), h = std::max(1, int(std::lround(s.h / kPasoCristal))), x0 = int(std::lround(s.x / kPasoCristal)), y0 = int(std::lround(s.y / kPasoCristal));
    if (w > 8192 || h > 8192) return;
    std::vector<unsigned> t(size_t(w) * h);
    if (FAILED(f->CreateBitmapScaler(&e)) || FAILED(e->Initialize(q.Get(), w, h, WICBitmapInterpolationModeFant)) || FAILED(f->CreateFormatConverter(&k)) ||
        FAILED(k->Initialize(e.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(k->CopyPixels(nullptr, w * 4, UINT(t.size() * 4), reinterpret_cast<BYTE*>(t.data())))) return;
    for (int y = 0; y < c.h; ++y) for (int x = 0; x < c.w; ++x) {
        int u = x - x0, v = y - y0;
        if (a == Ajuste::Mosaico) { u = (u % w + w) % w; v = (v % h + h) % h; }
        if (u < 0 || v < 0 || u >= w || v >= h) continue;
        const unsigned p = t[size_t(v) * w + u], falta = 255 - (p >> 24); unsigned r = 0xFF000000;
        for (int n = 0; n < 24; n += 8) r |= std::min(255u, (p >> n & 255) + ((liso >> n & 255) * falta + 127) / 255) << n;   // las imágenes transparentes dejan ver el color
        c.px[size_t(y) * c.w + x] = r;
    }
}

bool prepararCristal(const RECT& m) {
    ComPtr<IDesktopWallpaper> d; std::wstring ruta; DESKTOP_WALLPAPER_POSITION pos = DWPOS_FILL; COLORREF liso = 0; UINT n = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) {
        d->GetPosition(&pos); d->GetBackgroundColor(&liso); d->GetMonitorDevicePathCount(&n);
        for (UINT i = 0; i < n; ++i) {
            PWSTR id = nullptr, r = nullptr; RECT q;
            if (SUCCEEDED(d->GetMonitorDevicePathAt(i, &id)) && d->GetMonitorRECT(id, &q) == S_OK && EqualRect(&q, &m) && SUCCEEDED(d->GetWallpaper(id, &r)) && r) ruta = r;
            CoTaskMemFree(id); CoTaskMemFree(r);
        }
    } else if (!g_cristal.px.empty()) return false;   // el Explorador no responde: se queda el que había
    if (!ruta.empty() && GetFileAttributesW(ruta.c_str()) == INVALID_FILE_ATTRIBUTES) {   // Windows guarda su propia copia
        wchar_t t[MAX_PATH]; const DWORD k = ExpandEnvironmentStringsW(L"%APPDATA%\\Microsoft\\Windows\\Themes\\TranscodedWallpaper", t, MAX_PATH);
        ruta = k && k <= MAX_PATH ? t : L"";
    }
    const std::wstring clave = ruta + L"|" + fechaDe(ruta) + L"|" + std::to_wstring(pos) + L"|" + std::to_wstring(liso) + L"|" + std::to_wstring(m.left) + L"," + std::to_wstring(m.top) + L"," + std::to_wstring(m.right) + L"," + std::to_wstring(m.bottom);
    if (clave == g_clave) return false;
    Cristal c; c.w = (m.right - m.left + kPasoCristal - 1) / kPasoCristal; c.h = (m.bottom - m.top + kPasoCristal - 1) / kPasoCristal;
    if (c.w < 1 || c.h < 1) return false;
    const unsigned color = 0xFF000000 | GetRValue(liso) << 16 | GetGValue(liso) << 8 | GetBValue(liso);
    c.px.assign(size_t(c.w) * c.h, color);
    ponerImagen(ruta, pos, m, color, c);
    desenfocar(c.px, c.w, c.h, 3);
    g_cristal = std::move(c); g_clave = clave;
    return true;
}
