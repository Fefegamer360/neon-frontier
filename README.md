# NEON FRONTIER

Juego de estrategia táctica en tiempo real, con ambientación cyberpunk. Dos corporaciones se disputan una ciudad energética abandonada: destruye el núcleo enemigo o controla más zonas al terminar el tiempo.

Está escrito en C++17 con SDL2 y se compila a WebAssembly con Emscripten. La lógica del juego no usa HTML, CSS ni JavaScript; el HTML que genera Emscripten solo carga el módulo WASM.

## Jugar en línea

Cuando GitHub Pages esté activo, el juego está en `https://USUARIO.github.io/neon-frontier/`.

## Controles

| Acción | Teclado / ratón | Táctil |
|---|---|---|
| Elegir unidad | Teclas `1` a `4` o clic en la barra inferior | Toque en la barra inferior |
| Desplegar | Clic en la mitad izquierda del campo | Toque en la mitad izquierda |
| Descarga energética (requiere 2 zonas) | `Espacio` o barra inferior, tecla `5` | Toque en la barra, botón 5 |
| Volver al menú | `Esc` | No disponible |
| Elegir dificultad | Clic en DIFICULTAD | Toque |

Mando de videojuegos: pendiente. Este build no lo soporta todavía.

## Estructura

```
src/game.hpp, src/game.cpp   Núcleo de simulación (sin SDL): unidades, zonas, energía, IA, victoria
src/main.cpp                 Ventana, renderizado, entrada y pantallas (SDL2)
src/font.hpp                 Fuente de mapa de bits propia (sin SDL_ttf)
platform/shell.html          Plantilla HTML con pantalla de carga y mensajes de error
CMakeLists.txt               Proyecto CMake (WASM y nativo)
scripts/build_wasm.sh        Compilación WebAssembly
scripts/build_windows.bat    Compilación nativa de Windows
web/                         Carpeta publicada en GitHub Pages
.github/workflows/pages.yml  Recompila y publica al actualizar main
```

## Compilar la versión web (WebAssembly)

1. Instala Emscripten (3.1.64 o superior) siguiendo la guía oficial, y actívalo:
   ```bash
   git clone https://github.com/emscripten-core/emsdk.git
   cd emsdk && ./emsdk install 3.1.64 && ./emsdk activate 3.1.64
   source ./emsdk_env.sh
   ```
2. Desde la raíz del proyecto:
   ```bash
   ./scripts/build_wasm.sh
   ```
   Esto genera `web/index.html`, `web/index.js` y `web/index.wasm`. SDL2 se descarga automáticamente por el puerto de Emscripten (`-sUSE_SDL=2`).
3. Prueba local (el WASM no funciona abriendo el archivo directamente con `file://`):
   ```bash
   python3 -m http.server 8000 --directory web
   ```
   Abre `http://localhost:8000/`.

## Compilar la versión nativa de Windows

Requiere Visual Studio 2022 con C++, CMake y SDL2 (por ejemplo con vcpkg: `vcpkg install sdl2:x64-windows`).

```bat
set SDL2_DIR=C:\ruta\a\SDL2\cmake
scripts\build_windows.bat
```

El ejecutable queda en `build-win\Release\neon_frontier.exe`. Copia `SDL2.dll` junto a él.

## Publicar en GitHub Pages

El repositorio incluye un workflow que hace todo automáticamente. Solo necesitas:

1. Subir el proyecto a un repositorio público en GitHub, con la rama `main`.
2. Esperar a que termine el workflow **Publicar en GitHub Pages** en la pestaña *Actions*. En la primera ejecución también activa GitHub Pages.
3. Si Pages no se activa solo: *Settings → Pages → Build and deployment → Source: GitHub Actions*.

Cada vez que se actualiza `main`, el workflow vuelve a compilar el WASM y publica la versión nueva.

Para publicar manualmente sin el workflow, compila con `scripts/build_wasm.sh` y sube la carpeta `web/` como sitio estático. Las rutas son relativas, así que funciona en subdirectorios como `/neon-frontier/`. No se usa `SharedArrayBuffer`, por lo que no hacen falta cabeceras especiales de servidor.

## Estado actual

- Implementado: campo de batalla con tres zonas, captura por presencia, energía con regeneración y efecto al llegar al máximo, cuatro tipos de unidad con movimiento, detección, selección de objetivo y combate, descarga energética, IA con tres dificultades, pantalla de resultados, pantalla de carga y mensajes de error.
- Pendiente: selección de ocho módulos, instalaciones, habilidades EMP/Overcharge/Escudo, modos Supervivencia/Desafíos/Entrenamiento, progresión y guardado persistente, audio, mandos de videojuegos y opciones gráficas.
- El renderizado usa `SDL_Renderer` sobre OpenGL ES 3 (WebGL 2 en el navegador) en lugar de llamadas OpenGL directas, para mantener el motor pequeño y portable.
