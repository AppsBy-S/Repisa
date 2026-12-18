#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <functional>

ID2D1Factory* fabricaD2D();
IDWriteFactory* fabricaTexto();
void soltarDibujo();
inline D2D1_COLOR_F color(unsigned rgb, double alfa) { return D2D1::ColorF(rgb, float(alfa)); }

// Pinta una ventana con capas con Direct2D por software.
void componer(HWND h, POINT pos, SIZE tam, const std::function<void(ID2D1RenderTarget*)>& f);
// Sombra de un rectángulo redondeado. No pinta debajo del panel, para no oscurecer los transparentes.
void componerSombra(HWND h, RECT panel, double radio, double tamano, double opacidad);
