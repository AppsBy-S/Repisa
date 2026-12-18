// Efecto cristal. Debajo de un panel solo está el fondo de pantalla, así que basta con desenfocarlo una vez, a
// tamaño reducido, y que cada panel pinte su trozo. No hace falta la GPU ni nada en marcha: solo se rehace si cambia.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

inline constexpr int kPasoCristal = 8;   // cada píxel guardado vale por 8 × 8 de la pantalla
struct Cristal { int w = 0, h = 0; std::vector<unsigned> px; };

enum class Ajuste { Centrar, Mosaico, Estirar, Ajustar, Rellenar };
struct Sitio { double x, y, w, h; };     // dónde cae la imagen dentro de la pantalla, en píxeles

inline Sitio sitioDelFondo(Ajuste a, double W, double H, double w, double h) {
    if (a == Ajuste::Mosaico) return {0, 0, w, h};
    if (a == Ajuste::Estirar) return {0, 0, W, H};
    const double e = a == Ajuste::Centrar ? 1 : a == Ajuste::Ajustar ? std::min(W / w, H / h) : std::max(W / w, H / h);
    return {(W - w * e) / 2, (H - h * e) / 2, w * e, h * e};
}

struct tagRECT;
bool prepararCristal(const tagRECT& pantalla);   // devuelve si ha cambiado
const Cristal& cristal();
void soltarCristal();
