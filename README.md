# Repisa

Paneles flotantes de accesos directos para el escritorio de Windows 11. Nativo (C++20 y Win32), un solo `.exe`, sin instalación, sin red y sin telemetría.

**Estado: fase 1, prototipo.** Un panel, configurado a mano en `config.json`. No oculta los iconos de Windows ni toca el registro o el arranque.

## Compilar

Hacen falta las Build Tools de Visual Studio (o Visual Studio) con las herramientas de C++ x64 y un SDK de Windows 11.

```
compilar.bat
```

Ejecuta las pruebas y deja el programa en `salida\Repisa.exe`. Con `compilar.bat herramientas` compila además los programas de diagnóstico de `herramientas\` en `obj\`.

## Usar

- Doble clic en un icono: abrirlo.
- Clic derecho en el panel: **Modo edición** y **Salir**.
- En modo edición: arrastra el interior para mover y los bordes o esquinas para cambiar el tamaño. El panel se detiene en el mínimo en el que caben todos los iconos. La posición se guarda al soltar.

## config.json

Está junto al `.exe`; si no existe, se crea. Se lee al arrancar, así que hay que salir antes de editarlo. Si está dañado, se guarda una copia `config.danado-….json` y se arranca con valores por defecto.

| Clave | Significado |
|---|---|
| `abrir_con` | `doble_clic` o `un_clic` |
| `x`, `y`, `ancho`, `alto` | Píxeles, desde la esquina de la pantalla integrada |
| `ppp` | Escala a la que se guardaron esos píxeles (96 = 100 %, 120 = 125 %) |
| `fondo`, `opacidad`, `radio` | Color `#RRGGBB`, 0 a 100, y redondeo |
| `marco` | `color`, `grosor` y `opacidad` |
| `icono`, `separacion`, `margen` | Medidas a escala 100 % |
| `nombres` | `true` o `false` |
| `accesos` | Lista de `nombre` y `destino` |

`destino` admite rutas de archivos, carpetas, programas y `.lnk`, variables como `%windir%`, y direcciones del sistema: `shell:RecycleBinFolder`, `shell:Desktop` o `shell:AppsFolder\<AUMID>` para apps de Microsoft Store.

## Integración con el escritorio

Windows no tiene una API oficial para esto. En la versión 10.0.26200 medida, `Progman` contiene a `SHELLDLL_DefView` (los iconos) y no hay un `WorkerW` visible. Resultado de `herramientas\ensayo_escritorio.cpp` al pulsar Win+D:

| Técnica | Se ve | Recibe el ratón |
|---|---|---|
| A. Hija de `Progman` | No | Sí |
| **B. Ventana normal cuyo dueño es `Progman`** | **Sí** | **Sí** |
| C. Ventana normal al fondo, sin dueño | No | No |
| D. Como A, pintada después de mostrarse | No | Sí |
| E. Hija de `SHELLDLL_DefView` | Sí | Sí |

Se usa B. E depende de la ventana de los iconos, que habrá que poder ocultar más adelante.

Limitaciones:

- Depende de `Progman`, que no está documentado: una actualización de Windows podría cambiarlo.
- Si muere el Explorador, Windows destruye el panel. Una ventana oculta espera el aviso `TaskbarCreated` y lo vuelve a crear.
- Windows puede enlazar la entrada de ratón y teclado del panel con la del escritorio. Por eso los accesos se abren desde un proceso breve aparte, para no bloquear ninguno de los dos.

## Resultados de la fase 1

Medidos el 18-12-2026 en un portátil con pantalla integrada a 1920 × 1080 y 125 %, y un monitor externo.

| Criterio | Resultado | ¿Cumple? |
|---|---|---|
| CPU en reposo, 5 minutos | 0 ms acumulados (el contador de Windows avanza en pasos de unos 15,6 ms) | Sí |
| RAM privada: objetivo 15 MB, límite 30 MB | 6,7 MB en reposo; unos 10,2 MB tras 200 ciclos de menú y edición | Sí |
| GPU en reposo, 5 minutos | El tiempo de uso acumulado no cambió | Sí |
| Estabilidad tras 20 ciclos | Handles, GDI y USER constantes desde el primer ciclo. La RAM sube de 7 a unos 10 MB y ahí se estabiliza hasta los 200 | Sí |
| Ningún icono fuera del panel | 52 millones de comprobaciones, 0 fallos | Sí |
| Win+D | Visible y recibe el ratón; al volver, queda detrás | Sí |
| Ventana maximizada | Tapa el panel | Sí |
| Alt+Tab | Tiene los estilos que lo excluyen; falta mirarlo en pantalla | Pendiente a mano |
| Cambiar la escala | Cálculo probado de 100 % a 300 %; falta cambiarla de verdad | Pendiente a mano |
| Reiniciar el Explorador | Solo probado con el aviso simulado | Pendiente de permiso |
| Abrir los accesos | Papelera, Escritorio, Calculadora (Store), Firefox (Store), Obsidian (`.lnk`) y Explorador | Sí |

## Pendiente para fases siguientes

Varios paneles, editor visual, arrastrar y soltar, sombra, webs, avisos en pantalla y atenuar los `.lnk` cuyo destino ya no existe (hoy solo se atenúa si falta el propio archivo).
