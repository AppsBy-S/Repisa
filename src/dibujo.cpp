#include "dibujo.h"
#include <algorithm>
#include <cmath>
#include <vector>
#pragma comment(lib, "d2d1")
#pragma comment(lib, "dwrite")
using Microsoft::WRL::ComPtr;

static ComPtr<ID2D1Factory> g_d2d;
static ComPtr<IDWriteFactory> g_dw;

ID2D1Factory* fabricaD2D() {
    if (!g_d2d) D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_d2d.GetAddressOf());
    return g_d2d.Get();
}
IDWriteFactory* fabricaTexto() {
    if (!g_dw) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(g_dw.GetAddressOf()));
    return g_dw.Get();
}
void soltarDibujo() { g_dw.Reset(); g_d2d.Reset(); }

// Crea el mapa de bits, llama a `f` para rellenarlo y lo entrega a Windows. `f` devuelve si hay algo que mostrar.
static void conLienzo(HWND h, POINT pos, SIZE tam, const std::function<bool(HDC, unsigned*)>& f) {
    if (!h || tam.cx < 1 || tam.cy < 1) return;
    HDC dc = CreateCompatibleDC(nullptr); void* bits = nullptr;
    BITMAPINFO b{}; b.bmiHeader = {sizeof(BITMAPINFOHEADER), tam.cx, -tam.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    if (HBITMAP bmp = CreateDIBSection(dc, &b, DIB_RGB_COLORS, &bits, nullptr, 0)) {
        HGDIOBJ viejo = SelectObject(dc, bmp);
        if (f(dc, static_cast<unsigned*>(bits))) {
            POINT cero{}; BLENDFUNCTION m{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            UpdateLayeredWindow(h, nullptr, &pos, &tam, dc, &cero, 0, &m, ULW_ALPHA);
        }
        SelectObject(dc, viejo); DeleteObject(bmp);
    }
    DeleteDC(dc);
}

void componer(HWND h, POINT pos, SIZE tam, const std::function<void(ID2D1RenderTarget*)>& f) {
    if (!fabricaD2D()) return;
    conLienzo(h, pos, tam, [&](HDC dc, unsigned*) {
        ComPtr<ID2D1DCRenderTarget> rt; const RECT r{0, 0, tam.cx, tam.cy};
        const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        if (FAILED(g_d2d->CreateDCRenderTarget(&props, &rt)) || FAILED(rt->BindDC(dc, &r))) return false;
        rt->BeginDraw(); rt->Clear(D2D1::ColorF(0, 0)); rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        f(rt.Get());
        return SUCCEEDED(rt->EndDraw());
    });
}

// Cobertura (0 a 1) de un rectángulo redondeado en el centro del píxel (x, y).
static float cobertura(int x, int y, float ox, float oy, float w, float h, float r) {
    const float dx = std::fabs(x + 0.5f - ox - w / 2) - w / 2 + r, dy = std::fabs(y + 0.5f - oy - h / 2) - h / 2 + r;
    const float d = std::min(std::max(dx, dy), 0.0f) + std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) - r;
    return std::clamp(0.5f - d, 0.0f, 1.0f);
}

static void desenfocar(std::vector<float>& v, int w, int h, int r) {
    std::vector<float> t(size_t(std::max(w, h)));
    auto linea = [&](float* p, int n, int paso) {
        float suma = 0;
        for (int i = 0; i <= r && i < n; ++i) suma += p[size_t(i) * paso];
        for (int i = 0; i < n; ++i) {
            t[i] = suma / (2 * r + 1);
            if (i + r + 1 < n) suma += p[size_t(i + r + 1) * paso];
            if (i - r >= 0) suma -= p[size_t(i - r) * paso];
        }
        for (int i = 0; i < n; ++i) p[size_t(i) * paso] = t[i];
    };
    for (int k = 0; k < 3; ++k) {
        for (int y = 0; y < h; ++y) linea(&v[size_t(y) * w], w, 1);
        for (int x = 0; x < w; ++x) linea(&v[x], h, w);
    }
}

void componerSombra(HWND h, RECT p, double radio, double tamano, double opacidad) {
    const int w = p.right - p.left, a = p.bottom - p.top, r = std::max(1, int(std::lround(tamano / 3))), cae = int(std::lround(tamano / 4)), m = 3 * r + cae + 1;
    const SIZE t{w + 2 * m, a + 2 * m};
    const float rr = float(std::min({radio, w / 2.0, a / 2.0}));
    std::vector<float> v(size_t(t.cx) * t.cy);
    for (int y = 0; y < t.cy; ++y) for (int x = 0; x < t.cx; ++x) v[size_t(y) * t.cx + x] = cobertura(x, y, float(m), float(m + cae), float(w), float(a), rr);
    desenfocar(v, t.cx, t.cy, r);
    conLienzo(h, {p.left - m, p.top - m}, t, [&](HDC, unsigned* px) {
        for (int y = 0; y < t.cy; ++y) for (int x = 0; x < t.cx; ++x) {
            const size_t i = size_t(y) * t.cx + x;
            px[i] = unsigned(std::clamp(255 * opacidad * v[i] * (1 - cobertura(x, y, float(m), float(m), float(w), float(a), rr)) + 0.5, 0.0, 255.0)) << 24;   // negro
        }
        return true;
    });
}
