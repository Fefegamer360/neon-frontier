cmake_minimum_required(VERSION 3.16)
project(NeonFrontier LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(neon_frontier
    src/main.cpp
    src/game.cpp
)
target_include_directories(neon_frontier PRIVATE src)

if(EMSCRIPTEN)
    # Compilación WebAssembly con el puerto de SDL2 de Emscripten.
    # Sin SharedArrayBuffer ni aislamiento de origen: funciona en GitHub Pages.
    target_compile_options(neon_frontier PRIVATE -sUSE_SDL=2)
    target_link_options(neon_frontier PRIVATE
        -sUSE_SDL=2
        -sMIN_WEBGL_VERSION=2
        -sMAX_WEBGL_VERSION=2
        -sALLOW_MEMORY_GROWTH=1
        -sINITIAL_MEMORY=64MB
        -sENVIRONMENT=web
        -sFILESYSTEM=0
        -sEXIT_RUNTIME=0
        --shell-file ${CMAKE_SOURCE_DIR}/platform/shell.html
        -O2
    )
    # Genera index.html, index.js e index.wasm (rutas relativas, apto para subdirectorios).
    set_target_properties(neon_frontier PROPERTIES OUTPUT_NAME "index" SUFFIX ".html")
else()
    find_package(SDL2 REQUIRED)
    target_link_libraries(neon_frontier PRIVATE SDL2::SDL2)
endif()
