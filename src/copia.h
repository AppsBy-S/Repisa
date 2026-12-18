// Copias de seguridad: un solo archivo con la configuración y los accesos directos que usan los paneles.
// Se ejecutan en un proceso breve (Repisa.exe --copia guardar|restaurar|auto [archivo]).
#pragma once
#include <string>

int copiaDeSeguridad(const std::wstring& orden, const std::wstring& archivo);
