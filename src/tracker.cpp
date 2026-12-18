#include "tracker.h"
#include "dibujo.h"
#include <algorithm>
#include <cmath>
#include <memory>
using Microsoft::WRL::ComPtr;

static std::wstring con(const wchar_t* f, double v) {
    wchar_t b[48]; swprintf_s(b, f, v);
    for (auto* p = b; *p; ++p) if (*p == L'.') *p = L',';
    return b;
}
static std::wstring tamano(double v) {
    if (v < 1024) return con(L"%.0f B", v);
    if (v < 1024 * 1024) return con(L"%.0f KB", v / 1024);
    if (v < 1024.0 * 1024 * 1024) return con(v < 10 * 1048576.0 ? L"%.1f MB" : L"%.0f MB", v / 1048576);
    return con(L"%.1f GB", v / 1073741824);
}
static std::wstring velocidad(double v) { return tamano(v) + L"/s"; }

std::vector<ZonaTitulo> dibujarTracker(ID2D1RenderTarget* rt, const Panel& p, const EstadoTracker& e, int ancho_, int alto_, int ppp, bool oscuro) {
    std::vector<ZonaTitulo> zonas;
    IDWriteFactory* dw = fabricaTexto(); ComPtr<ID2D1SolidColorBrush> b; ComPtr<IDWriteTextFormat> izq, der; ComPtr<IDWriteInlineObject> puntos;
    const float k = ppp / 96.0f, T = float(p.texto) * k, W = float(ancho_), H = float(alto_), fila = std::round(T * 1.55f);
    if (!dw || FAILED(rt->CreateSolidColorBrush(color(0, 1), &b))) return zonas;
    for (auto* f : {std::addressof(izq), std::addressof(der)}) {
        if (FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, T, L"es-ES", f->GetAddressOf()))) return zonas;
        (*f)->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); (*f)->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    der->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
    dw->CreateEllipsisTrimmingSign(izq.Get(), &puntos); const DWRITE_TRIMMING corte{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; izq->SetTrimming(&corte, puntos.Get());

    const unsigned tinta = oscuro ? 0x101418 : 0xFFFFFF; const auto& d = e.datos;
    auto texto = [&](const std::wstring& s, D2D1_RECT_F r, bool derecha, double a = 1, bool acento = false) {
        if (r.right <= r.left) return;
        b->SetColor(color(acento ? p.acento : tinta, a));
        rt->DrawText(s.c_str(), UINT32(s.size()), derecha ? der.Get() : izq.Get(), r, b.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    };
    auto caja = [&](D2D1_RECT_F r, unsigned c, double a) { b->SetColor(color(c, a)); rt->FillRectangle(r, b.Get()); };

    const float borde = float(std::max(p.medidas.margen, p.medidas.marco + 0.3 * p.medidas.radio)) * k, x0 = borde, x1 = W - borde, ancho = x1 - x0;
    float y = borde;
    if (!d.valida) {
        texto(L"Midiendo…", {x0, y, x1, y + fila}, false, 0.8);
        return zonas;
    }

    // CPU: gráfica con el historial, una barra por cada hilo y el total.
    const float alto = fila * 3;
    texto(L"CPU", {x0, y, x0 + T * 4, y + fila}, false, 0.7); texto(con(L"%.0f %%", d.cpu), {x0 + T * 4, y, x1, y + fila}, true, 1, true);
    y += fila;
    caja({x0, y, x1, y + alto}, tinta, 0.05);
    auto grafica = [&](const std::deque<double>& h, double a) {
        const float paso = ancho / kHistorial; float x = x1 - paso * h.size();
        for (double v : h) { const float t = std::max(1.0f, float(v / 100) * alto); caja({x, y + alto - t, x + std::max(1.0f, paso - 1), y + alto}, p.acento, a); x += paso; }
    };
    grafica(e.cpu, 0.85);
    y += alto + T * 0.4f;
    if (!d.nucleos.empty()) {
        const float paso = ancho / d.nucleos.size(), hn = T * 0.8f;
        for (size_t i = 0; i < d.nucleos.size(); ++i) {
            const float x = x0 + paso * i, t = float(d.nucleos[i] / 100) * hn;
            caja({x, y, x + paso - 2 * k, y + hn}, tinta, 0.08); caja({x, y + hn - t, x + paso - 2 * k, y + hn}, p.acento, 0.85);
        }
        y += hn + T * 0.5f;
    }

    // RAM y GPU con barra; disco y red en texto.
    const float mitad = ancho / 2 - T * 0.6f;
    auto medidor = [&](float x, const wchar_t* n, const std::wstring& v, double parte) {
        texto(n, {x, y, x + T * 4, y + fila}, false, 0.7); texto(v, {x + T * 3, y, x + mitad, y + fila}, true);
        const float yb = y + fila, hb = 4 * k;
        caja({x, yb, x + mitad, yb + hb}, tinta, 0.1); caja({x, yb, x + mitad * float(std::clamp(parte, 0.0, 1.0)), yb + hb}, p.acento, 0.9);
    };
    const float xb = x1 - mitad;
    medidor(x0, L"RAM", con(L"%.1f", d.ramUsada / 1073741824) + con(L" de %.0f GB", d.ramTotal / 1073741824), d.ramTotal > 0 ? d.ramUsada / d.ramTotal : 0);
    medidor(xb, L"GPU", d.hayGpu ? con(L"%.0f %%", d.gpu) : L"sin datos", d.gpu / 100);
    y += fila + T * 0.7f;
    texto(L"Disco", {x0, y, x0 + T * 4, y + fila}, false, 0.7); texto(velocidad(d.discoLee + d.discoEscribe), {x0 + T * 3, y, x0 + mitad, y + fila}, true);
    texto(L"Red", {xb, y, xb + T * 3, y + fila}, false, 0.7); texto(L"↓ " + velocidad(d.redBaja) + L"  ↑ " + velocidad(d.redSube), {xb + T * 2, y, xb + mitad, y + fila}, true);
    y += fila + T * 0.4f;

    // Lista de apps. Solo las filas que caben; el pie dice cuántas quedan fuera.
    const float c = T * 5.2f, xc[] = {x1 - 4 * c, x1 - 3 * c, x1 - 2 * c, x1 - c, x1};
    constexpr struct { Columna c; const wchar_t* n; } titulos[] = {{Columna::Cpu, L"CPU"}, {Columna::Ram, L"RAM"}, {Columna::Gpu, L"GPU"}, {Columna::Es, L"E/S"}};
    texto(L"App", {x0, y, xc[0], y + fila}, false, 0.7);
    for (int i = 0; i < 4; ++i) {
        const bool es = titulos[i].c == p.orden; const D2D1_RECT_F r{xc[i], y, xc[i + 1], y + fila};
        texto(es ? std::wstring(L"▾ ") + titulos[i].n : titulos[i].n, r, true, es ? 1 : 0.7, es); zonas.push_back({titulos[i].c, r});
    }
    y += fila; caja({x0, y, x1, y + std::max(1.0f, k)}, tinta, 0.2); y += 3 * k;
    auto apps = d.apps; ordenar(apps, p.orden);
    const float pie = H - borde - fila; const int caben = std::min(int(apps.size()), std::max(0, int((pie - y) / fila)));
    double mayor = 0; auto valor = [&](const App& a) { return p.orden == Columna::Cpu ? a.cpu : p.orden == Columna::Ram ? a.ram : p.orden == Columna::Gpu ? a.gpu : a.es; };
    if (!apps.empty()) mayor = valor(apps[0]);
    for (int i = 0; i < caben; ++i, y += fila) {
        const App& a = apps[i];
        if (mayor > 0) caja({x0, y + k, x0 + ancho * float(valor(a) / mayor), y + fila - k}, p.acento, 0.16);
        texto(nombreApp(a) + (a.procesos > 1 ? L" (" + std::to_wstring(a.procesos) + L")" : L""), {x0 + 4 * k, y, xc[0], y + fila}, false);
        texto(con(L"%.1f %%", a.cpu), {xc[0], y, xc[1], y + fila}, true, a.cpu >= 0.05 ? 1 : 0.4);
        texto(tamano(a.ram), {xc[1], y, xc[2], y + fila}, true);
        texto(con(L"%.1f %%", a.gpu), {xc[2], y, xc[3], y + fila}, true, a.gpu >= 0.05 ? 1 : 0.4);
        texto(velocidad(a.es), {xc[3], y, xc[4], y + fila}, true, a.es >= 1 ? 1 : 0.4);
    }
    const int quedan = int(apps.size()) - caben;
    texto(quedan > 0 ? L"y " + std::to_wstring(quedan) + L" más" : L"", {x0, pie, x0 + ancho * 0.35f, pie + fila}, false, 0.6);
    texto(e.midiendo ? L"Midiendo…" : p.siempre ? L"cada " + std::to_wstring(p.intervalo) + L" s" : e.hora + L" · pulsa para actualizar", {x0 + ancho * 0.35f, pie, x1, pie + fila}, true, 0.6);
    return zonas;
}
