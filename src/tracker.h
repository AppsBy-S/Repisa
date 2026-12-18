// Dibujo del panel Tracker. No lee datos: pinta la última instantánea.
#pragma once
#include "config.h"
#include "metricas.h"
#include <d2d1.h>
#include <deque>

struct EstadoTracker {
    Instantanea datos;
    std::deque<double> cpu, gpu;    // historial, de más antiguo a más nuevo
    std::wstring hora;
    bool midiendo = false;
};

inline constexpr size_t kHistorial = 90;

struct ZonaTitulo { Columna columna; D2D1_RECT_F r; };

// Devuelve las zonas de los títulos de columna, para ordenar al pulsarlas.
std::vector<ZonaTitulo> dibujarTracker(ID2D1RenderTarget* rt, const Panel& p, const EstadoTracker& e, int w, int h, int ppp, bool oscuro);
