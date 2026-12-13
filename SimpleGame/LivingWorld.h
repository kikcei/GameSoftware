#pragma once

#include "LevelOneCombat.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// Persistent ecology and two bounded, active-region patrols. No quest completion gate.
class LivingWorld
{
public:

    using Key = std::pair<std::int64_t, std::int64_t>;

    struct Raid
    {
        bool active = false;
        Key region{0, 0};
        double due = 0, until = 0, x = 0, y = 0, nextStorm = 0;
        float fraction = 1, toughness = 1, strength = 1;
        unsigned cycle = 0;
    };

    struct Hunter
    {
        unsigned kills = 0, weapon = 0;

        unsigned Level() const
        {
            return 1 + static_cast<unsigned>(std::sqrt(kills * 2.0));
        }

        float Damage() const
        {
            return 12.f + 2.f * Level() + 5.f * weapon;
        }

        float MaxHealth() const
        {
            return 100.f + 6.f * Level() + 8.f * weapon;
        }

        const char* WeaponName() const
        {
            return weapon == 0   ? "훈련검"
                   : weapon < 5  ? "철제 장검"
                   : weapon < 12 ? "각인검"
                                 : "수호 룬검";
        }
    };

    struct Patrol
    {
        bool active = false, returning = false;
        unsigned village = 0;
        double x = 0, y = 0, homeX = 0, homeY = 0, nextX = 0, nextY = 0;
        float health = 0, cooldown = 0, pathTimer = 0, recovery = 0;
    };

    std::array<unsigned, 3> deaths{{0, 0, 0}};
    std::array<Hunter, 7> hunters;
    std::array<Patrol, 2> patrols;
    Raid champion, calamity;
    int preferredVillage = -1, reservedVillage = -1; // Transient service directives.

    void AssignPatrols(int preferred, int reserved)
    {
        if (preferredVillage != preferred && preferred >= 0 &&
            std::none_of(patrols.begin(), patrols.end(),
                         [preferred](const Patrol& p)
                         {
                             return p.active && static_cast<int>(p.village) == preferred;
                         }))
        {
            patrols = {};
        }
        for (auto& patrol : patrols)
        {
            if (patrol.active && static_cast<int>(patrol.village) == reserved)
            {
                patrol = {};
            }
        }
        preferredVillage = preferred;
        reservedVillage = reserved;
    }

    std::vector<unsigned> TakeJointHunts()
    {
        std::vector<unsigned> result;
        result.swap(jointHunts);
        return result;
    }

    unsigned Generation() const
    {
        const double total = static_cast<double>(deaths[0]) + deaths[1] + deaths[2];
        return 1 + static_cast<unsigned>(std::log2(1 + total / 8));
    }

    float Pressure() const
    {
        return static_cast<float>(
            std::log2(1 + (static_cast<double>(deaths[0]) + deaths[1] + deaths[2]) / 8));
    }

    float Toughness() const
    {
        return (std::max)(1.5f, peakPower / 12.f) * (1 + .16f * Pressure());
    }

    float Strength() const
    {
        return (std::max)(1.f, (std::min)(12.f, peakHealth / 180.f)) * (1 + .09f * Pressure());
    }

    bool PatrolsIn(const Key& region) const
    {
        return patrolBound && patrolRegion == region;
    }

    void RecordHunterKill(unsigned village)
    {
        if (village >= hunters.size())
        {
            return;
        }
        auto& hunter = hunters[village];
        const auto level = hunter.Level(), weapon = hunter.weapon;
        hunter.kills = (std::min)(1000000000u, hunter.kills + 1);
        hunter.weapon = (std::min)(20u, hunter.kills / 4);
        if ((weapon != hunter.weapon || level != hunter.Level()) && notice.empty())
        {
            notice = "순찰대 " + std::to_string(village + 1) + " 성장 · Lv." +
                     std::to_string(hunter.Level()) + " / " + hunter.WeaponName() + " +" +
                     std::to_string(hunter.weapon);
        }
    }

    void Capture(LevelOneCombat& combat, const Key& region, double now, double playerX,
                 double playerY)
    {
        for (const auto& defeat : combat.TakeEcologyDefeats())
        {
            if (defeat.regular && defeat.playerCredit && PatrolsIn(region))
            {
                for (const auto& patrol : patrols)
                {
                    if (patrol.active && patrol.health > 0 && !patrol.returning &&
                        std::hypot(patrol.x - defeat.x, patrol.y - defeat.y) <= 12 &&
                        std::hypot(patrol.x - playerX, patrol.y - playerY) <= 12 &&
                        jointHunts.size() < 64)
                    {
                        jointHunts.push_back(patrol.village);
                    }
                }
            }
            auto& count = deaths[defeat.species % 3];
            count = (std::min)(1000000000u, count + 1);
            if (defeat.hunter >= 0 && defeat.hunter < 7)
            {
                RecordHunterKill(static_cast<unsigned>(defeat.hunter));
            }
            if (defeat.worldBoss)
            {
                Finish(defeat.worldBoss == 2 ? calamity : champion, now, defeat.worldBoss == 2);
                notice = defeat.worldBoss == 2
                             ? "재앙의 마왕을 격퇴했습니다. 세계에 숨 돌릴 시간이 찾아옵니다."
                             : "배회 지배자를 토벌했습니다. 다음 침공까지 정찰이 이어집니다.";
            }
        }
        if (combat.StageTwo())
        {
            return;
        }
        for (const auto& enemy : combat.enemies)
        {
            if (!enemy.worldBoss || enemy.health <= 0)
            {
                continue;
            }
            auto& raid = enemy.worldBoss == 2 ? calamity : champion;
            if (raid.active && raid.region == region)
            {
                raid.x = enemy.x;
                raid.y = enemy.y;
                raid.fraction = enemy.health / enemy.maxHealth;
            }
        }
    }

    void Prepare(LevelOneCombat& combat, const LevelOneMap& map, const Key& region, double now,
                 double playerX, double playerY)
    {
        if (!initialized)
        {
            initialized = true;
            champion.due = now + 180;
            calamity.due = now + 1800;
        }
        Capture(combat, region, now, playerX, playerY);
        peakPower = (std::max)(peakPower, combat.Damage() * .7f / combat.FireCooldown());
        peakHealth = (std::max)(peakHealth, combat.MaxHealth());
        for (const auto& hunter : hunters)
        {
            peakPower = (std::max)(peakPower, hunter.Damage());
            peakHealth = (std::max)(peakHealth, hunter.MaxHealth());
        }
        combat.ConfigureEcology(Toughness(), Strength());
        for (int kind = 1; kind <= 2; ++kind)
        {
            auto& raid = kind == 2 ? calamity : champion;
            if (raid.active && now >= raid.until)
            {
                combat.WithdrawWorldBoss(kind);
                Finish(raid, now, kind == 2);
                notice = kind == 2 ? "마왕의 재앙이 물러갔습니다. 다음 침공에 대비하세요."
                                   : "배회 지배자가 물러갔습니다. 야생은 계속 변합니다.";
            }
            if (combat.StageTwo() || !combat.initialized)
            {
                continue;
            }
            if (!raid.active && now >= raid.due && now >= spawnRetry[kind - 1])
            {
                spawnRetry[kind - 1] = now + 2;
                double x = 0, y = 0;
                if (!FindSpawn(map, playerX, playerY,
                               combat.seed + raid.cycle * 31u + kind * 113u +
                                   static_cast<unsigned>(std::fmod(now, 1000000.0)),
                               12, x, y))
                {
                    continue;
                }
                const float health =
                    kind == 2 ? (std::max)(Toughness() * 80.f, peakPower / .7f * 900 / 360)
                              : Toughness() * (1.5f + .1f * (std::min)(20u, raid.cycle));
                const float damage = Strength() * (kind == 2 ? 3.f : 1.4f);
                if (!combat.SpawnWorldBoss(kind, x, y, 1, health, damage, map))
                {
                    continue;
                }
                raid.active = true;
                raid.region = region;
                raid.x = x;
                raid.y = y;
                raid.fraction = 1;
                raid.toughness = health;
                raid.strength = damage;
                raid.until = now + (kind == 2 ? 600 : 300);
                raid.nextStorm = now + 8;
                notice = kind == 2 ? "재앙의 마왕 출현! 순찰대 철수 · 마을과 거점으로 피신하세요."
                                   : "배회 지배자 출현! 의뢰와 관계없이 새로운 토벌이 시작됩니다.";
            }
            if (raid.active && raid.region == region)
            {
                combat.SpawnWorldBoss(kind, raid.x, raid.y, raid.fraction, raid.toughness,
                                      raid.strength, map, true);
            }
        }
        if (!patrolBound || patrolRegion != region || combat.StageTwo())
        {
            patrols = {};
            patrolRegion = region;
            patrolBound = !combat.StageTwo();
        }
    }

    void UpdatePatrols(float dt, LevelOneCombat& combat, const LevelOneMap& map, const Key& region,
                       double now, double playerX, double playerY)
    {
        if (dt <= 0)
        {
            return;
        }
        if (combat.StageTwo() || combat.PlayerDead() || !map.CombatArea(playerX, playerY))
        {
            patrols = {};
            return;
        }
        dt = (std::max)(0.f, (std::min)(.05f, dt));
        const bool evacuation = calamity.active && calamity.region == region;
        if (evacuation && now >= calamity.nextStorm)
        {
            // One warned wave, never a backlog after pause or a long absence.
            calamity.nextStorm = now + 8;
            for (int i = -1; i <= 1; ++i)
            {
                combat.CalamityHazard(playerX + i * 3.2, playerY + i * 1.6,
                                      combat.MaxHealth() * .28f, map);
            }
        }
        for (unsigned i = 0; i < patrols.size(); ++i)
        {
            auto& patrol = patrols[i];
            if (!patrol.active)
            {
                patrol.recovery = (std::max)(0.f, patrol.recovery - dt);
                if (patrol.recovery > 0)
                {
                    continue;
                }
                patrol.recovery = 2;
                double x = 0, y = 0;
                if (!FindSpawn(map, playerX, playerY, combat.seed + i * 97u, 3, x, y, true))
                {
                    continue;
                }
                patrol = {};
                patrol.active = true;
                patrol.village =
                    static_cast<unsigned>((static_cast<std::uint64_t>(region.first) ^
                                           static_cast<std::uint64_t>(region.second) * 37u) %
                                              7 +
                                          i) %
                    7;
                if (preferredVillage >= 0)
                {
                    patrol.village = (static_cast<unsigned>(preferredVillage) + i) % 7;
                }
                while (static_cast<int>(patrol.village) == reservedVillage ||
                       (i > 0 && patrols[0].active && patrol.village == patrols[0].village))
                {
                    patrol.village = (patrol.village + 1) % 7;
                }
                patrol.x = patrol.homeX = patrol.nextX = x;
                patrol.y = patrol.homeY = patrol.nextY = y;
                patrol.health = hunters[patrol.village].MaxHealth();
            }
            const auto& hunter = hunters[patrol.village];
            patrol.cooldown = (std::max)(0.f, patrol.cooldown - dt);
            patrol.pathTimer -= dt;
            patrol.recovery = (std::max)(0.f, patrol.recovery - dt);
            if (patrol.health <= 0)
            {
                if (patrol.recovery <= 0)
                {
                    // The same patrol returns from field treatment; no inheritance NPC is created.
                    patrol.x = patrol.homeX;
                    patrol.y = patrol.homeY;
                    patrol.health = hunter.MaxHealth();
                }
                continue;
            }
            patrol.returning = evacuation || patrol.health < hunter.MaxHealth() * .3f ||
                               (patrol.returning && patrol.health < hunter.MaxHealth());
            double targetX = patrol.homeX, targetY = patrol.homeY;
            unsigned targetId = 0;
            double best = 18 * 18;
            if (!patrol.returning)
            {
                for (const auto& enemy : combat.enemies)
                {
                    const double dx = enemy.x - patrol.x, dy = enemy.y - patrol.y;
                    const double distance = dx * dx + dy * dy;
                    if (!enemy.boss && enemy.health > 0 && distance < best)
                    {
                        best = distance;
                        targetId = enemy.id;
                        targetX = enemy.x;
                        targetY = enemy.y;
                    }
                }
            }
            if (patrol.returning && std::hypot(patrol.x - targetX, patrol.y - targetY) < .6)
            {
                patrol.health = (std::min)(hunter.MaxHealth(), patrol.health + 18 * dt);
                continue;
            }
            if (targetId && std::hypot(patrol.x - targetX, patrol.y - targetY) < 1.5 &&
                Sight(map, patrol.x, patrol.y, targetX, targetY))
            {
                if (patrol.cooldown <= 0)
                {
                    patrol.health = (std::max)(
                        0.f, patrol.health - combat.NpcStrike(targetId, patrol.village,
                                                              hunter.Damage(), patrol.x, patrol.y));
                    patrol.cooldown = 1.2f;
                    if (patrol.health <= 0)
                    {
                        patrol.recovery = 45;
                    }
                    Capture(combat, region, now, playerX, playerY);
                }
                continue;
            }
            if (patrol.pathTimer <= 0)
            {
                NextStep(patrol, targetX, targetY, map);
                patrol.pathTimer = .75f + i * .1f;
            }
            const double dx = patrol.nextX - patrol.x, dy = patrol.nextY - patrol.y;
            const double distance = std::hypot(dx, dy);
            if (distance > .01)
            {
                const double step = (std::min)(distance, dt * (patrol.returning ? 3.0 : 2.2));
                const double x = patrol.x + dx / distance * step,
                             y = patrol.y + dy / distance * step;
                if (Ground(map, x, y))
                {
                    patrol.x = x;
                    patrol.y = y;
                }
                else
                {
                    patrol.pathTimer = 0;
                }
            }
        }
    }

    std::string TakeNotice()
    {
        std::string result;
        result.swap(notice);
        return result;
    }

    void Write(std::ostream& out) const
    {
        out << "LIVING_WORLD_V1 " << initialized << ' ' << peakPower << ' ' << peakHealth;
        for (const auto count : deaths)
        {
            out << ' ' << count;
        }
        out << '\n';
        for (const auto& raid : {champion, calamity})
        {
            out << raid.active << ' ' << raid.region.first << ' ' << raid.region.second << ' '
                << raid.due << ' ' << raid.until << ' ' << raid.x << ' ' << raid.y << ' '
                << raid.fraction << ' ' << raid.toughness << ' ' << raid.strength << ' '
                << raid.cycle << ' ' << raid.nextStorm << '\n';
        }
        for (const auto& hunter : hunters)
        {
            out << hunter.kills << ' ' << hunter.weapon << '\n';
        }
    }

    bool Read(std::istream& in)
    {
        LivingWorld loaded;
        std::string marker;
        if (!(in >> marker >> loaded.initialized >> loaded.peakPower >> loaded.peakHealth) ||
            marker != "LIVING_WORLD_V1" || !Range(loaded.peakPower, 18, 1000000) ||
            !Range(loaded.peakHealth, 100, 1000000))
        {
            return false;
        }
        for (auto& count : loaded.deaths)
        {
            if (!(in >> count) || count > 1000000000u)
            {
                return false;
            }
        }
        for (auto* raid : {&loaded.champion, &loaded.calamity})
        {
            if (!(in >> raid->active >> raid->region.first >> raid->region.second >> raid->due >>
                  raid->until >> raid->x >> raid->y >> raid->fraction >> raid->toughness >>
                  raid->strength >> raid->cycle >> raid->nextStorm) ||
                raid->region.first < -200000000000LL || raid->region.first > 200000000000LL ||
                raid->region.second < -200000000000LL || raid->region.second > 200000000000LL ||
                !Range(raid->due, 0, 1e12 + 100000) || !Range(raid->until, 0, 1e12 + 100000) ||
                !Range(raid->nextStorm, 0, 1e12 + 100000) || !Range(raid->x, -.49, 79.49) ||
                !Range(raid->y, -.49, 79.49) || !Range(raid->fraction, .000001, 1) ||
                !Range(raid->toughness, 1, 1e9) || !Range(raid->strength, 1, 1e6) ||
                raid->cycle > 1000000000u ||
                (raid->active && (!loaded.initialized || raid->until <= raid->due)))
            {
                return false;
            }
        }
        for (auto& hunter : loaded.hunters)
        {
            if (!(in >> hunter.kills >> hunter.weapon) || hunter.kills > 1000000000u ||
                hunter.weapon != (std::min)(20u, hunter.kills / 4))
            {
                return false;
            }
        }
        *this = std::move(loaded);
        return true;
    }

private:

    bool initialized = false, patrolBound = false;
    Key patrolRegion{0, 0};
    float peakPower = 18, peakHealth = 100;
    std::array<double, 2> spawnRetry{{0, 0}};
    std::string notice;
    std::vector<unsigned> jointHunts;

    static bool Range(double value, double low, double high)
    {
        return std::isfinite(value) && value >= low && value <= high;
    }

    static void Finish(Raid& raid, double now, bool demon)
    {
        raid.active = false;
        raid.cycle = (std::min)(1000000000u, raid.cycle + 1);
        raid.due = now + (demon ? 2700 + raid.cycle % 4 * 300 : 360 + raid.cycle % 3 * 60);
        raid.fraction = 1;
    }

    static bool Ground(const LevelOneMap& map, double x, double y)
    {
        return map.CombatArea(x, y, .25) && map.IsWalkable(x, y, .25) &&
               LevelOneMap::BossArenaAt(x, y, .25) < 0;
    }

    static bool Sight(const LevelOneMap& map, double x, double y, double tx, double ty)
    {
        const int steps =
            (std::max)(1, static_cast<int>(std::ceil(std::hypot(tx - x, ty - y) / .15)));
        for (int i = 1; i <= steps; ++i)
        {
            const double fraction = static_cast<double>(i) / steps;
            if (!Ground(map, x + (tx - x) * fraction, y + (ty - y) * fraction))
            {
                return false;
            }
        }
        return true;
    }

    static bool FindSpawn(const LevelOneMap& map, double px, double py, unsigned salt,
                          double minimum, double& x, double& y, bool nearby = false)
    {
        for (unsigned i = 0; i < 256; ++i)
        {
            salt = salt * 1664525u + 1013904223u;
            x = nearby ? std::floor(px) + static_cast<int>((salt >> 16) % 17) - 8
                       : 3 + (salt >> 16) % 74;
            salt = salt * 1664525u + 1013904223u;
            y = nearby ? std::floor(py) + static_cast<int>((salt >> 16) % 17) - 8
                       : 3 + (salt >> 16) % 74;
            if (Ground(map, x, y) && std::hypot(x - px, y - py) >= minimum)
            {
                return true;
            }
        }
        return false;
    }

    static void NextStep(Patrol& patrol, double x, double y, const LevelOneMap& map)
    {
        constexpr int size = LevelOneMap::Size;
        std::array<int, size * size> first;
        std::array<int, size * size> queue;
        first.fill(-1);
        const int sx = static_cast<int>(std::floor(patrol.x + .5)),
                  sy = static_cast<int>(std::floor(patrol.y + .5));
        const int tx = static_cast<int>(std::floor(x + .5)),
                  ty = static_cast<int>(std::floor(y + .5));
        patrol.nextX = patrol.x;
        patrol.nextY = patrol.y;
        if (sx < 0 || sy < 0 || sx >= size || sy >= size || tx < 0 || ty < 0 || tx >= size ||
            ty >= size)
        {
            return;
        }
        const int start = sy * size + sx, goal = ty * size + tx;
        int begin = 0, end = 0;
        queue[end++] = start;
        first[start] = start;
        const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
        while (begin < end)
        {
            const int current = queue[begin++];
            if (current == goal)
            {
                patrol.nextX = first[current] % size;
                patrol.nextY = first[current] / size;
                return;
            }
            for (int d = 0; d < 4; ++d)
            {
                const int nx = current % size + dx[d], ny = current / size + dy[d];
                if (nx < 0 || ny < 0 || nx >= size || ny >= size)
                {
                    continue;
                }
                const int index = ny * size + nx;
                if (first[index] < 0 && Ground(map, nx, ny))
                {
                    first[index] = current == start ? index : first[current];
                    queue[end++] = index;
                }
            }
        }
    }
};
