@echo off
rem Compila la versión nativa de Windows de NEON FRONTIER.
rem Requiere CMake, Visual Studio 2022 (C++) y SDL2.
rem Define SDL2_DIR apuntando a la carpeta que contiene SDL2Config.cmake
rem (por ejemplo: set SDL2_DIR=C:\libs\SDL2\cmake), o usa vcpkg:
rem   vcpkg install sdl2:x64-windows

setlocal
set ROOT=%~dp0..
set BUILD=%ROOT%\build-win

cmake -S "%ROOT%" -B "%BUILD%" -G "Visual Studio 17 2022" -A x64 %CMAKE_EXTRA_ARGS%
if errorlevel 1 goto :fail

cmake --build "%BUILD%" --config Release
if errorlevel 1 goto :fail

echo.
echo Listo: %BUILD%\Release\neon_frontier.exe
echo Copia SDL2.dll junto al ejecutable antes de abrirlo.
exit /b 0

:fail
echo Error durante la compilacion.
exit /b 1
