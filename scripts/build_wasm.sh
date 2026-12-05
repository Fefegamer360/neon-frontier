#!/usr/bin/env bash
# Compila NEON FRONTIER a WebAssembly y deja la versión web lista en ./web
# Requiere Emscripten activado (source emsdk_env.sh) y CMake 3.16+.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD="$ROOT/build-wasm"

if ! command -v emcmake >/dev/null 2>&1; then
  echo "Error: no se encontró emcmake. Activa Emscripten con: source /ruta/a/emsdk/emsdk_env.sh" >&2
  exit 1
fi

emcmake cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD" --config Release --parallel

mkdir -p "$ROOT/web"
cp "$BUILD/index.html" "$BUILD/index.js" "$BUILD/index.wasm" "$ROOT/web/"

echo "Listo. Archivos generados en: $ROOT/web"
echo "Para probar localmente: python3 -m http.server 8000 --directory \"$ROOT/web\""
echo "Luego abre http://localhost:8000/"
