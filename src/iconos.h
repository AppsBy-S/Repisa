#pragma once
#include <string>
#include <vector>

struct Icono {
    std::wstring destino;
    int lado = 0;
    std::vector<unsigned> px;   // BGRA con alfa premultiplicado
    bool seguro = true;         // falso si Windows no dio su icono: conviene volver a pedirlo
    bool existe = true;         // falso si el destino ya no está: se pinta atenuado
};

std::wstring carpetaPrograma();                       // termina en «\»
std::wstring expandir(const std::wstring& destino);   // variables como %windir% y rutas relativas a Repisa
bool esWeb(const std::wstring& destino);
bool esPapelera(const std::wstring& destino);
Icono cargarIcono(const std::wstring& destino, int lado);
int abrirDestino(const std::wstring& destino);

// Prepara algo añadido por el usuario. De los .lnk y .url guarda una copia propia en «accesos\».
// Nunca mueve, cambia ni borra el original. Devuelve vacío si no se pudo copiar.
std::wstring copiaIgual(const std::wstring& ruta);    // copia idéntica que ya haya en «accesos\», o vacío
std::wstring importarDestino(const std::wstring& ruta);
std::wstring nombreBonito(std::wstring nombre);
