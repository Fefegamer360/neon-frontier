// Fuente de mapa de bits 3x5 propia (no depende de SDL_ttf).
#pragma once
#include <SDL.h>
#include <cstring>
#include <string>

namespace nf {

// Cada glifo: 5 filas de 3 bits (bit 2 = columna izquierda).
inline bool glyphRows(char c, unsigned char out[5]) {
    static const char* kKeys = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-/%.+ ";
    static const unsigned char kData[][5] = {
        {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4},
        {3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},{5,5,6,5,5},{4,4,4,4,7},
        {5,7,7,5,5},{5,7,7,7,5},{2,5,5,5,2},{6,5,6,4,4},{2,5,5,7,3},{6,5,6,5,5},
        {3,4,2,1,6},{7,2,2,2,2},{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},
        {5,5,2,2,2},{7,1,2,4,7},
        {7,5,5,5,7},{2,6,2,2,7},{6,1,2,4,7},{6,1,2,1,6},{5,5,7,1,1},{7,4,6,1,6},
        {3,4,6,5,2},{7,1,2,2,2},{2,5,2,5,2},{2,5,3,1,6},
        {0,2,0,2,0},{0,0,7,0,0},{1,1,2,4,4},{5,1,2,4,5},{0,0,0,0,0},{0,2,7,2,0},{0,0,0,0,0}
    };
    for (int i = 0; kKeys[i]; ++i) {
        if (kKeys[i] == c) {
            std::memcpy(out, kData[i], 5);
            return true;
        }
    }
    return false;
}

// Dibuja texto con escala entera. Devuelve el ancho en píxeles.
inline int drawText(SDL_Renderer* r, int x, int y, const std::string& text, int scale) {
    int cx = x;
    for (char raw : text) {
        char c = (raw >= 'a' && raw <= 'z') ? static_cast<char>(raw - 32) : raw;
        unsigned char rows[5];
        if (glyphRows(c, rows)) {
            for (int row = 0; row < 5; ++row)
                for (int col = 0; col < 3; ++col)
                    if (rows[row] & (4 >> col)) {
                        SDL_Rect px{cx + col * scale, y + row * scale, scale, scale};
                        SDL_RenderFillRect(r, &px);
                    }
        }
        cx += 4 * scale;
    }
    return cx - x;
}

}  // namespace nf
