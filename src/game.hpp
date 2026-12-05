// NEON FRONTIER - núcleo de simulación (sin dependencias de SDL).
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace nf {

enum class Team : uint8_t { Player = 0, Enemy = 1 };
enum class Difficulty : uint8_t { Easy, Normal, Hard };

enum class UnitType : uint8_t { Scout, Assault, Heavy, Stealth, Count };

struct UnitStats {
    const char* name;
    float maxHp;
    float damage;
    float speed;      // píxeles por segundo
    float range;      // píxeles
    float cooldown;   // segundos entre disparos
    float cost;       // energía
    float radius;
};

const UnitStats& statsFor(UnitType t);

struct Unit {
    UnitType type{};
    Team team{};
    float x = 0, y = 0;
    float hp = 0;
    float attackTimer = 0;
    int target = -1;       // índice de unidad objetivo
    int targetZone = -1;   // zona hacia la que patrulla
    bool alive = true;
    float flash = 0;       // efecto de impacto
};

struct Shot {
    float x0, y0, x1, y1;
    float life;
    Team team;
};

struct Burst {          // explosión visual
    float x, y, t, maxT, radius;
    Team team;
};

struct Zone {
    float x, y, radius;
    float control = 0;   // -1 = enemigo, 0 = neutral, 1 = jugador
};

struct Core {
    float x, y;
    float hp = 1000.0f;
    float maxHp = 1000.0f;
};

struct Input {
    float mx = 0, my = 0;     // posición del cursor en mundo
    bool clickDeploy = false;   // despliegue en la posición del cursor
    bool clickDischarge = false;
    int deployType = -1;
};

class Game {
public:
    static constexpr float kWorldW = 1280.0f;
    static constexpr float kWorldH = 720.0f;
    static constexpr float kEnergyMax = 100.0f;
    static constexpr float kEnergyRegen = 6.0f;    // por segundo
    static constexpr float kEnergyFullPulseDelay = 2.0f;

    void reset(Difficulty d, float seconds = 180.0f);
    // Avanza la simulación. Devuelve el estado de victoria: 0 en curso, 1 gana el jugador, -1 gana el enemigo.
    int update(float dt, const Input& in);

    // Acciones del jugador
    bool deployPlayer(UnitType t, float x, float y);
    bool dischargePlayer();   // descarga energética si controla dos zonas

    // Consultas para la interfaz
    const std::vector<Unit>& units() const { return units_; }
    const std::vector<Zone>& zones() const { return zones_; }
    const std::vector<Shot>& shots() const { return shots_; }
    const std::vector<Burst>& bursts() const { return bursts_; }
    const Core& playerCore() const { return cores_[0]; }
    const Core& enemyCore() const { return cores_[1]; }
    float energy(Team t) const { return energy_[static_cast<int>(t)]; }
    float timeLeft() const { return timeLeft_; }
    float elapsed() const { return elapsed_; }
    int zonesOwned(Team t) const;
    int unitsDeployed(Team t) const { return deployed_[static_cast<int>(t)]; }
    int unitsLost(Team t) const { return lost_[static_cast<int>(t)]; }
    bool dischargeReady() const { return dischargeReady_; }
    float dischargeCooldown() const { return dischargeCd_; }
    Difficulty difficulty() const { return difficulty_; }

private:
    void stepUnits(float dt);
    void stepZones(float dt);
    void stepEnergy(float dt);
    void stepEnemyAI(float dt);
    void stepTimers(float dt);
    void spawnShot(const Unit& from, const Unit& to);
    void kill(int idx);
    int nearestEnemy(const Unit& u, float radius) const;
    int nearestZone(const Unit& u) const;
    int checkVictory() const;

    std::vector<Unit> units_;
    std::vector<Zone> zones_;
    std::vector<Shot> shots_;
    std::vector<Burst> bursts_;
    std::array<Core, 2> cores_{Core{160, 360}, Core{1120, 360}};
    std::array<float, 2> energy_{40.0f, 40.0f};
    std::array<int, 2> deployed_{0, 0};
    std::array<int, 2> lost_{0, 0};
    std::array<float, 2> aiThink_{0, 0};
    Difficulty difficulty_ = Difficulty::Normal;
    float timeLeft_ = 180.0f;
    float elapsed_ = 0.0f;
    float energyFullTimer_ = 0.0f;
    float dischargeCd_ = 0.0f;
    bool dischargeReady_ = false;
    bool finished_ = false;
};

}  // namespace nf
