# Repisa

Paneles flotantes de accesos directos para el escritorio de Windows 11. Nativo (C++20 y Win32), un solo `.exe`, sin instalación, sin red y sin telemetría.

**Estado: las cuatro fases, hechas.** Varios paneles, Tracker, editor visual, estilos, efecto cristal, copias de seguridad y sustitución opcional de los iconos de Windows. De entrada no oculta los iconos ni arranca con Windows: se activa en el menú.

## Instalar

Descarga `Instalar-Repisa.exe` de la [última versión](https://github.com/AppsBy-S/Repisa/releases/latest) y ábrelo. Instala Repisa solo para tu usuario, sin permisos de administrador, en `%LOCALAPPDATA%\Programs\Repisa`. Crea un acceso en Inicio y, si lo marcas, la inicia con Windows.

- **Si ya usabas el `.exe` suelto:** elige «Instalar y traer mis paneles». Copia tus paneles, accesos y copias de seguridad sin tocar los originales. Si la Repisa suelta está abierta, la encuentra sola y la sustituye.
- **Actualizar:** abre el instalador nuevo. Tus paneles se conservan.
- **Desinstalar:** Configuración > Aplicaciones > Aplicaciones instaladas. Devuelve los iconos del escritorio y quita el arranque. Tus paneles se conservan, salvo que marques que se borren.

El programa no está firmado, así que Windows puede mostrar un aviso de SmartScreen. Si prefieres no instalar nada, `Repisa.exe` funciona suelto desde cualquier carpeta en la que puedas escribir.

## Compilar

Hacen falta las Build Tools de Visual Studio (o Visual Studio) con las herramientas de C++ x64 y un SDK de Windows 11.

```
compilar.bat
```

Ejecuta las pruebas y deja en `salida\` el programa, `Repisa.exe`, y su instalador, `Instalar-Repisa.exe`. Con `compilar.bat herramientas` compila además los programas de diagnóstico de `herramientas\` en `obj\`.

## Usar

- **Abrir:** doble clic en un icono (o un clic, si lo eliges en el editor).
- **Añadir:** arrastra al panel programas, accesos directos, archivos, carpetas o enlaces del navegador. El original no se mueve. De los `.lnk` y `.url` se guarda una copia en `accesos\`, que no se borra al quitar el acceso.
- **Clic derecho en un panel:** Modo edición, Personalizar, Mostrar los nombres (los enseña u oculta en ese panel), nuevos paneles (de accesos, de archivos o Tracker), Eliminar panel, Copia de seguridad, Windows y Salir.
- **Modo edición:** arrastra el fondo para mover el panel y los bordes para cambiar su tamaño; arrastra un icono para reordenarlo o llevarlo a otro panel; pulsa la × para quitarlo. Con Alt pulsado no se alinea con las guías.
- **Personalizar:** colores, opacidad, esquinas, marco, sombra, iconos, accesos y estilos. Los cambios se ven al momento.

El panel crece lo justo para que quepan todos los iconos. Si no puede crecer más en la pantalla, rechaza el cambio y muestra un aviso.

Un acceso aparece atenuado cuando su programa ya no está. Si Windows no da el icono de una app (pasa con algunas a escala 125 %), se usa el logotipo que trae la propia app; y si la app se actualizó y su acceso quedó antiguo, se busca por su nombre.

### Efecto cristal

Se activa por panel en «Personalizar…», «Aspecto», y viene apagado. El panel muestra desenfocado el fondo de pantalla que tiene detrás, y encima su color: con menos opacidad se nota más, y con 100 % no se ve.

Solo desenfoca el fondo de pantalla, no los iconos de Windows ni los fondos animados de otros programas. Se calcula una vez y se guarda reducido, así que en reposo no usa CPU ni GPU. Se rehace cuando Windows avisa de que el fondo o la pantalla han cambiado.

### Copia de seguridad

Clic derecho en un panel, «Copia de seguridad»:

- **Guardar una copia…** Un solo archivo con los paneles, estilos y opciones, y con los accesos directos que usan. No incluye los programas ni los archivos a los que apuntan.
- **Restaurar una copia…** Pide confirmación, guarda antes lo que tienes ahora y aplica la copia al momento.

Además, al abrirse, Repisa guarda una copia en `copias\` si algo ha cambiado desde la anterior. Conserva las 10 últimas.

El archivo contiene rutas de tu equipo: tenlo en cuenta antes de compartirlo.

### Sustituir los iconos de Windows

Clic derecho en un panel, «Windows»:

- **Ocultar los iconos del escritorio.** Usa el mismo ajuste que «Ver > Mostrar iconos del escritorio». No mueve ni borra nada. Los iconos vuelven al salir de Repisa, salvo que ya estuvieran ocultos antes.
- **Iniciar con Windows.** Añade Repisa a los programas de inicio del usuario (clave `Run` del registro). También aparece en el Administrador de tareas.
- **Importar lo que hay en el escritorio.** Crea un panel con los programas, carpetas y accesos directos, y otro con los archivos. Omite lo que ya esté en algún panel. En el escritorio no se mueve ni se borra nada.

**Si algo falla y los iconos no vuelven**, cualquiera de estas opciones los recupera:

1. Clic derecho en el escritorio, «Ver», «Mostrar iconos del escritorio». No necesita Repisa.
2. Abrir Repisa y elegir «Salir».
3. Ejecutar `Repisa.exe --restaurar`, que además quita el arranque con Windows.

**Para desinstalar:** elige «Salir», ejecuta `Repisa.exe --restaurar` y borra la carpeta.

### Panel de archivos

Muestra accesos a archivos concretos en una lista, con el icono y el nombre al lado. Se usa igual que los demás: arrastra los archivos al panel.

### Tracker

Muestra el consumo del equipo: CPU con su gráfica y una barra por hilo, RAM, GPU, disco, red y la lista de apps, con sus procesos agrupados. Al pulsar un título (CPU, RAM, GPU o E/S) se ordena por esa columna. Solo lee datos: no cierra programas ni necesita permisos de administrador.

- **Siempre actualizado:** lee los datos cada 1 a 10 segundos (2 por defecto). Deja de leerlos si otras ventanas tapan el panel entero, se apaga la pantalla o se bloquea la sesión.
- **Actualizar al pulsar:** solo mide al hacer clic en el panel. El resto del tiempo no gasta nada.

Se elige con clic derecho en el panel o en «Personalizar…». La lista enseña las apps que caben y dice cuántas quedan fuera. «E/S» es todo lo que la app lee y escribe, no solo en el disco. La red se muestra solo en total.

## config.json

Está junto al `.exe`; si no existe, se crea. Puedes editarlo con el programa en marcha: los cambios se aplican solos y Repisa nunca los pisa. Si tiene un error, se mantienen los ajustes anteriores y, antes de volver a escribirlo, se guarda una copia `config.danado-….json`.

| Clave | Significado |
|---|---|
| `abrir_con` | `doble_clic` o `un_clic` |
| `guias` | `true` o `false`: guías de alineación |
| `ocultar_iconos` | `true` oculta los iconos de Windows mientras Repisa está abierta |
| `estilos` | Lista de estilos con nombre |
| `paneles` | Lista de paneles. Cada uno tiene las claves siguientes |
| `id` | Número propio del panel |
| `x`, `y`, `ancho`, `alto` | Píxeles, desde la esquina de la pantalla integrada |
| `ppp` | Escala a la que se guardaron esos píxeles (96 = 100 %, 120 = 125 %) |
| `fondo`, `opacidad`, `radio` | Color `#RRGGBB`, 0 a 100, y redondeo |
| `cristal` | `true` o `false`: efecto cristal |
| `marco` | `color`, `grosor` y `opacidad` |
| `sombra` | `opacidad` y `tamano` |
| `icono`, `separacion`, `margen` | Medidas a escala 100 % |
| `nombres` | `true` o `false` |
| `tipo` | `archivos` o `tracker`. Sin esta clave es un panel de accesos |
| `tracker` | `siempre` (`true` o `false`), `cada` (segundos), `orden` (`cpu`, `ram`, `gpu` o `es`), `texto` y `acento` (color de las gráficas) |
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

El editor, la apertura de accesos, la importación, las copias de seguridad y el cambio de los iconos de Windows se ejecutan en procesos aparte del mismo `.exe`, que terminan al acabar y devuelven toda su memoria.

## Resultados de la fase 4

Probado el 18-12-2026 con una copia de prueba, salvo donde se indica.

| Criterio | Resultado | ¿Cumple? |
|---|---|---|
| CPU y GPU en reposo con cristal, 2 minutos | 0 ms y sin uso de GPU, con 2 paneles y 7,8 MB de RAM privada | Sí |
| Tracker con cristal, cada 2 s | 0,07 % del equipo, frente a 0,06 % sin cristal | Sí |
| Guardar, cambiarlo todo y restaurar | Configuración y accesos idénticos a los de la copia | Sí |
| Copia dañada o manipulada | Se rechaza, o se omite el acceso que intenta salir de `accesos\` | Sí |
| Reinicio real del Explorador | Los paneles vuelven solos a la misma posición en unos 2 segundos, también los de la versión 0.4.0 en uso | Sí |
| Cambiar el fondo de pantalla con cristal | Sin probar con un cambio real | Pendiente |

## Resultados de la fase 3

Probado el 18-12-2026 con una copia de prueba.

| Criterio | Resultado | ¿Cumple? |
|---|---|---|
| Ocultar, mostrar, y ocultar de nuevo al abrir | Correcto, y los paneles siguen visibles con Win+D | Sí |
| Los iconos vuelven al salir | Sí | Sí |
| Tras un cierre forzado | Quedan ocultos hasta usar una de las tres formas de recuperarlos. `--restaurar` comprobado | Sí |
| Cerrar sesión sin arranque con Windows | Deja los iconos a la vista para la próxima vez (aviso simulado) | Sin prueba real |
| Arranque con Windows | Se escribe y se quita bien en el registro. Falta comprobarlo al iniciar sesión | Pendiente |
| Importar | Probado con una carpeta de muestra: originales intactos y sin duplicados al repetir | Sí |
| CPU y GPU en reposo, 2 minutos | 0 ms y sin uso de GPU, con 3 paneles y 7,7 MB de RAM privada | Sí |

## Resultados del Tracker

Medidos el 18-12-2026 en un equipo de 16 hilos con unos 200 procesos, durante 2 minutos cada modo.

| Criterio | Siempre actualizado, cada 2 s y a la vista | Actualizar al pulsar, sin pulsar |
|---|---|---|
| CPU | 812 ms: 0,04 % del equipo (0,7 % de un hilo) | 0 ms |
| GPU | 0,1 s de uso, menos del 0,1 % | Sin uso |
| RAM privada | 19,6 MB | 14,4 MB |

Con el panel tapado, el gasto baja de unos 20 a 0,3 millones de ciclos por segundo. Con 4 hilos ocupados de 16 marca 24,9 %, y la RAM por app coincide con los contadores de Windows. El bloqueo de la sesión se ha probado con un aviso simulado; el apagado de la pantalla no se ha probado.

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
| Alt+Tab y cambio de escala real | Sin probar en pantalla | Pendiente |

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
| Reiniciar el Explorador | Probado de verdad en la fase 4 | Sí |
| Abrir los accesos | Papelera, Escritorio, Calculadora (Store), Firefox (Store), Obsidian (`.lnk`) y Explorador | Sí |
