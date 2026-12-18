#pragma once
#include "distribucion.h"
#include "json.h"
#include <string>
#include <vector>

struct Acceso { std::wstring nombre, destino; };

// Un panel ya interpretado. El JSON del que sale se conserva aparte, con las claves desconocidas.
struct Panel {
    int id = 0;
    distribucion::Caja caja{60, 60, 320, 230};   // píxeles, relativos a la pantalla integrada
    int ppp = 96;                                  // escala a la que se guardaron (96 = 100 %)
    distribucion::Medidas medidas;
    unsigned fondo = 0x1E2430, colorMarco = 0xFFFFFF;
    double opacidad = 0.72, opacidadMarco = 0.35, opacidadSombra = 0, tamSombra = 18;
    std::vector<Acceso> accesos;
};

struct Config {
    json::Valor doc;                // raíz completa; «paneles» siempre es una lista con al menos un objeto
    bool unClic = false, guias = true;
    bool sePuedeGuardar = true;
    std::string enDisco;            // último contenido leído o escrito por Repisa
};

// Claves que forman un estilo reutilizable.
inline constexpr const char* kClavesEstilo[] = {"fondo", "opacidad", "radio", "marco", "sombra", "icono", "separacion", "margen", "nombres"};

enum class Guardado { Bien, Error, CambiadoFuera };
enum class Lectura { SinCambios, Nueva, Danada };

Panel leerPanel(const json::Valor& v);
void leerGeneral(Config& c);
Config cargarConfig(const std::wstring& ruta);
Lectura releer(const std::wstring& ruta, const std::string& conocido, Config& nueva);
Guardado guardarConfig(Config& c, const std::wstring& ruta);   // escritura atómica; nunca pisa cambios hechos a mano
std::wstring ancho(std::string_view utf8);
std::string estrecho(std::wstring_view s);
