# Repisa

Paneles flotantes de accesos directos para el escritorio de Windows 11. Nativo (C++20 y Win32), un solo `.exe`, sin instalación, sin red y sin telemetría.

**Estado: fase 2.** Varios paneles, editor visual, arrastrar y soltar y estilos. No oculta los iconos de Windows ni toca el registro o el arranque.

## Compilar

Hacen falta las Build Tools de Visual Studio (o Visual Studio) con las herramientas de C++ x64 y un SDK de Windows 11.

```
compilar.bat
```

Ejecuta las pruebas y deja el programa en `salida\Repisa.exe`. Con `compilar.bat herramientas` compila además los programas de diagnóstico de `herramientas\` en `obj\`.

## Usar

- **Abrir:** doble clic en un icono (o un clic, si lo eliges en el editor).
- **Añadir:** arrastra al panel programas, accesos directos, archivos, carpetas o enlaces del navegador. El original no se mueve. De los `.lnk` y `.url` se guarda una copia en `accesos\`, que no se borra al quitar el acceso.
- **Clic derecho en un panel:** Modo edición, Personalizar, Nuevo panel, Eliminar panel y Salir.
- **Modo edición:** arrastra el fondo para mover el panel y los bordes para cambiar su tamaño; arrastra un icono para reordenarlo o llevarlo a otro panel; pulsa la × para quitarlo. Con Alt pulsado no se alinea con las guías.
- **Personalizar:** colores, opacidad, esquinas, marco, sombra, iconos, accesos y estilos. Los cambios se ven al momento.

El panel crece lo justo para que quepan todos los iconos. Si no puede crecer más en la pantalla, rechaza el cambio y muestra un aviso.

## config.json

Está junto al `.exe`; si no existe, se crea. Puedes editarlo con el programa en marcha: los cambios se aplican solos y Repisa nunca los pisa. Si tiene un error, se mantienen los ajustes anteriores y, antes de volver a escribirlo, se guarda una copia `config.danado-….json`.

| Clave | Significado |
|---|---|
| `abrir_con` | `doble_clic` o `un_clic` |
| `guias` | `true` o `false`: guías de alineación |
| `estilos` | Lista de estilos con nombre |
| `paneles` | Lista de paneles. Cada uno tiene las claves siguientes |
| `id` | Número propio del panel |
| `x`, `y`, `ancho`, `alto` | Píxeles, desde la esquina de la pantalla integrada |
| `ppp` | Escala a la que se guardaron esos píxeles (96 = 100 %, 120 = 125 %) |
| `fondo`, `opacidad`, `radio` | Color `#RRGGBB`, 0 a 100, y redondeo |
| `marco` | `color`, `grosor` y `opacidad` |
| `sombra` | `opacidad` y `tamano` |
| `icono`, `separacion`, `margen` | Medidas a escala 100 % |
| `nombres` | `true` o `false` |
| `accesos` | Lista de `nombre` y `destino` |

`destino` admite rutas de archivos, carpetas, programas y `.lnk`, variables como `%windir%`, y direcciones del sistema: `shell:RecycleBinFolder`, `shell:Desktop` o `shell:AppsFolder\<AUMID>` para apps de Microsoft Store. También admite webs (`https://…`) y rutas relativas a la carpeta del programa.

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

## Procesos

El editor y la apertura de accesos se ejecutan en procesos aparte del mismo `.exe`, que terminan al acabar y devuelven toda su memoria.

## Resultados de la fase 2

Medidos el 18-12-2026 con dos paneles, salvo donde se indica.

| Criterio | Resultado | ¿Cumple? |
|---|---|---|
| CPU en reposo, 5 minutos | 0 ms acumulados y unos 6 millones de ciclos (unos 2 ms). Una medida anterior, recién arrancado, dio 16 ms | Sí |
| RAM privada | 6,9 MB en reposo; entre 9 y 13 MB tras un uso intenso. Con 40 accesos de 128 px, 24 MB | Sí |
| GPU en reposo, 5 minutos | El tiempo de uso acumulado no cambió | Sí |
| Abrir y cerrar 20 veces el editor | Mismos handles y +0,04 MB | Sí |
| 40 ciclos de menú y edición (un panel) | Handles constantes desde el primero; la RAM sube de 7,3 a 9,2 MB | Sí |
| Editar `config.json` en marcha y mover el panel después | El cambio se aplica y se conserva | Sí |
| Soltar `.lnk`, archivo, carpeta y web | Se añaden; los originales no cambian | Sí |
| Sin sitio para crecer (60 accesos a 128 px) | Aviso, panel intacto y control devuelto a su valor | Sí |
| Alt+Tab, cambio de escala real y reinicio real del Explorador | Sin probar en pantalla | Pendiente |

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

Ocultar los iconos de Windows de forma reversible, arranque con Windows opcional, importar los accesos del escritorio, efecto cristal y copia de seguridad de la configuración.
