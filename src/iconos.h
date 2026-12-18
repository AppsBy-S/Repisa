#pragma once
#include <string>
#include <vector>

struct Icono {
    int lado = 0;
    std::vector<unsigned> px;   // BGRA con alfa premultiplicado
    bool existe = true;         // falso si el destino ya no está: se pinta atenuado
};

std::wstring expandir(const std::wstring& destino);   // variables como %windir%
Icono cargarIcono(const std::wstring& destino, int lado);
int abrirDestino(const std::wstring& destino);
