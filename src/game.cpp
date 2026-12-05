// NEON FRONTIER - implementación de la simulación.
#include "game.hpp"

#include <algorithm>
#include <cmath>

namespace nf {

namespace {
float dist(float ax, float ay, float bx, float by) {
    return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by));
}

const UnitStats kStats[static_cast<int>(UnitType::Count)] = {
    //  nombre     vida  daño  vel   alcance cadencia costo radio
    {"Scout Drone", 60, 6, 130, 150, 0.6f, 10, 9},
    {"Assault Bot", 110, 12, 85, 170, 0.9f, 20, 12},
    {"Heavy Walker", 260, 22, 50, 130, 1.4f, 40, 16},
    {"Stealth Unit", 75, 26, 95, 120, 1.8f, 30, 10},
};

int teamIdx(Team t) { return static_cast<int>(t); }
Team other(Team t) { return t == Team::Player ? Team::Enemy : Team::Player; }
}  // namespace

const UnitStats& statsFor(UnitType t) { return kStats[static_cast<int>(t)]; }

void Game::reset(Difficulty d, float seconds) {
    difficulty_ = d;
    units_.clear();
    shots_.clear();
    bursts_.clear();
    zones_ = {
        {Game::kWorldW * 0.25f, Game::kWorldH * 0.5f, 70.0f, 0.0f},  // izquierda
        {Game::kWorldW * 0.50f, Game::kWorldH * 0.5f, 70.0f, 0.0f},  // central
        {Game::kWorldW * 0.75f, Game::kWorldH * 0.5f, 70.0f, 0.0f},  // derecha
    };
    cores_ = {Core{160, 360}, Core{1120, 360}};
    energy_ = {40.0f, 40.0f};
    deployed_ = {0, 0};
    lost_ = {0, 0};
    aiThink_ = {0, 0};
    timeLeft_ = seconds;
    elapsed_ = 0;
    energyFullTimer_ = 0;
    dischargeCd_ = 0;
    dischargeReady_ = false;
    finished_ = false;
}

int Game::zonesOwned(Team t) const {
    int n = 0;
    for (const auto& z : zones_) {
        if (t == Team::Player && z.control > 0.5f) ++n;
        if (t == Team::Enemy && z.control < -0.5f) ++n;
    }
    return n;
}

bool Game::deployPlayer(UnitType t, float x, float y) {
    const UnitStats& s = statsFor(t);
    int ti = teamIdx(Team::Player);
    if (energy_[ti] < s.cost) return false;
    // Solo se puede desplegar en la mitad propia del mapa.
    if (x > kWorldW * 0.5f) return false;
    energy_[ti] -= s.cost;
    Unit u;
    u.type = t;
    u.team = Team::Player;
    u.x = x;
    u.y = y;
    u.hp = s.maxHp;
    units_.push_back(u);
    ++deployed_[ti];
    bursts_.push_back({x, y, 0, 0.4f, 30, Team::Player});
    return true;
}

bool Game::dischargePlayer() {
    if (!dischargeReady_) return false;
    dischargeReady_ = false;
    dischargeCd_ = 25.0f;
    cores_[1].hp = std::max(0.0f, cores_[1].hp - 120.0f);
    bursts_.push_back({kWorldW * 0.5f, kWorldH * 0.5f, 0, 0.9f, 320, Team::Player});
    return true;
}

void Game::spawnShot(const Unit& from, const Unit& to) {
    shots_.push_back({from.x, from.y, to.x, to.y, 0.12f, from.team});
}

void Game::kill(int idx) {
    Unit& u = units_[idx];
    if (!u.alive) return;
    u.alive = false;
    ++lost_[teamIdx(u.team)];
    bursts_.push_back({u.x, u.y, 0, 0.6f, 40, u.team});
}

int Game::nearestEnemy(const Unit& u, float radius) const {
    int best = -1;
    float bestD = radius;
    for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
        const Unit& o = units_[i];
        if (!o.alive || o.team == u.team) continue;
        float d = dist(u.x, u.y, o.x, o.y);
        if (d <= bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

int Game::nearestZone(const Unit& u) const {
    int best = -1;
    float bestD = 1e9f;
    for (int i = 0; i < static_cast<int>(zones_.size()); ++i) {
        // Prioriza zonas no controladas por el propio equipo.
        bool own = (u.team == Team::Player) ? zones_[i].control > 0.5f : zones_[i].control < -0.5f;
        if (own) continue;
        float d = dist(u.x, u.y, zones_[i].x, zones_[i].y);
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    return best;
}

void Game::stepUnits(float dt) {
    for (int i = 0; i < static_cast<int>(units_.size()); ++i) {
        Unit& u = units_[i];
        if (!u.alive) continue;
        const UnitStats& s = statsFor(u.type);
        u.flash = std::max(0.0f, u.flash - dt * 4.0f);
        u.attackTimer = std::max(0.0f, u.attackTimer - dt);

        // Objetivo: enemigo más cercano dentro de su detección; si no, zona o núcleo.
        int enemy = nearestEnemy(u, 260.0f);
        Core& enemyCore = cores_[teamIdx(other(u.team))];
        float tx = enemyCore.x, ty = enemyCore.y;
        float tDist = dist(u.x, u.y, tx, ty);

        if (enemy >= 0) {
            tx = units_[enemy].x;
            ty = units_[enemy].y;
            u.target = enemy;
        } else {
            int z = nearestZone(u);
            if (z >= 0) {
                tx = zones_[z].x;
                ty = zones_[z].y;
            }
            u.target = -1;
        }

        float d = dist(u.x, u.y, tx, ty);
        bool inRange = (enemy >= 0 && d <= s.range) ||
                       (enemy < 0 && tDist <= s.range + 40.0f);

        // Movimiento: se detiene al alcance, esquiva cuando hay compañeros muy cerca.
        if (!inRange && d > 1.0f) {
            float nx = (tx - u.x) / d;
            float ny = (ty - u.y) / d;
            // Separación simple con aliados cercanos.
            float sx = 0, sy = 0;
            for (const auto& o : units_) {
                if (!o.alive || o.team != u.team || &o == &u) continue;
                float od = dist(u.x, u.y, o.x, o.y);
                if (od > 0.1f && od < 28.0f) {
                    sx += (u.x - o.x) / od;
                    sy += (u.y - o.y) / od;
                }
            }
            float mx = nx + sx * 0.6f, my = ny + sy * 0.6f;
            float ml = std::sqrt(mx * mx + my * my);
            if (ml > 0.0001f) {
                u.x += mx / ml * s.speed * dt;
                u.y += my / ml * s.speed * dt;
            }
        }
        u.x = std::clamp(u.x, 12.0f, kWorldW - 12.0f);
        u.y = std::clamp(u.y, 12.0f, kWorldH - 12.0f);

        // Ataque.
        if (enemy >= 0 && inRange && u.attackTimer <= 0.0f) {
            Unit& t = units_[enemy];
            t.hp -= s.damage;
            t.flash = 1.0f;
            u.attackTimer = s.cooldown;
            spawnShot(u, t);
            if (t.hp <= 0) kill(enemy);
        } else if (enemy < 0 && inRange && u.attackTimer <= 0.0f) {
            // Ataque a núcleo enemigo.
            Core& c = enemyCore;
            c.hp = std::max(0.0f, c.hp - s.damage);
            u.attackTimer = s.cooldown;
            shots_.push_back({u.x, u.y, c.x, c.y, 0.12f, u.team});
        }
    }

    // Eliminar muertos.
    units_.erase(std::remove_if(units_.begin(), units_.end(),
                                [](const Unit& u) { return !u.alive; }),
                 units_.end());
}

void Game::stepZones(float dt) {
    for (auto& z : zones_) {
        int p = 0, e = 0;
        for (const auto& u : units_) {
            if (!u.alive) continue;
            if (dist(u.x, u.y, z.x, z.y) <= z.radius) {
                if (u.team == Team::Player) ++p;
                else ++e;
            }
        }
        float rate = 0.5f;  // captura por segundo
        if (p > e) z.control = std::min(1.0f, z.control + rate * dt);
        else if (e > p) z.control = std::max(-1.0f, z.control - rate * dt);
    }
}

void Game::stepEnergy(float dt) {
    int pi = teamIdx(Team::Player), ei = teamIdx(Team::Enemy);
    float bonusP = 1.0f + 0.25f * std::max(0, zonesOwned(Team::Player) - 0);
    float bonusE = 1.0f + 0.25f * std::max(0, zonesOwned(Team::Enemy) - 0);
    energy_[pi] = std::min(kEnergyMax, energy_[pi] + kEnergyRegen * bonusP * dt);
    energy_[ei] = std::min(kEnergyMax, energy_[ei] + kEnergyRegen * bonusE * dt);

    // Efecto al alcanzar energía máxima.
    if (energy_[pi] >= kEnergyMax) {
        energyFullTimer_ += dt;
        if (energyFullTimer_ >= kEnergyFullPulseDelay) {
            energyFullTimer_ = 0;
            bursts_.push_back({cores_[0].x, cores_[0].y, 0, 0.5f, 60, Team::Player});
        }
    } else {
        energyFullTimer_ = 0;
    }

    // Descarga: requiere controlar dos zonas.
    dischargeCd_ = std::max(0.0f, dischargeCd_ - dt);
    dischargeReady_ = zonesOwned(Team::Player) >= 2 && dischargeCd_ <= 0.0f;
}

void Game::stepEnemyAI(float dt) {
    // Dificultad afecta la calidad de decisiones: frecuencia de reflexión, precisión y previsión.
    float thinkInterval = difficulty_ == Difficulty::Easy ? 3.0f
                        : difficulty_ == Difficulty::Normal ? 1.6f : 0.8f;
    int ei = teamIdx(Team::Enemy);
    aiThink_[ei] -= dt;
    if (aiThink_[ei] > 0) return;
    aiThink_[ei] = thinkInterval;

    // Evaluar la situación.
    int myZ = zonesOwned(Team::Enemy);
    int enemyZ = zonesOwned(Team::Player);
    int myArmy = 0, playerArmy = 0;
    float myPower = 0, playerPower = 0;
    for (const auto& u : units_) {
        if (!u.alive) continue;
        float pw = statsFor(u.type).damage * (u.hp / statsFor(u.type).maxHp);
        if (u.team == Team::Enemy) { ++myArmy; myPower += pw; }
        else { ++playerArmy; playerPower += pw; }
    }

    // Decidir qué desplegar según la situación y la dificultad.
    UnitType choice = UnitType::Assault;
    if (difficulty_ == Difficulty::Easy) {
        // Fácil: despliegue casi aleatorio, a veces desperdicia energía.
        choice = static_cast<UnitType>((int)(elapsed_) % 4);
    } else {
        if (playerArmy > myArmy + 2) choice = UnitType::Heavy;      // defender con peso
        else if (myZ < 2 && enemyZ > 0) choice = UnitType::Scout;   // recuperar zonas
        else if (playerPower > myPower) choice = UnitType::Stealth; // golpear desde flanco
        else choice = UnitType::Assault;
    }

    const UnitStats& s = statsFor(choice);
    float ex = kWorldW * 0.75f;
    float ey = kWorldH * (0.2f + 0.6f * (float)((int)elapsed_ % 3) / 2.0f);
    bool reserve = difficulty_ != Difficulty::Easy && energy_[ei] < s.cost + 10.0f && playerArmy > myArmy;
    if (!reserve && energy_[ei] >= s.cost) {
        Unit u;
        u.type = choice;
        u.team = Team::Enemy;
        u.x = ex;
        u.y = ey;
        u.hp = s.maxHp;
        units_.push_back(u);
        energy_[ei] -= s.cost;
        ++deployed_[ei];
        bursts_.push_back({ex, ey, 0, 0.4f, 30, Team::Enemy});
    }

    // Descarga de la IA en Normal/Difícil si controla dos zonas.
    if (difficulty_ != Difficulty::Easy && enemyZ == 0 && myZ >= 2 && energy_[ei] >= 60.0f) {
        cores_[0].hp = std::max(0.0f, cores_[0].hp - 80.0f);
        energy_[ei] -= 60.0f;
        bursts_.push_back({kWorldW * 0.5f, kWorldH * 0.5f, 0, 0.9f, 320, Team::Enemy});
    }
}

void Game::stepTimers(float dt) {
    for (auto& s : shots_) s.life -= dt;
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(),
                                [](const Shot& s) { return s.life <= 0; }),
                 shots_.end());
    for (auto& b : bursts_) b.t += dt;
    bursts_.erase(std::remove_if(bursts_.begin(), bursts_.end(),
                                 [](const Burst& b) { return b.t >= b.maxT; }),
                  bursts_.end());
}

int Game::checkVictory() const {
    if (cores_[1].hp <= 0) return 1;
    if (cores_[0].hp <= 0) return -1;
    if (timeLeft_ <= 0) {
        int p = zonesOwned(Team::Player), e = zonesOwned(Team::Enemy);
        if (p > e) return 1;
        if (e > p) return -1;
        return cores_[1].hp <= cores_[0].hp ? 1 : -1;
    }
    return 0;
}

int Game::update(float dt, const Input& in) {
    if (finished_) return checkVictory();
    if (dt > 0.1f) dt = 0.1f;  // evita saltos grandes al volver de pestañas
    elapsed_ += dt;
    timeLeft_ -= dt;

    if (in.clickDeploy && in.deployType >= 0) {
        deployPlayer(static_cast<UnitType>(in.deployType), in.mx, in.my);
    }
    if (in.clickDischarge) dischargePlayer();

    stepEnergy(dt);
    stepEnemyAI(dt);
    stepUnits(dt);
    stepZones(dt);
    stepTimers(dt);

    int result = checkVictory();
    if (result != 0) finished_ = true;
    return result;
}

}  // namespace nf
