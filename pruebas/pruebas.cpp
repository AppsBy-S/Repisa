#include "../src/distribucion.h"
#include "../src/json.h"
#include "../src/base64.h"
#include "../src/cristal.h"
#include <cstdio>
using namespace distribucion;

static long long hechas = 0, fallos = 0;
static void comprobar(bool ok, const char* que, int a = 0, int b = 0, int c = 0) {
    ++hechas;
    if (!ok && ++fallos <= 20) printf("FALLO: %s (%d, %d, %d)\n", que, a, b, c);
}

static bool dentroDeCurva(double x, double y, double w, double h, double r, double borde) {
    x = std::min(x, w - x) - borde; y = std::min(y, h - y) - borde; r -= borde;
    if (x < -0.001 || y < -0.001) return false;
    return r <= 0 || x >= r || y >= r || std::hypot(r - x, r - y) <= r + 0.001;
}

static void revisar(int n, Tam t, const Medidas& med, int ppp) {
    const auto m = metrica(med, ppp);
    const auto v = distribuir(n, t, m);
    comprobar(int(v.size()) == n, "estan todos los iconos", n, t.w, t.h);
    const double r = std::min({med.radio * ppp / 96.0, t.w / 2.0, t.h / 2.0}), b = med.marco * ppp / 96.0;
    for (size_t i = 0; i < v.size(); ++i) {
        const auto& c = v[i];
        comprobar(c.x >= m.margen && c.y >= m.margen && c.x + c.w <= t.w - m.margen && c.y + c.h <= t.h - m.margen, "dentro del panel y del margen", n, t.w, t.h);
        comprobar(dentroDeCurva(c.x, c.y, t.w, t.h, r, b) && dentroDeCurva(c.x + c.w, c.y + c.h, t.w, t.h, r, b) &&
                  dentroDeCurva(c.x + c.w, c.y, t.w, t.h, r, b) && dentroDeCurva(c.x, c.y + c.h, t.w, t.h, r, b), "no asoma por las esquinas", n, t.w, t.h);
        for (size_t j = 0; j < i; ++j) {
            const auto& o = v[j];
            comprobar(c.x >= o.x + o.w + m.sep || o.x >= c.x + c.w + m.sep || c.y >= o.y + o.h + m.sep || o.y >= c.y + c.h + m.sep, "respeta la separacion", n, int(i), int(j));
        }
    }
}

int main() {
    const Medidas casos[] = {{}, {48, 0, 0, 0, 0, false}, {32, 8, 6, 40, 3, false}, {96, 24, 20, 18, 1, true}, {16, 200, 0, 200, 20, true}, {32, 8, 14, 18, 1, true, 2, Forma::Lista}, {48, 16, 14, 18, 1, true, 1}};
    const Caja zona{0, 0, 1920, 1080};
    for (int n = 0; n < 300; ++n) { std::string s; for (int i = 0; i < n; ++i) s += char(i * 37 + n); comprobar(deBase64(aBase64(s)) == s, "base64", n); }
    for (auto malo : {"abc", "a===", "ab=c", "ab!d", "QQ==QQ=="}) comprobar(!deBase64(malo), "base64 no válido");
    for (auto [w, h] : {std::pair{1920.0, 1080.0}, {800.0, 600.0}, {600.0, 4000.0}, {5000.0, 700.0}}) {
        const auto s = sitioDelFondo(Ajuste::Rellenar, 1920, 1080, w, h), a = sitioDelFondo(Ajuste::Ajustar, 1920, 1080, w, h);
        comprobar(s.x <= 1e-6 && s.y <= 1e-6 && s.x + s.w >= 1920 - 1e-6 && s.y + s.h >= 1080 - 1e-6, "rellenar cubre la pantalla", int(w), int(h));
        comprobar(a.x >= -1e-6 && a.y >= -1e-6 && a.w <= 1920 + 1e-6 && a.h <= 1080 + 1e-6, "ajustar cabe en la pantalla", int(w), int(h));
    }
    // Icono y nombre de una línea, centrados en vertical, aunque otro nombre ocupe dos.
    for (int lineas : {1, 2}) for (int ppp : {96, 120, 144, 192}) for (int h : {0, 40}) {
        Medidas med; med.lineas = lineas; const auto m = metrica(med, ppp); const int alto = altoPara(1, m) + h;
        const auto v = distribuir(4, {anchoPara(4, m), alto}, m); const int fin = v[0].y + m.icono + px(kHuecoNombre + kAltoLinea, ppp);
        comprobar(std::abs(v[0].y - (alto - fin)) <= 2, "centrado en vertical", lineas, ppp, v[0].y - (alto - fin));
        comprobar(std::abs(v[0].x - (anchoPara(4, m) - v[3].x - v[3].w)) <= 1, "centrado en horizontal", lineas, ppp);
    }
    for (auto& med : casos) for (int ppp : {96, 120, 144, 168, 192, 240, 288}) {
        const auto m = metrica(med, ppp);
        for (int n = 0; n <= 30; ++n) {
            for (int w = 1; w <= 1921; w += 96) for (int h = 1; h <= 1081; h += 72) {
                const auto t = ajustar(n, {w, h}, {1920, 1080}, m);
                if (!t) { bool alguno = false; for (int c = 1; c <= std::max(1, n); ++c) alguno |= anchoPara(c, m) <= 1920 && altoPara(filasPara(std::max(1, n), c), m) <= 1080; comprobar(!alguno, "solo se rechaza si es imposible", n, w, h); continue; }
                comprobar(t->w <= 1920 && t->h <= 1080, "no supera la pantalla", n, t->w, t->h);
                comprobar(cabe(n, *t, m), "caben todos", n, t->w, t->h);
                if (cabe(n, {std::min(w, 1920), std::min(h, 1080)}, m)) comprobar(t->w == std::min(w, 1920) && t->h == std::min(h, 1080), "no crece sin necesidad", n, w, h);
                else comprobar((t->w == std::min(w, 1920) || !cabe(n, {t->w - 1, t->h}, m)) && (t->h == std::min(h, 1080) || !cabe(n, {t->w, t->h - 1}, m)), "crece lo justo", n, w, h);
                revisar(n, *t, med, ppp);
            }
            // Arrastres: cada borde y esquina, hacia dentro y hacia fuera.
            if (const auto t = ajustar(n, {700, 600}, {1200, 900}, m)) {
                const Caja ini{300, 120, t->w, t->h};
                for (unsigned b : {1u, 2u, 4u, 8u, 5u, 6u, 9u, 10u}) for (int d = -2500; d <= 2500; d += 125) {
                    const auto c = redimensionar(n, ini, b, d, d / 2, zona, m);
                    comprobar(c.x >= 0 && c.y >= 0 && c.x + c.w <= 1920 && c.y + c.h <= 1080, "redimensionar no sale de la pantalla", n, int(b), d);
                    comprobar(cabe(n, {c.w, c.h}, m), "redimensionar nunca oculta iconos", n, int(b), d);
                    comprobar((b & 1) ? c.x + c.w == ini.x + ini.w : c.x == ini.x, "el lado opuesto no se mueve (x)", n, int(b), d);
                    comprobar((b & 4) ? c.y + c.h == ini.y + ini.h : c.y == ini.y, "el lado opuesto no se mueve (y)", n, int(b), d);
                    if (!(b & 3)) comprobar(c.w == ini.w, "solo cambia el alto", n, int(b), d);
                    if (!(b & 12)) comprobar(c.h == ini.h, "solo cambia el ancho", n, int(b), d);
                }
            }
            // Cambios de escala y de resolución, con posiciones guardadas en cualquier sitio.
            for (Caja z : {zona, Caja{0, 0, 1280, 720}, Caja{0, 48, 1024, 720}, Caja{0, 0, 2560, 1600}}) for (int x : {-500, 0, 900, 4000}) {
                const Caja g{x, x / 2, 320, 230};
                const auto c = colocar(n, g, 120, ppp, z, med);
                comprobar(c.has_value(), "siempre hay una colocacion", n, ppp, z.w);
                if (!c) continue;
                comprobar(c->caja.x >= z.x && c->caja.y >= z.y && c->caja.x + c->caja.w <= z.x + z.w && c->caja.y + c->caja.h <= z.y + z.h, "colocado dentro de la pantalla", n, ppp, z.w);
                revisar(n, {c->caja.w, c->caja.h}, c->medidas, ppp);
                if (!c->reducido) comprobar(c->medidas.icono == med.icono, "no reduce iconos sin avisar", n, ppp);
            }
        }
    }
    { // Ir a otra escala y volver deja exactamente lo mismo, porque lo guardado no cambia.
        const Caja g{137, 211, 503, 317}; const auto a = colocar(4, g, 120, 120, zona, {});
        comprobar(a && a->caja == g, "posicion exacta al pixel");
    }
    { // Guías de alineación.
        const std::vector<Caja> otros{{500, 300, 200, 100}};
        auto a = alinear({503, 600, 80, 60}, otros, zona, 6, 0); comprobar(a.dx == -3 && a.lineaX == 500 && !a.lineaY, "alinea a la izquierda");
        a = alinear({620, 404, 85, 60}, otros, zona, 6, 0); comprobar(a.dx == -5 && a.lineaX == 700 && a.dy == -4 && a.lineaY == 400, "alinea derecha y debajo");
        a = alinear({507, 600, 80, 60}, otros, zona, 6, 0); comprobar(a.dx == 0 && !a.lineaX, "fuera del umbral no atrae");
        a = alinear({4, 600, 80, 60}, {}, zona, 6, Der); comprobar(!a.lineaX && a.dx == 0, "al redimensionar solo cuenta el borde arrastrado");
        comprobar(tocan({0, 0, 10, 10}, {9, 9, 5, 5}) && !tocan({0, 0, 10, 10}, {10, 0, 5, 5}), "solape");
    }
    auto lee = [](const char* s) { return json::Lector(s).leer(); };
    auto v = lee("\xEF\xBB\xBF{\"a\": [1, -2.5, true, null], \"\\u00f1\": \"\\ud83d\\ude00 \\\\ \\\"\", \"z\": {}}");
    comprobar(v.has_value(), "JSON valido");
    if (v) { std::string o, p; json::escribir(o, *v); auto w = lee(o.c_str()); comprobar(w.has_value(), "JSON de ida y vuelta"); if (w) { json::escribir(p, *w); comprobar(o == p, "JSON estable"); } comprobar(v->buscar("\xC3\xB1") != nullptr, "acentos"); }
    for (auto s : {"", "{", "{\"a\":}", "[1,]", "{\"a\":1} x", "\"\\ud800\"", "nul", "{\"a\" 1}", "1e999"}) comprobar(!lee(s), s);
    printf("%lld comprobaciones, %lld fallos\n", hechas, fallos);
    return fallos ? 1 : 0;
}
