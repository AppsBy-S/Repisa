// Relación con el escritorio de Windows: ocultar sus iconos, arrancar con la sesión e importar accesos.
// Lo que habla con el Explorador se ejecuta en procesos breves (--iconos, --importar), para no bloquear los paneles.
#pragma once
#include <string>

enum class Inicio { No, Si, Desactivado };   // Desactivado: está puesto, pero el usuario lo apagó en Configuración

int ponerIconos(bool ocultar);               // el mismo ajuste que «Ver > Mostrar iconos del escritorio»
bool iconosOcultos();
void mostrarIconosAlReiniciar();             // al cerrar la sesión ya no se puede hablar con el Explorador
Inicio inicioConWindows();
bool ponerInicio(bool si);
int importarEscritorio();
int desinstalar();                           // solo la copia instalada
int restaurarWindows();                      // muestra los iconos y quita el arranque
