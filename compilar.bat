@echo off
rem Compila Repisa.exe (Release x64, runtime estatico) y ejecuta las pruebas.
rem Uso: compilar.bat [herramientas]     Salida: salida\Repisa.exe
setlocal
cd /d "%~dp0"
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo No encuentro el compilador de C++ de Visual Studio.& exit /b 1
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist salida mkdir salida
if not exist obj mkdir obj
set OPC=/nologo /std:c++20 /utf-8 /W4 /permissive- /O1 /GL /GS /Gy /MT /EHsc /MP /DNDEBUG /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Foobj\
cl %OPC% pruebas\pruebas.cpp /Fe:obj\pruebas.exe /link /LTCG || exit /b 1
.\obj\pruebas.exe || exit /b 1
rc /nologo /fo obj\app.res src\app.rc || exit /b 1
cl %OPC% src\main.cpp src\config.cpp src\iconos.cpp src\dibujo.cpp src\editor.cpp src\metricas.cpp src\tracker.cpp src\escritorio.cpp src\cristal.cpp src\copia.cpp src\desinstalar.cpp obj\app.res /Fe:obj\Repisa.exe /link /LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS /MANIFEST:NO /CETCOMPAT /DELAYLOAD:comctl32.dll /DELAYLOAD:comdlg32.dll /DELAYLOAD:uxtheme.dll /DELAYLOAD:pdh.dll /DELAYLOAD:iphlpapi.dll delayimp.lib || exit /b 1
copy /y obj\Repisa.exe salida\Repisa.exe >nul || (echo Cierra Repisa y vuelve a compilar: el programa nuevo esta en obj\Repisa.exe& exit /b 1)
rc /nologo /fo obj\instalador.res instalador\instalador.rc || exit /b 1
cl %OPC% instalador\instalador.cpp obj\instalador.res /Fe:obj\Instalar-Repisa.exe /link /LTCG /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS /MANIFEST:NO /CETCOMPAT || exit /b 1
copy /y obj\Instalar-Repisa.exe salida\Instalar-Repisa.exe >nul || exit /b 1
echo Listo: salida\Repisa.exe y salida\Instalar-Repisa.exe
if /i not "%~1"=="herramientas" exit /b 0
for %%h in (inspeccionar comprobar comprobar_fase2) do cl /nologo /std:c++20 /utf-8 /EHsc /O1 /MT /DUNICODE /D_UNICODE /Foobj\ herramientas\%%h.cpp /Fe:obj\%%h.exe || exit /b 1
cl /nologo /std:c++20 /utf-8 /EHsc /O1 /MT /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DUNICODE /D_UNICODE /Foobj\ herramientas\ver_metricas.cpp src\metricas.cpp /Fe:obj\ver_metricas.exe user32.lib || exit /b 1
cl /nologo /std:c++20 /utf-8 /EHsc /O1 /MT /Foobj\ herramientas\ensayo_escritorio.cpp /Fe:obj\ensayo_escritorio.exe /link /MANIFEST:EMBED /MANIFESTUAC:NO /MANIFESTINPUT:src\app.manifest || exit /b 1
