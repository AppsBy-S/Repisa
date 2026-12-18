// Lógica de distribución. No depende de Windows para poder probarla aparte.
// Regla principal: todos los iconos caben siempre; el panel nunca baja de ese mínimo.
#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace distribucion {

struct Tam { int w = 0, h = 0; bool operator==(const Tam&) const = default; };
struct Caja { int x = 0, y = 0, w = 0, h = 0; bool operator==(const Caja&) const = default; };

// Cuadrícula: icono con el nombre debajo. Lista: icono con el nombre al lado. Monitor: un solo bloque de texto.
enum class Forma { Cuadricula, Lista, Monitor };

// Medidas a escala 100 %.
struct Medidas {
    double icono = 48, separacion = 16, margen = 14, radio = 18, marco = 1;
    bool nombres = true;
    int lineas = 2;      // las que ocupa el nombre más largo; se calcula, no se guarda
    Forma forma = Forma::Cuadricula;
    double texto = 12;   // solo en el monitor
    bool operator==(const Medidas&) const = default;
};

// Medidas ya convertidas a píxeles de la pantalla.
struct Metrica { int icono = 48, celdaW = 48, celdaH = 48, sep = 16, margen = 14, arriba = 0; };

inline int px(double v, int ppp) { return static_cast<int>(std::lround(v * ppp / 96.0)); }

inline constexpr double kAnchoNombre = 76, kAltoLinea = 16, kHuecoNombre = 4;
inline constexpr double kAnchoNombreLista = 150, kAltoNombreLista = 20, kHuecoNombreLista = 8;
inline constexpr double kAnchoMonitor = 29, kAltoMonitor = 21;   // en tamaños de letra

inline Metrica metrica(const Medidas& m, int ppp) {
    Metrica r;
    r.icono = std::max(8, px(m.icono, ppp));
    r.celdaW = m.nombres ? std::max(r.icono, px(kAnchoNombre, ppp)) : r.icono;
    r.celdaH = r.icono + (m.nombres ? px(kHuecoNombre + kAltoLinea * m.lineas, ppp) : 0);
    // Casi todos los nombres ocupan una línea. Si alguno ocupa dos, se añade arriba el mismo hueco que
    // queda abajo en los demás; si no, los iconos se verían subidos.
    if (m.nombres && m.forma == Forma::Cuadricula) r.arriba = px(kAltoLinea * (m.lineas - 1), ppp);
    if (m.forma == Forma::Lista) {
        r.celdaW = r.icono + (m.nombres ? px(kHuecoNombreLista + kAnchoNombreLista, ppp) : 0);
        r.celdaH = m.nombres ? std::max(r.icono, px(kAltoNombreLista, ppp)) : r.icono;
    } else if (m.forma == Forma::Monitor) { r.celdaW = px(m.texto * kAnchoMonitor, ppp); r.celdaH = px(m.texto * kAltoMonitor, ppp); }
    r.sep = std::max(0, px(m.separacion, ppp));
    // La esquina de un icono no debe asomar por la curva del panel ni pisar el marco.
    const double curva = (m.marco + m.radio * (1 - std::sqrt(0.5))) * ppp / 96.0;
    r.margen = std::max({0, px(m.margen, ppp), static_cast<int>(std::ceil(curva))});
    return r;
}

inline int anchoPara(int columnas, const Metrica& m) { return 2 * m.margen + columnas * m.celdaW + (columnas - 1) * m.sep; }
inline int altoPara(int filas, const Metrica& m) { return 2 * m.margen + m.arriba + filas * m.celdaH + (filas - 1) * m.sep; }
inline int filasPara(int n, int columnas) { return (n + columnas - 1) / columnas; }
inline int columnasEn(int w, const Metrica& m) { return std::max(0, (w - 2 * m.margen + m.sep) / (m.celdaW + m.sep)); }
inline int filasEn(int h, const Metrica& m) { return std::max(0, (h - 2 * m.margen - m.arriba + m.sep) / (m.celdaH + m.sep)); }

// Un panel vacío reserva el hueco de un acceso.
inline int efectivos(int n) { return std::max(1, n); }

inline bool cabe(int n, Tam t, const Metrica& m) {
    if (t.w < anchoPara(1, m) || t.h < altoPara(1, m)) return false;
    return static_cast<long long>(columnasEn(t.w, m)) * filasEn(t.h, m) >= efectivos(n);
}

// Reparte los iconos por el panel. Entre las cuadrículas que caben, elige la más holgada.
// Devuelve una lista vacía solo si no caben (o si no hay accesos).
inline std::vector<Caja> distribuir(int n, Tam t, const Metrica& m) {
    std::vector<Caja> r;
    if (n <= 0 || !cabe(n, t, m)) return r;
    int mejor = 0; double mejorHueco = -1;
    for (int c = 1; c <= std::min(n, columnasEn(t.w, m)); ++c) {
        const int f = filasPara(n, c);
        if (f > filasEn(t.h, m)) continue;
        const double hueco = std::min((t.w - anchoPara(c, m)) / double(c + 1), (t.h - altoPara(f, m)) / double(f + 1));
        if (hueco >= mejorHueco) { mejorHueco = hueco; mejor = c; }
    }
    const int filas = filasPara(n, mejor);
    const int sobraW = t.w - anchoPara(mejor, m), sobraH = t.h - altoPara(filas, m);
    r.reserve(n);
    for (int i = 0; i < n; ++i) {
        const int c = i % mejor, f = i / mejor;
        r.push_back({m.margen + sobraW * (c + 1) / (mejor + 1) + c * (m.celdaW + m.sep),
                     m.margen + m.arriba + sobraH * (f + 1) / (filas + 1) + f * (m.celdaH + m.sep), m.celdaW, m.celdaH});
    }
    return r;
}

// Tamaño más parecido al pedido en el que caben todos. Vacío si no existe dentro de `maximo`.
inline std::optional<Tam> ajustar(int n, Tam pedido, Tam maximo, const Metrica& m) {
    const Tam t{std::min(pedido.w, maximo.w), std::min(pedido.h, maximo.h)};
    if (cabe(n, t, m)) return t;
    std::optional<Tam> mejor; long long coste = 0;
    for (int c = 1; c <= efectivos(n); ++c) {
        const Tam k{std::max(t.w, anchoPara(c, m)), std::max(t.h, altoPara(filasPara(efectivos(n), c), m))};
        if (k.w > maximo.w || k.h > maximo.h) continue;
        const long long d = static_cast<long long>(k.w - t.w) + (k.h - t.h);
        if (!mejor || d < coste) { mejor = k; coste = d; }
    }
    return mejor;
}

enum Borde : unsigned { Ninguno = 0, Izq = 1, Der = 2, Arriba = 4, Abajo = 8 };

// Arrastre de un borde o una esquina. El lado opuesto queda fijo y el panel se detiene en el mínimo.
inline Caja redimensionar(int n, Caja ini, unsigned bordes, int dx, int dy, Caja zona, const Metrica& m) {
    const bool horiz = bordes & (Izq | Der), vert = bordes & (Arriba | Abajo);
    const Tam maximo{(bordes & Izq) ? ini.x + ini.w - zona.x : zona.x + zona.w - ini.x,
                     (bordes & Arriba) ? ini.y + ini.h - zona.y : zona.y + zona.h - ini.y};
    Tam t{ini.w, ini.h};
    if (horiz) t.w = std::min(maximo.w, ini.w + ((bordes & Izq) ? -dx : dx));
    if (vert) t.h = std::min(maximo.h, ini.h + ((bordes & Arriba) ? -dy : dy));
    if (horiz && vert) {
        const auto a = ajustar(n, t, maximo, m);
        if (!a) return ini;
        t = *a;
    } else if (horiz) {
        const int filas = filasEn(ini.h, m);
        if (filas < 1) return ini;
        t.w = std::max(t.w, anchoPara(filasPara(efectivos(n), filas), m));
    } else if (vert) {
        const int columnas = columnasEn(ini.w, m);
        if (columnas < 1) return ini;
        t.h = std::max(t.h, altoPara(filasPara(efectivos(n), columnas), m));
    }
    if (t.w > maximo.w || t.h > maximo.h) return ini;
    return {(bordes & Izq) ? ini.x + ini.w - t.w : ini.x, (bordes & Arriba) ? ini.y + ini.h - t.h : ini.y, t.w, t.h};
}

inline Caja encajar(Caja c, Caja zona) {
    c.x = std::clamp(c.x, zona.x, std::max(zona.x, zona.x + zona.w - c.w));
    c.y = std::clamp(c.y, zona.y, std::max(zona.y, zona.y + zona.h - c.h));
    return c;
}

// Guías de alineación: acerca la caja (o el borde que se arrastra) a los demás paneles y a la pantalla.
struct Iman { int dx = 0, dy = 0; std::optional<int> lineaX, lineaY; };

inline Iman alinear(Caja c, const std::vector<Caja>& otros, Caja zona, int umbral, unsigned bordes) {
    auto eje = [&](int a, int largo, bool mueveA, bool mueveB, auto inicio, auto tamano, int& d, std::optional<int>& linea) {
        int mejor = umbral + 1;
        auto probar = [&](int mio, int suyo) { if (std::abs(suyo - mio) < mejor) { mejor = std::abs(suyo - mio); d = suyo - mio; linea = suyo; } };
        auto contra = [&](const Caja& o) {
            const int p = inicio(o), q = p + tamano(o);
            for (int suyo : {p, q}) { if (mueveA) probar(a, suyo); if (mueveB) probar(a + largo, suyo); }
            if (mueveA && mueveB) probar(a + largo / 2, p + (q - p) / 2);
        };
        for (auto& o : otros) contra(o);
        contra(zona);
    };
    Iman r; const bool mover = bordes == Ninguno;
    eje(c.x, c.w, mover || (bordes & Izq), mover || (bordes & Der), [](const Caja& o) { return o.x; }, [](const Caja& o) { return o.w; }, r.dx, r.lineaX);
    eje(c.y, c.h, mover || (bordes & Arriba), mover || (bordes & Abajo), [](const Caja& o) { return o.y; }, [](const Caja& o) { return o.h; }, r.dy, r.lineaY);
    return r;
}

inline bool tocan(const Caja& a, const Caja& b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }

struct Colocado { Caja caja; Medidas medidas; bool reducido = false; };

// Pasa la posición guardada (píxeles a `pppGuardado`) a la pantalla actual. Si ni creciendo caben,
// reduce los iconos solo en pantalla, porque ocultar alguno no es una opción.
inline std::optional<Colocado> colocar(int n, Caja guardada, int pppGuardado, int ppp, Caja zona, Medidas med) {
    auto esc = [&](int v) { return pppGuardado == ppp ? v : static_cast<int>(std::lround(double(v) * ppp / pppGuardado)); };
    const Tam pedido{esc(guardada.w), esc(guardada.h)};
    const Medidas original = med;
    for (int intento = 0; intento < 2; ++intento) {
        for (double icono = original.icono; icono >= 8; icono -= 1) {
            med.icono = icono;
            if (auto t = ajustar(n, pedido, {zona.w, zona.h}, metrica(med, ppp)))
                return Colocado{encajar({esc(guardada.x), esc(guardada.y), t->w, t->h}, zona), med, intento > 0 || icono < original.icono};
        }
        med.nombres = false; med.separacion = std::min(original.separacion, 2.0);
    }
    return std::nullopt;
}

} // namespace distribucion
