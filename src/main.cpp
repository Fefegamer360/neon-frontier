// NEON FRONTIER - punto de entrada, bucle principal y renderizado (SDL2).
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "font.hpp"
#include "game.hpp"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif

namespace {

using nf::Difficulty;
using nf::Game;
using nf::Team;
using nf::UnitType;

enum class Screen { Menu, Battle, Results };

constexpr int kW = 1280;
constexpr int kH = 720;
constexpr float kPi = 3.14159265f;
constexpr int kSlots = 5;  // 4 unidades + descarga energética

struct App {
    SDL_Window* window = nullptr;
    SDL_Renderer* ren = nullptr;
    Screen screen = Screen::Menu;
    Difficulty difficulty = Difficulty::Normal;
    Game game;
    int result = 0;
    float time = 0;
    Uint64 last = 0;
    bool quit = false;
    int selected = 0;       // 0-3 unidades, 4 descarga
    bool pendingDeploy = false;
    float deployX = 0, deployY = 0;
    bool pendingDischarge = false;
    float mouseX = 0, mouseY = 0;
    int wins = 0, losses = 0;
};

SDL_Color neon(int idx, Uint8 a = 255) {
    static const SDL_Color c[] = {
        {0, 200, 255, 255}, {255, 60, 180, 255}, {160, 80, 255, 255},
        {255, 140, 40, 255}, {255, 40, 60, 255}};
    SDL_Color col = c[idx % 5];
    col.a = a;
    return col;
}

int textWidth(const std::string& s, int scale) {
    return s.empty() ? 0 : static_cast<int>(s.size()) * 4 * scale - scale;
}

void setColor(SDL_Renderer* r, SDL_Color c) { SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a); }

void fillCircle(SDL_Renderer* r, float cx, float cy, float rad, SDL_Color col) {
    setColor(r, col);
    int R = static_cast<int>(rad);
    for (int y = -R; y <= R; ++y) {
        int dx = static_cast<int>(std::sqrt(std::max(0.0f, rad * rad - static_cast<float>(y * y))));
        SDL_RenderDrawLine(r, static_cast<int>(cx) - dx, static_cast<int>(cy) + y,
                           static_cast<int>(cx) + dx, static_cast<int>(cy) + y);
    }
}

void glowCircle(SDL_Renderer* r, float cx, float cy, float rad, SDL_Color col, int layers) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
    for (int i = layers; i >= 1; --i) {
        float rr = rad * (1.0f + 0.35f * static_cast<float>(i));
        Uint8 a = static_cast<Uint8>(60 / i);
        fillCircle(r, cx, cy, rr, {col.r, col.g, col.b, a});
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

void ringCircle(SDL_Renderer* r, float cx, float cy, float rad, SDL_Color col) {
    setColor(r, col);
    const int seg = 40;
    for (int i = 0; i < seg; ++i) {
        float a0 = static_cast<float>(i) * 2 * kPi / seg;
        float a1 = static_cast<float>(i + 1) * 2 * kPi / seg;
        SDL_RenderDrawLine(r, static_cast<int>(cx + std::cos(a0) * rad), static_cast<int>(cy + std::sin(a0) * rad),
                           static_cast<int>(cx + std::cos(a1) * rad), static_cast<int>(cy + std::sin(a1) * rad));
    }
}

void frameRect(SDL_Renderer* r, SDL_Rect rc, SDL_Color col) {
    setColor(r, col);
    SDL_RenderDrawRect(r, &rc);
}

void drawButton(SDL_Renderer* r, SDL_Rect rc, const std::string& label, SDL_Color col, bool hot) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    setColor(r, {10, 14, 30, 220});
    SDL_RenderFillRect(r, &rc);
    if (hot) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
        setColor(r, {col.r, col.g, col.b, 50});
        SDL_RenderFillRect(r, &rc);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    }
    frameRect(r, rc, col);
    setColor(r, col);
    nf::drawText(r, rc.x + (rc.w - textWidth(label, 4)) / 2, rc.y + (rc.h - 20) / 2, label, 4);
}

bool inRect(SDL_Rect rc, float x, float y) {
    return x >= rc.x && x < rc.x + rc.w && y >= rc.y && y < rc.y + rc.h;
}

void drawUnit(SDL_Renderer* r, const nf::Unit& u, float t) {
    SDL_Color base = u.team == Team::Player ? neon(0) : neon(4);
    if (u.flash > 0.01f) base = {255, 255, 255, 255};
    float rad = nf::statsFor(u.type).radius;
    glowCircle(r, u.x, u.y, rad * 0.8f, base, 3);
    fillCircle(r, u.x, u.y, rad, base);
    fillCircle(r, u.x, u.y, rad * 0.45f, {20, 20, 35, 255});
    if (u.type == UnitType::Heavy) ringCircle(r, u.x, u.y, rad + 3 + std::sin(t * 4) * 2, neon(3));
    if (u.type == UnitType::Stealth) ringCircle(r, u.x, u.y, rad + 2, neon(2));
    if (u.type == UnitType::Scout) ringCircle(r, u.x, u.y, rad + 2, neon(0));
    const float maxHp = nf::statsFor(u.type).maxHp;
    if (u.hp < maxHp) {
        float ratio = u.hp / maxHp;
        setColor(r, {40, 40, 40, 255});
        SDL_Rect bg{static_cast<int>(u.x - 14), static_cast<int>(u.y - rad - 8), 28, 3};
        SDL_RenderFillRect(r, &bg);
        setColor(r, base);
        SDL_Rect fg{bg.x, bg.y, static_cast<int>(28 * ratio), 3};
        SDL_RenderFillRect(r, &fg);
    }
}

void drawCore(SDL_Renderer* r, const nf::Core& c, SDL_Color col, float t) {
    float pulse = 1.0f + 0.08f * std::sin(t * 3.0f);
    glowCircle(r, c.x, c.y, 34 * pulse, col, 4);
    fillCircle(r, c.x, c.y, 26, col);
    fillCircle(r, c.x, c.y, 14, {12, 12, 24, 255});
    ringCircle(r, c.x, c.y, 34 + std::sin(t * 2) * 3, col);
}

void drawBattle(App& app) {
    SDL_Renderer* r = app.ren;
    const Game& g = app.game;
    const float t = app.time;

    // Fondo y cuadrícula.
    setColor(r, {6, 8, 18, 255});
    SDL_RenderClear(r);
    setColor(r, {18, 26, 52, 255});
    for (int x = 0; x < kW; x += 64) SDL_RenderDrawLine(r, x, 0, x, kH);
    for (int y = 0; y < kH; y += 64) SDL_RenderDrawLine(r, 0, y, kW, y);
    int sy = static_cast<int>(std::fmod(t * 120.0f, static_cast<float>(kH)));
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
    setColor(r, {0, 120, 160, 60});
    SDL_RenderDrawLine(r, 0, sy, kW, sy);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    // Zonas: color según control.
    for (size_t i = 0; i < g.zones().size(); ++i) {
        const nf::Zone& z = g.zones()[i];
        SDL_Color col = z.control > 0.05f ? neon(0) : z.control < -0.05f ? neon(4) : neon(2, 180);
        glowCircle(r, z.x, z.y, z.radius * 0.6f, col, 2);
        ringCircle(r, z.x, z.y, z.radius, col);
        ringCircle(r, z.x, z.y, z.radius * (0.9f + 0.05f * std::sin(t * 2 + static_cast<float>(i))), col);
        // Barra de captura.
        int bw = 80;
        SDL_Rect bg{static_cast<int>(z.x - bw / 2), static_cast<int>(z.y + z.radius + 10), bw, 4};
        setColor(r, {40, 40, 60, 255});
        SDL_RenderFillRect(r, &bg);
        float v = (z.control + 1.0f) * 0.5f;
        SDL_Rect fg{bg.x, bg.y, static_cast<int>(bw * v), 4};
        setColor(r, neon(v > 0.5f ? 0 : 4));
        SDL_RenderFillRect(r, &fg);
    }

    // Núcleos.
    drawCore(r, g.playerCore(), neon(0), t);
    drawCore(r, g.enemyCore(), neon(4), t);

    // Disparos y explosiones.
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
    for (const auto& s : g.shots()) {
        setColor(r, s.team == Team::Player ? neon(0, 180) : neon(1, 180));
        SDL_RenderDrawLine(r, static_cast<int>(s.x0), static_cast<int>(s.y0), static_cast<int>(s.x1), static_cast<int>(s.y1));
    }
    for (const auto& b : g.bursts()) {
        float p = b.t / b.maxT;
        float rad = b.radius * p;
        Uint8 a = static_cast<Uint8>(255 * (1.0f - p));
        SDL_Color col = b.team == Team::Player ? neon(0, a) : neon(4, a);
        ringCircle(r, b.x, b.y, rad, col);
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    for (const auto& u : g.units()) drawUnit(r, u, t);

    // Vista previa de despliegue.
    if (app.selected < 4 && app.mouseX < kW * 0.5f && app.mouseY > 80 && app.mouseY < kH - 110) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
        glowCircle(r, app.mouseX, app.mouseY, nf::statsFor(static_cast<UnitType>(app.selected)).radius, neon(0), 2);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    }

    // HUD superior.
    setColor(r, {8, 12, 26, 230});
    SDL_Rect top{0, 0, kW, 64};
    SDL_RenderFillRect(r, &top);
    setColor(r, neon(0));
    SDL_RenderDrawLine(r, 0, 64, kW, 64);

    int secs = static_cast<int>(std::max(0.0f, g.timeLeft()));
    char buf[64];
    std::snprintf(buf, sizeof buf, "%02d:%02d", secs / 60, secs % 60);
    setColor(r, neon(2));
    nf::drawText(r, 20, 14, buf, 4);

    // Energía del jugador.
    float e = g.energy(Team::Player) / Game::kEnergyMax;
    SDL_Rect eb{160, 20, 300, 16};
    frameRect(r, eb, neon(0));
    SDL_Rect ef{eb.x + 2, eb.y + 2, static_cast<int>((eb.w - 4) * e), eb.h - 4};
    setColor(r, neon(0));
    SDL_RenderFillRect(r, &ef);
    if (e >= 0.999f) glowCircle(r, eb.x + eb.w, eb.y + 8, 8, neon(3), 3);
    std::snprintf(buf, sizeof buf, "ENERGIA %d", static_cast<int>(g.energy(Team::Player)));
    setColor(r, neon(0));
    nf::drawText(r, eb.x, 40, buf, 2);

    // Salud de los núcleos.
    float ph = g.playerCore().hp / g.playerCore().maxHp;
    float eh = g.enemyCore().hp / g.enemyCore().maxHp;
    SDL_Rect pb{500, 20, 180, 10};
    frameRect(r, pb, neon(0));
    SDL_Rect pf{pb.x + 2, pb.y + 2, static_cast<int>((pb.w - 4) * ph), pb.h - 4};
    setColor(r, neon(0));
    SDL_RenderFillRect(r, &pf);
    SDL_Rect eB{kW - 200, 20, 180, 10};
    frameRect(r, eB, neon(4));
    SDL_Rect eF{eB.x + 2, eB.y + 2, static_cast<int>((eB.w - 4) * eh), eB.h - 4};
    setColor(r, neon(4));
    SDL_RenderFillRect(r, &eF);
    setColor(r, neon(0));
    nf::drawText(r, 500, 36, "TU NUCLEO", 2);
    setColor(r, neon(4));
    nf::drawText(r, kW - 200, 36, "NUCLEO IA", 2);

    // Control territorial.
    std::snprintf(buf, sizeof buf, "ZONAS %d-%d", g.zonesOwned(Team::Player), g.zonesOwned(Team::Enemy));
    setColor(r, neon(2));
    nf::drawText(r, 760, 20, buf, 3);

    // Barra inferior de módulos.
    const int barY = kH - 96;
    setColor(r, {8, 12, 26, 230});
    SDL_Rect bottom{0, barY, kW, 96};
    SDL_RenderFillRect(r, &bottom);
    setColor(r, neon(0));
    SDL_RenderDrawLine(r, 0, barY, kW, barY);

    static const char* kNames[kSlots] = {"SCOUT", "ASSAULT", "HEAVY", "STEALTH", "DESCARGA"};
    for (int i = 0; i < kSlots; ++i) {
        SDL_Rect slot{20 + i * 200, barY + 14, 180, 66};
        bool sel = app.selected == i;
        SDL_Color col = i < 4 ? neon(i == 0 ? 0 : i == 1 ? 1 : i == 2 ? 3 : 2) : neon(4);
        drawButton(r, slot, std::to_string(i + 1) + " " + kNames[i], col, sel);
        if (i < 4) {
            std::snprintf(buf, sizeof buf, "COSTO %d", static_cast<int>(nf::statsFor(static_cast<UnitType>(i)).cost));
            setColor(r, col);
            nf::drawText(r, slot.x + 8, slot.y + 46, buf, 2);
        } else {
            setColor(r, col);
            if (g.dischargeReady()) nf::drawText(r, slot.x + 8, slot.y + 46, "LISTA", 2);
            else nf::drawText(r, slot.x + 8, slot.y + 46, "RECARGA", 2);
        }
    }

    // Información de la unidad seleccionada / ayuda.
    setColor(r, neon(0));
    if (app.selected < 4) {
        const nf::UnitStats& s = nf::statsFor(static_cast<UnitType>(app.selected));
        std::snprintf(buf, sizeof buf, "%s VIDA %d DANO %d", s.name, static_cast<int>(s.maxHp), static_cast<int>(s.damage));
        nf::drawText(r, 1060, barY + 22, buf, 2);
    } else {
        nf::drawText(r, 1060, barY + 22, "SPACE DESCARGA", 2);
    }
    nf::drawText(r, 1060, barY + 60, "ESC MENU", 2);

    // Indicador de descarga y energía máxima.
    if (g.dischargeReady()) {
        glowCircle(r, kW * 0.5f, kH * 0.5f, 6, neon(3), 2);
    }
}

void drawMenu(App& app) {
    SDL_Renderer* r = app.ren;
    setColor(r, {6, 8, 18, 255});
    SDL_RenderClear(r);
    setColor(r, {18, 26, 52, 255});
    for (int x = 0; x < kW; x += 64) SDL_RenderDrawLine(r, x, 0, x, kH);
    for (int y = 0; y < kH; y += 64) SDL_RenderDrawLine(r, 0, y, kW, y);

    float t = app.time;
    glowCircle(r, kW * 0.5f, 150, 120 + std::sin(t) * 6, neon(1), 4);
    setColor(r, neon(0));
    nf::drawText(r, (kW - textWidth("NEON", 8)) / 2, 80, "NEON", 8);
    setColor(r, neon(1));
    nf::drawText(r, (kW - textWidth("FRONTIER", 8)) / 2, 180, "FRONTIER", 8);

    SDL_Rect jugar{(kW - 420) / 2, 330, 420, 58};
    SDL_Rect dif{(kW - 420) / 2, 410, 420, 58};
    std::string difLabel = std::string("DIFICULTAD ") + (app.difficulty == Difficulty::Easy ? "FACIL"
                         : app.difficulty == Difficulty::Normal ? "NORMAL" : "DIFICIL");
    drawButton(r, jugar, "JUGAR", neon(0), inRect(jugar, app.mouseX, app.mouseY));
    drawButton(r, dif, difLabel, neon(2), inRect(dif, app.mouseX, app.mouseY));
    setColor(r, neon(3));
    std::string stats = "VICTORIAS " + std::to_string(app.wins) + "  DERROTAS " + std::to_string(app.losses);
    nf::drawText(r, (kW - textWidth(stats, 3)) / 2, 520, stats, 3);
}

void drawResults(App& app) {
    SDL_Renderer* r = app.ren;
    setColor(r, {6, 8, 18, 255});
    SDL_RenderClear(r);
    const bool won = app.result > 0;
    SDL_Color col = won ? neon(0) : neon(4);
    glowCircle(r, kW * 0.5f, 160, 90, col, 4);
    setColor(r, col);
    const char* title = won ? "VICTORIA" : "DERROTA";
    nf::drawText(r, (kW - textWidth(title, 8)) / 2, 110, title, 8);

    char buf[128];
    const Game& g = app.game;
    int secs = static_cast<int>(g.elapsed());
    setColor(r, neon(2));
    std::snprintf(buf, sizeof buf, "DURACION %02d:%02d", secs / 60, secs % 60);
    nf::drawText(r, 400, 320, buf, 3);
    std::snprintf(buf, sizeof buf, "UNIDADES DESPLEGADAS %d", g.unitsDeployed(Team::Player));
    nf::drawText(r, 400, 360, buf, 3);
    std::snprintf(buf, sizeof buf, "UNIDADES PERDIDAS %d", g.unitsLost(Team::Player));
    nf::drawText(r, 400, 400, buf, 3);
    std::snprintf(buf, sizeof buf, "ZONAS CONTROLADAS %d", g.zonesOwned(Team::Player));
    nf::drawText(r, 400, 440, buf, 3);
    int reward = won ? 150 + static_cast<int>(g.timeLeft()) : 40;
    std::snprintf(buf, sizeof buf, "RECOMPENSA %d CREDITOS", reward);
    setColor(r, neon(3));
    nf::drawText(r, 400, 480, buf, 3);

    SDL_Rect rc{(kW - 360) / 2, 580, 360, 58};
    drawButton(r, rc, "MENU", neon(0), inRect(rc, app.mouseX, app.mouseY));
}

void startBattle(App& app) {
    app.game.reset(app.difficulty);
    app.selected = 0;
    app.screen = Screen::Battle;
}

void handleMenuClick(App& app, float x, float y) {
    SDL_Rect jugar{(kW - 420) / 2, 330, 420, 58};
    SDL_Rect dif{(kW - 420) / 2, 410, 420, 58};
    if (inRect(jugar, x, y)) {
        startBattle(app);
    } else if (inRect(dif, x, y)) {
        app.difficulty = app.difficulty == Difficulty::Easy ? Difficulty::Normal
                       : app.difficulty == Difficulty::Normal ? Difficulty::Hard : Difficulty::Easy;
    }
}

void handleKey(App& app, SDL_Keycode key) {
    if (app.screen == Screen::Battle) {
        if (key >= SDLK_1 && key <= SDLK_5) app.selected = key - SDLK_1;
        if (key == SDLK_SPACE) app.pendingDischarge = true;
        if (key == SDLK_ESCAPE) app.screen = Screen::Menu;
    } else if (app.screen == Screen::Menu) {
        if (key == SDLK_RETURN) startBattle(app);
        if (key == SDLK_ESCAPE) app.quit = true;
    } else if (app.screen == Screen::Results) {
        if (key == SDLK_RETURN || key == SDLK_ESCAPE) app.screen = Screen::Menu;
    }
}

void handlePointerDown(App& app, float lx, float ly) {
    app.mouseX = lx;
    app.mouseY = ly;
    if (app.screen == Screen::Menu) {
        handleMenuClick(app, lx, ly);
    } else if (app.screen == Screen::Results) {
        SDL_Rect rc{(kW - 360) / 2, 580, 360, 58};
        if (inRect(rc, lx, ly)) app.screen = Screen::Menu;
    } else {
        // Barra inferior: seleccionar módulo.
        const int barY = kH - 96;
        if (ly >= barY) {
            for (int i = 0; i < kSlots; ++i) {
                SDL_Rect slot{20 + i * 200, barY + 14, 180, 66};
                if (inRect(slot, lx, ly)) {
                    if (i == 4) app.pendingDischarge = true;
                    else app.selected = i;
                }
            }
        } else if (ly > 80 && ly < kH - 110 && lx < kW * 0.5f && app.selected < 4) {
            app.pendingDeploy = true;
            app.deployX = lx;
            app.deployY = ly;
        }
    }
}

void processEvents(App& app) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
            case SDL_QUIT:
                app.quit = true;
                break;
            case SDL_KEYDOWN:
                handleKey(app, e.key.keysym.sym);
                break;
            case SDL_MOUSEMOTION: {
                float lx, ly;
                SDL_RenderWindowToLogical(app.ren, e.motion.x, e.motion.y, &lx, &ly);
                app.mouseX = lx;
                app.mouseY = ly;
                break;
            }
#ifndef __EMSCRIPTEN__
            case SDL_MOUSEBUTTONDOWN: {
                if (e.button.button != SDL_BUTTON_LEFT) break;
                float lx, ly;
                SDL_RenderWindowToLogical(app.ren, e.button.x, e.button.y, &lx, &ly);
                handlePointerDown(app, lx, ly);
                break;
            }
            case SDL_FINGERDOWN: {
                int windowW = 0, windowH = 0;
                SDL_GetWindowSize(app.window, &windowW, &windowH);
                if (windowW <= 0 || windowH <= 0) break;
                float lx, ly;
                SDL_RenderWindowToLogical(app.ren,
                    static_cast<int>(e.tfinger.x * windowW),
                    static_cast<int>(e.tfinger.y * windowH), &lx, &ly);
                handlePointerDown(app, lx, ly);
                break;
            }
#endif
            default:
                break;
        }
    }
}

void frame(App& app) {
    Uint64 now = SDL_GetPerformanceCounter();
    float dt = app.last ? static_cast<float>(now - app.last) / static_cast<float>(SDL_GetPerformanceFrequency()) : 0.0f;
    app.last = now;
    app.time += dt;

    processEvents(app);
    if (app.quit) {
#ifdef __EMSCRIPTEN__
        emscripten_cancel_main_loop();
#endif
        return;
    }

    if (app.screen == Screen::Battle) {
        nf::Input in;
        in.mx = app.deployX;
        in.my = app.deployY;
        if (app.pendingDeploy) {
            in.clickDeploy = true;
            in.deployType = app.selected;
            app.pendingDeploy = false;
        }
        if (app.pendingDischarge) {
            in.clickDischarge = true;
            app.pendingDischarge = false;
        }
        int res = app.game.update(dt, in);
        if (res != 0) {
            app.result = res;
            if (res > 0) ++app.wins;
            else ++app.losses;
            app.screen = Screen::Results;
        }
        drawBattle(app);
    } else if (app.screen == Screen::Menu) {
        drawMenu(app);
    } else {
        drawResults(app);
    }
    SDL_RenderPresent(app.ren);
}

#ifdef __EMSCRIPTEN__
App* gApp = nullptr;

EM_BOOL emMouseDown(int, const EmscriptenMouseEvent* event, void* userData) {
    App* app = static_cast<App*>(userData);
    if (!app || !app->ren || !event || event->button != 0) return EM_FALSE;

    double cssW = 0.0, cssH = 0.0;
    int windowW = 0, windowH = 0;
    if (emscripten_get_element_css_size("#canvas", &cssW, &cssH) != EMSCRIPTEN_RESULT_SUCCESS ||
        cssW <= 0.0 || cssH <= 0.0) return EM_FALSE;
    SDL_GetWindowSize(app->window, &windowW, &windowH);
    if (windowW <= 0 || windowH <= 0) return EM_FALSE;

    const int px = static_cast<int>(event->canvasX * windowW / cssW);
    const int py = static_cast<int>(event->canvasY * windowH / cssH);
    float lx = 0.0f, ly = 0.0f;
    SDL_RenderWindowToLogical(app->ren, px, py, &lx, &ly);
    handlePointerDown(*app, lx, ly);
    return EM_TRUE;
}

EM_BOOL emTouchStart(int, const EmscriptenTouchEvent* event, void* userData) {
    App* app = static_cast<App*>(userData);
    if (!app || !app->ren || !event) return EM_FALSE;

    double cssW = 0.0, cssH = 0.0;
    int windowW = 0, windowH = 0;
    if (emscripten_get_element_css_size("#canvas", &cssW, &cssH) != EMSCRIPTEN_RESULT_SUCCESS ||
        cssW <= 0.0 || cssH <= 0.0) return EM_FALSE;
    SDL_GetWindowSize(app->window, &windowW, &windowH);
    if (windowW <= 0 || windowH <= 0) return EM_FALSE;

    for (int i = 0; i < event->numTouches; ++i) {
        const EmscriptenTouchPoint& touch = event->touches[i];
        if (!touch.isChanged) continue;
        const int px = static_cast<int>(touch.canvasX * windowW / cssW);
        const int py = static_cast<int>(touch.canvasY * windowH / cssH);
        float lx = 0.0f, ly = 0.0f;
        SDL_RenderWindowToLogical(app->ren, px, py, &lx, &ly);
        handlePointerDown(*app, lx, ly);
        return EM_TRUE;
    }
    return EM_FALSE;
}

void emFrame() {
    if (gApp) frame(*gApp);
}
#endif

}  // namespace

int main(int, char**) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "No se pudo iniciar SDL: %s\n", SDL_GetError());
        return 1;
    }
    static App app;
    app.window = SDL_CreateWindow("NEON FRONTIER", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  kW, kH, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!app.window) {
        std::fprintf(stderr, "No se pudo crear la ventana: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    app.ren = SDL_CreateRenderer(app.window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!app.ren) app.ren = SDL_CreateRenderer(app.window, -1, SDL_RENDERER_SOFTWARE);
    if (!app.ren) {
        std::fprintf(stderr, "No se pudo crear el renderizador: %s\n", SDL_GetError());
        SDL_DestroyWindow(app.window);
        SDL_Quit();
        return 1;
    }
    SDL_RenderSetLogicalSize(app.ren, kW, kH);
    SDL_SetRenderDrawBlendMode(app.ren, SDL_BLENDMODE_BLEND);

#ifdef __EMSCRIPTEN__
    gApp = &app;
    emscripten_set_mousedown_callback("#canvas", &app, EM_TRUE, emMouseDown);
    emscripten_set_touchstart_callback("#canvas", &app, EM_TRUE, emTouchStart);
    emscripten_set_main_loop(emFrame, 0, 1);
#else
    while (!app.quit) frame(app);
#endif

    SDL_DestroyRenderer(app.ren);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    return 0;
}
