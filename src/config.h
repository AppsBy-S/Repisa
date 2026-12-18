#pragma once
#include "distribucion.h"
#include "json.h"
#include <string>
#include <vector>

struct Acceso { std::wstring nombre, destino; };

struct Panel {
    distribucion::Caja caja{60, 60, 320, 230};   // píxeles, relativos a la pantalla integrada
    int ppp = 96;                                  // escala a la que se guardaron (96 = 100 %)
    distribucion::Medidas medidas;
    unsigned fondo = 0x1E2430, colorMarco = 0xFFFFFF;
    double opacidad = 0.72, opacidadMarco = 0.35;
    std::vector<Acceso> accesos;
};

struct Config {
    Panel panel;
    bool unClic = false;
    bool sePuedeGuardar = true;
    json::Valor doc;
};

Config cargarConfig(const std::wstring& ruta);
bool guardarCaja(Config& c, const std::wstring& ruta);   // escritura atómica
std::wstring ancho(std::string_view utf8);
