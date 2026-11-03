#pragma once

#include "LevelOneMap.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <istream>
#include <limits>
#include <ostream>
#include <set>
#include <string>
#include <vector>

// Tile-space simulation. Rendering stays in Prototype so combat can be tuned independently.
class LevelOneCombat
{

public:

    enum class Lesson
    {
        AutoAim,
        Soulstone,
        LevelUp,
        WeaponUpgrade,
        Healing,
        Boss,
        Count
    };

    bool HasLearned(Lesson lesson) const
    {
        return (m_LearnedLessons & (1u << static_cast<unsigned>(lesson))) != 0;
    }

    unsigned LearnedLessons() const
    {
        return m_LearnedLessons;
    }

    static const char* LessonTitle(Lesson lesson)
    {
        switch (lesson)
        {
        case Lesson::AutoAim:
            return "사거리 안에서 자동 공격";
        case Lesson::Soulstone:
            return "파란 영혼석 획득";
        case Lesson::LevelUp:
            return "캐릭터 레벨 2 달성";
        case Lesson::WeaponUpgrade:
            return "금빛 무기 조각 획득";
        case Lesson::Healing:
            return "붉은 물약으로 회복 (선택)";
        case Lesson::Boss:
            return "파수꾼 처치";
        default:
            return "";
        }
    }

    const char* FarmingObjective() const
    {
        if (bossDefeated)
        {
            return "레벨 완료! 파밍과 탐험을 이어가세요.";
        }
        if (!HasLearned(Lesson::AutoAim))
        {
            return "적에게 접근하면 자동으로 공격합니다.";
        }
        if (!HasLearned(Lesson::Soulstone))
        {
            return "파란 영혼석으로 경험치를 모으세요.";
        }
        if (!HasLearned(Lesson::LevelUp))
        {
            return "영혼석을 모아 레벨 2에 도달하세요.";
        }
        if (!HasLearned(Lesson::WeaponUpgrade))
        {
            return "4마리 처치마다 무기 조각이 나옵니다.";
        }
        if (!HasLearned(Lesson::Healing) && health < MaxHealth())
        {
            return "3마리 처치마다 회복 물약이 나옵니다.";
        }
        return bossAwakened ? "붉은 보스 표식을 찾아 공격을 피하세요."
                            : "적 12마리를 처치해 보스를 깨우세요.";
    }

    enum class DropKind
    {
        Soulstone,
        Health,
        Weapon
    };

    struct Enemy
    {
        unsigned id = 0;
        double x = 0;
        double y = 0;
        float health = 36;
        float maxHealth = 36;
        bool boss = false;
        float attackCooldown = 0;
        float telegraph = 0;
        double aimX = 0;
        double aimY = 0;
    };

    struct Projectile
    {
        std::uint64_t visualId = 0;
        double x = 0;
        double y = 0;
        double vx = 0;
        double vy = 0;
        float remaining = 0;
        float damage = 0;
        bool hostile = false;
    };

    struct Drop
    {
        std::uint64_t visualId = 0;
        double x = 0;
        double y = 0;
        DropKind kind = DropKind::Soulstone;
        float value = 0;
        bool attracted = false;
    };

    unsigned seed;
    bool initialized = false;
    int level = 1;
    int experience = 0;
    int weaponRank = 0;
    int kills = 0;
    float health = 100;
    bool bossAwakened = false;
    bool bossDefeated = false;

    std::vector<Enemy> enemies;
    std::vector<Projectile> projectiles;
    std::vector<Drop> drops;

    LevelOneCombat()
    {
        const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        const std::uint64_t bits = static_cast<std::uint64_t>(ticks);
        seed = static_cast<unsigned>(bits ^ (bits >> 32));
        m_Random = seed;
        m_Distance.fill(-1);
    }

    float MaxHealth() const
    {
        return 100.f + 16.f * (level - 1);
    }

    float Damage() const
    {
        return 18.f + 3.5f * (level - 1) + 5.f * weaponRank;
    }

    float FireCooldown() const
    {
        return (std::max)(0.18f, 0.70f / (1.f + 0.12f * (level - 1)));
    }

    float AttackRange() const
    {
        return (std::min)(11.f, 7.f + 0.2f * (level - 1));
    }

    float MagnetRadius() const
    {
        return (std::min)(6.f, 2.2f + 0.25f * (level - 1));
    }

    int ExperienceNeeded() const
    {
        return 30 + 15 * (level - 1);
    }

    static int BossKillsRequired()
    {
        return 12;
    }

    static bool InSafeCamp(double x, double y)
    {
        return DistanceSquared(x, y, 8, 11) < 25;
    }

    bool PlayerDead() const
    {
        return health <= 0;
    }

    void Respawn()
    {
        health = MaxHealth();
        m_Invulnerability = 3.f;
        m_FireTimer = 0;
        projectiles.clear();
        m_Dirty = true;
    }

    bool TakeDirty()
    {
        const bool result = m_Dirty;
        m_Dirty = false;

        return result;
    }

    void Update(float dt, double playerX, double playerY, const LevelOneMap& map)
    {
        if (!initialized)
        {
            Initialize(map);
        }

        if (!std::isfinite(dt) || dt <= 0 || !std::isfinite(playerX) || !std::isfinite(playerY) ||
            PlayerDead())
        {
            return;
        }

        if (!LevelOneMap::Contains(playerX, playerY))
        {
            // The infinite outer world keeps its own simulation; shots cannot cross its border.
            projectiles.clear();

            return;
        }

        dt = (std::min)(dt, 0.05f);
        m_Invulnerability = (std::max)(0.f, m_Invulnerability - dt);
        m_FireTimer = (std::max)(0.f, m_FireTimer - dt);
        m_PathTimer -= dt;

        const int tileX = static_cast<int>(std::floor(playerX + 0.5));
        const int tileY = static_cast<int>(std::floor(playerY + 0.5));

        if (m_PathTimer <= 0 || tileX != m_TargetX || tileY != m_TargetY)
        {
            BuildDistanceField(tileX, tileY, map);
            m_PathTimer = 0.3f;
        }

        UpdateEnemies(dt, playerX, playerY, map);
        FireAtNearestEnemy(playerX, playerY, map);
        UpdateProjectiles(dt, playerX, playerY, map);
        RemoveDefeatedEnemies();

        if (PlayerDead())
        {
            return;
        }

        UpdateDrops(dt, playerX, playerY);
        m_SpawnTimer -= dt;

        if (m_SpawnTimer <= 0)
        {
            m_SpawnTimer = 25.f;
            const int regularCount = CountRegularEnemies();
            const int amount = (std::min)(4, 28 - regularCount);

            for (int i = 0; i < amount; ++i)
            {
                SpawnRegular(map, playerX, playerY, true);
            }

            m_Dirty = true;
        }
    }

    void Write(std::ostream& out) const
    {
        out << "LEVEL_ONE_V2 " << seed << ' ' << initialized << ' ' << level << ' ' << experience
            << ' ' << weaponRank << ' ' << kills << ' ' << health << ' ' << bossAwakened << ' '
            << bossDefeated << ' ' << m_Random << ' ' << m_NextId << ' ' << m_SpawnTimer << ' '
            << m_LearnedLessons << '\n';
        out << enemies.size() << '\n';

        for (const Enemy& enemy : enemies)
        {
            out << enemy.id << ' ' << enemy.x << ' ' << enemy.y << ' ' << enemy.health << ' '
                << enemy.maxHealth << ' ' << enemy.boss << ' ' << enemy.attackCooldown << ' '
                << enemy.telegraph << ' ' << enemy.aimX << ' ' << enemy.aimY << '\n';
        }

        out << drops.size() << '\n';

        for (const Drop& drop : drops)
        {
            out << drop.x << ' ' << drop.y << ' ' << static_cast<int>(drop.kind) << ' '
                << drop.value << ' ' << drop.attracted << '\n';
        }
    }

    bool Read(std::istream& in)
    {
        LevelOneCombat loaded;
        std::string marker;

        if (!(in >> marker >> loaded.seed >> loaded.initialized >> loaded.level >>
              loaded.experience >> loaded.weaponRank >> loaded.kills >> loaded.health >>
              loaded.bossAwakened >> loaded.bossDefeated >> loaded.m_Random >> loaded.m_NextId >>
              loaded.m_SpawnTimer) ||
            (marker != "LEVEL_ONE_V1" && marker != "LEVEL_ONE_V2") || loaded.level < 1 ||
            loaded.level > 50 || loaded.experience < 0 ||
            loaded.experience >= loaded.ExperienceNeeded() || loaded.weaponRank < 0 ||
            loaded.weaponRank > 20 || loaded.kills < 0 || loaded.kills > 1000000 ||
            !InRange(loaded.health, 0, loaded.MaxHealth()) ||
            !InRange(loaded.m_SpawnTimer, 0, 25) || loaded.m_NextId < 1 ||
            loaded.m_NextId > 1000002 ||
            loaded.bossAwakened != (loaded.kills >= BossKillsRequired()) ||
            (loaded.bossDefeated && !loaded.bossAwakened))
        {
            return false;
        }

        if (marker == "LEVEL_ONE_V2")
        {
            if (!(in >> loaded.m_LearnedLessons) ||
                loaded.m_LearnedLessons >= (1u << static_cast<unsigned>(Lesson::Count)))
            {
                return false;
            }
        }
        else
        {
            // Recover only milestones evidenced by the older save's progress.
            if (loaded.kills > 0)
            {
                loaded.Learn(Lesson::AutoAim);
            }
            if (loaded.level > 1 || loaded.experience > 0)
            {
                loaded.Learn(Lesson::Soulstone);
            }
            if (loaded.level > 1)
            {
                loaded.Learn(Lesson::LevelUp);
            }
            if (loaded.weaponRank > 0)
            {
                loaded.Learn(Lesson::WeaponUpgrade);
            }
            if (loaded.bossDefeated)
            {
                loaded.Learn(Lesson::Boss);
            }
        }

        LevelOneMap map(loaded.seed);
        std::size_t count = 0;

        if (!(in >> count) || count > 29)
        {
            return false;
        }

        std::set<unsigned> ids;
        int bossCount = 0;

        for (std::size_t i = 0; i < count; ++i)
        {
            Enemy enemy;

            if (!(in >> enemy.id >> enemy.x >> enemy.y >> enemy.health >> enemy.maxHealth >>
                  enemy.boss >> enemy.attackCooldown >> enemy.telegraph >> enemy.aimX >>
                  enemy.aimY) ||
                enemy.id == 0 || enemy.id >= loaded.m_NextId || !ids.insert(enemy.id).second ||
                !ValidPosition(enemy.x, enemy.y) || !map.IsWalkable(enemy.x, enemy.y, 0.24) ||
                !InRange(enemy.maxHealth, 1, 360) ||
                !InRange(enemy.health, 0.001, enemy.maxHealth) ||
                !InRange(enemy.attackCooldown, 0, 5) || !InRange(enemy.telegraph, 0, 0.91) ||
                !ValidPosition(enemy.aimX, enemy.aimY) || (enemy.boss && enemy.maxHealth != 360) ||
                (!enemy.boss && (enemy.maxHealth > 52 || enemy.telegraph != 0)))
            {
                return false;
            }

            if (enemy.boss)
            {
                ++bossCount;
            }

            loaded.enemies.push_back(enemy);
        }

        if (bossCount != ((loaded.initialized && !loaded.bossDefeated) ? 1 : 0) ||
            (!loaded.initialized && !loaded.enemies.empty()) || loaded.CountRegularEnemies() > 28 ||
            !(in >> count) || count > 512)
        {
            return false;
        }

        for (std::size_t i = 0; i < count; ++i)
        {
            Drop drop;
            int kind = 0;

            if (!(in >> drop.x >> drop.y >> kind >> drop.value >> drop.attracted) ||
                !ValidPosition(drop.x, drop.y) || kind < 0 || kind > 2 ||
                !InRange(drop.value, 0.001, 1000000))
            {
                return false;
            }

            drop.kind = static_cast<DropKind>(kind);
            loaded.drops.push_back(drop);
        }

        // In-flight attacks are transient. Existing enemies, loot and progress keep their state.
        loaded.m_Invulnerability = 1.f;
        *this = std::move(loaded);

        return true;
    }

private:

    unsigned m_LearnedLessons = 0;

    void Learn(Lesson lesson)
    {
        if (!HasLearned(lesson))
        {
            m_LearnedLessons |= 1u << static_cast<unsigned>(lesson);
            m_Dirty = true;
        }
    }

    std::uint32_t m_Random = 0;
    unsigned m_NextId = 1;
    float m_SpawnTimer = 25;
    float m_FireTimer = 0;
    float m_Invulnerability = 2;
    float m_PathTimer = 0;
    int m_TargetX = -1;
    int m_TargetY = -1;
    bool m_Dirty = false;
    std::array<int, LevelOneMap::Size * LevelOneMap::Size> m_Distance;

    static double DistanceSquared(double x, double y, double otherX, double otherY)
    {
        const double dx = x - otherX;
        const double dy = y - otherY;

        return dx * dx + dy * dy;
    }

    static bool InRange(double value, double low, double high)
    {
        return std::isfinite(value) && value >= low && value <= high;
    }

    static bool ValidPosition(double x, double y)
    {
        return std::isfinite(x) && std::isfinite(y) && LevelOneMap::Contains(x, y);
    }

    unsigned NextRandom()
    {
        m_Random = m_Random * 1664525u + 1013904223u;

        return m_Random;
    }

    bool StraightPath(double x, double y, double targetX, double targetY, const LevelOneMap& map,
                      double radius) const
    {
        const double length = std::sqrt(DistanceSquared(x, y, targetX, targetY));
        const int steps = (std::max)(1, static_cast<int>(std::ceil(length / 0.15)));

        for (int i = 1; i <= steps; ++i)
        {
            const double fraction = static_cast<double>(i) / steps;
            const double pointX = x + (targetX - x) * fraction;
            const double pointY = y + (targetY - y) * fraction;

            if (!LevelOneMap::Contains(pointX, pointY) || !map.IsWalkable(pointX, pointY, radius))
            {
                return false;
            }
        }

        return true;
    }

    void Initialize(const LevelOneMap& map)
    {
        m_Random = seed;
        enemies.clear();
        drops.clear();
        projectiles.clear();
        m_NextId = 1;

        Enemy boss;
        boss.id = m_NextId++;
        boss.x = 52;
        boss.y = 52;
        boss.aimX = 52;
        boss.aimY = 52;
        boss.health = boss.maxHealth = 360;
        boss.boss = true;
        boss.attackCooldown = 2;
        enemies.push_back(boss);

        const int firstX[3] = {15, 8, 17};
        const int firstY[3] = {11, 18, 15};

        for (int i = 0; i < 3; ++i)
        {
            AddNear(firstX[i], firstY[i], map);
        }

        for (int i = CountRegularEnemies(); i < 28; ++i)
        {
            SpawnRegular(map, 8, 11, false);
        }

        initialized = true;
        m_Dirty = true;
    }

    int CountRegularEnemies() const
    {
        int count = 0;

        for (const Enemy& enemy : enemies)
        {
            if (!enemy.boss)
            {
                ++count;
            }
        }

        return count;
    }

    bool CanSpawn(double x, double y, const LevelOneMap& map) const
    {
        if (!ValidPosition(x, y) || !map.IsWalkable(x, y, 0.3) ||
            DistanceSquared(x, y, 8, 11) < 42.25 || DistanceSquared(x, y, 52, 52) < 64)
        {
            return false;
        }

        for (const Enemy& enemy : enemies)
        {
            if (DistanceSquared(x, y, enemy.x, enemy.y) < 4)
            {
                return false;
            }
        }

        return true;
    }

    void AddRegular(double x, double y)
    {
        if (m_NextId >= 1000002)
        {
            return;
        }

        Enemy enemy;
        enemy.id = m_NextId++;
        enemy.x = enemy.aimX = x;
        enemy.y = enemy.aimY = y;
        enemy.maxHealth = 36.f + static_cast<float>((NextRandom() >> 16) % 3) * 8.f;
        enemy.health = enemy.maxHealth;
        enemies.push_back(enemy);
    }

    void AddNear(int centerX, int centerY, const LevelOneMap& map)
    {
        for (int radius = 0; radius <= 4; ++radius)
        {
            for (int y = centerY - radius; y <= centerY + radius; ++y)
            {
                for (int x = centerX - radius; x <= centerX + radius; ++x)
                {
                    if (CanSpawn(x, y, map))
                    {
                        AddRegular(x, y);

                        return;
                    }
                }
            }
        }
    }

    void SpawnRegular(const LevelOneMap& map, double playerX, double playerY, bool reinforcement)
    {
        for (int attempt = 0; attempt < 256; ++attempt)
        {
            const int x = 3 + static_cast<int>((NextRandom() >> 16) % 58);
            const int y = 3 + static_cast<int>((NextRandom() >> 16) % 58);

            if (CanSpawn(x, y, map) &&
                (!reinforcement || DistanceSquared(x, y, playerX, playerY) >= 100))
            {
                AddRegular(x, y);

                return;
            }
        }
    }

    void BuildDistanceField(int targetX, int targetY, const LevelOneMap& map)
    {
        m_TargetX = targetX;
        m_TargetY = targetY;
        m_Distance.fill(-1);

        if (targetX < 0 || targetY < 0 || targetX >= LevelOneMap::Size ||
            targetY >= LevelOneMap::Size || !map.IsWalkable(targetX, targetY, 0.24))
        {
            return;
        }

        std::array<int, LevelOneMap::Size * LevelOneMap::Size> queue;
        int begin = 0;
        int end = 0;
        const int target = targetY * LevelOneMap::Size + targetX;
        queue[end++] = target;
        m_Distance[target] = 0;
        const int offsetX[4] = {1, -1, 0, 0};
        const int offsetY[4] = {0, 0, 1, -1};

        while (begin < end)
        {
            const int current = queue[begin++];

            for (int direction = 0; direction < 4; ++direction)
            {
                const int x = current % LevelOneMap::Size + offsetX[direction];
                const int y = current / LevelOneMap::Size + offsetY[direction];

                if (x < 0 || y < 0 || x >= LevelOneMap::Size || y >= LevelOneMap::Size)
                {
                    continue;
                }

                const int index = y * LevelOneMap::Size + x;

                if (m_Distance[index] < 0 && map.IsWalkable(x, y, 0.24))
                {
                    m_Distance[index] = m_Distance[current] + 1;
                    queue[end++] = index;
                }
            }
        }
    }

    void MoveEnemy(Enemy& enemy, float dt, double playerX, double playerY, const LevelOneMap& map)
    {
        double targetX = playerX;
        double targetY = playerY;

        if (!StraightPath(enemy.x, enemy.y, playerX, playerY, map, 0.24))
        {
            const int tileX = static_cast<int>(std::floor(enemy.x + 0.5));
            const int tileY = static_cast<int>(std::floor(enemy.y + 0.5));
            const int offsetX[4] = {1, -1, 0, 0};
            const int offsetY[4] = {0, 0, 1, -1};
            int best = (std::numeric_limits<int>::max)();
            targetX = tileX;
            targetY = tileY;

            for (int direction = 0; direction < 4; ++direction)
            {
                const int x = tileX + offsetX[direction];
                const int y = tileY + offsetY[direction];

                if (x < 0 || y < 0 || x >= LevelOneMap::Size || y >= LevelOneMap::Size)
                {
                    continue;
                }

                const int distance = m_Distance[y * LevelOneMap::Size + x];

                if (distance >= 0 && distance < best)
                {
                    best = distance;
                    targetX = x;
                    targetY = y;
                }
            }
        }

        const double dx = targetX - enemy.x;
        const double dy = targetY - enemy.y;
        const double distance = std::sqrt(dx * dx + dy * dy);

        if (distance < 0.01)
        {
            return;
        }

        const double speed = enemy.boss ? 0.85 : 1.1 + (enemy.id % 3) * 0.12;
        const double step = (std::min)(distance, speed * dt);
        const double nextX = enemy.x + dx / distance * step;
        const double nextY = enemy.y + dy / distance * step;

        if (map.IsWalkable(nextX, enemy.y, 0.24) &&
            DistanceSquared(nextX, enemy.y, 8, 11) >= 27.5625)
        {
            enemy.x = nextX;
        }

        if (map.IsWalkable(enemy.x, nextY, 0.24) &&
            DistanceSquared(enemy.x, nextY, 8, 11) >= 27.5625)
        {
            enemy.y = nextY;
        }
    }

    void UpdateEnemies(float dt, double playerX, double playerY, const LevelOneMap& map)
    {
        for (Enemy& enemy : enemies)
        {
            if (enemy.boss && !bossAwakened)
            {
                continue;
            }

            const double distance = std::sqrt(DistanceSquared(enemy.x, enemy.y, playerX, playerY));
            const double alertRange = enemy.boss ? 14 : 11;
            enemy.attackCooldown = (std::max)(0.f, enemy.attackCooldown - dt);

            if (enemy.telegraph > 0)
            {
                enemy.telegraph = (std::max)(0.f, enemy.telegraph - dt);

                if (enemy.telegraph <= 0)
                {
                    FireBossVolley(enemy);
                    enemy.attackCooldown = 2.7f;
                }

                continue;
            }

            if (distance > alertRange || InSafeCamp(playerX, playerY))
            {
                continue;
            }

            if (enemy.boss && enemy.attackCooldown <= 0 &&
                StraightPath(enemy.x, enemy.y, playerX, playerY, map, 0.08))
            {
                enemy.aimX = playerX;
                enemy.aimY = playerY;
                enemy.telegraph = 0.9f;
                m_Dirty = true;

                continue;
            }

            if (distance > (enemy.boss ? 4.5 : 0.65))
            {
                MoveEnemy(enemy, dt, playerX, playerY, map);
            }

            if (distance < (enemy.boss ? 1.2 : 0.75) && (enemy.boss || enemy.attackCooldown <= 0))
            {
                HurtPlayer(enemy.boss ? 15.f : 9.f, playerX, playerY);

                if (!enemy.boss)
                {
                    enemy.attackCooldown = 0.9f;
                }
            }
        }
    }

    void FireAtNearestEnemy(double playerX, double playerY, const LevelOneMap& map)
    {
        if (m_FireTimer > 0 || PlayerDead())
        {
            return;
        }

        const Enemy* target = nullptr;
        double closest = AttackRange() * AttackRange();

        for (const Enemy& enemy : enemies)
        {
            if (enemy.health <= 0 || (enemy.boss && !bossAwakened))
            {
                continue;
            }

            const double distance = DistanceSquared(enemy.x, enemy.y, playerX, playerY);

            if (distance <= closest && StraightPath(playerX, playerY, enemy.x, enemy.y, map, 0.08))
            {
                target = &enemy;
                closest = distance;
            }
        }

        if (!target)
        {
            return;
        }

        const double distance = std::sqrt(closest);
        const double dx = distance > 0.001 ? (target->x - playerX) / distance : 1;
        const double dy = distance > 0.001 ? (target->y - playerY) / distance : 0;
        AddProjectile(playerX, playerY, dx, dy, 16, AttackRange(), Damage(), false);
        m_FireTimer = FireCooldown();
        Learn(Lesson::AutoAim);
    }

    void AddProjectile(double x, double y, double dx, double dy, double speed, float range,
                       float damage, bool hostile)
    {
        Projectile shot;
        shot.x = x;
        shot.y = y;
        shot.vx = dx * speed;
        shot.vy = dy * speed;
        shot.remaining = range;
        shot.damage = damage;
        shot.hostile = hostile;
        projectiles.push_back(shot);
    }

    void FireBossVolley(const Enemy& boss)
    {
        const double angle = std::atan2(boss.aimY - boss.y, boss.aimX - boss.x);

        for (int i = -1; i <= 1; ++i)
        {
            const double direction = angle + i * 0.22;
            AddProjectile(boss.x, boss.y, std::cos(direction), std::sin(direction), 5.5, 15.f, 18.f,
                          true);
        }
    }

    static double SegmentDistanceSquared(double x, double y, double fromX, double fromY, double toX,
                                         double toY, double& fraction)
    {
        const double dx = toX - fromX;
        const double dy = toY - fromY;
        const double lengthSquared = dx * dx + dy * dy;
        fraction = lengthSquared > 0 ? ((x - fromX) * dx + (y - fromY) * dy) / lengthSquared : 0;
        fraction = (std::max)(0.0, (std::min)(1.0, fraction));

        return DistanceSquared(x, y, fromX + dx * fraction, fromY + dy * fraction);
    }

    void UpdateProjectiles(float dt, double playerX, double playerY, const LevelOneMap& map)
    {
        for (Projectile& shot : projectiles)
        {
            const double speed = std::sqrt(shot.vx * shot.vx + shot.vy * shot.vy);
            const double length = (std::min)(static_cast<double>(shot.remaining), speed * dt);
            const double nextX = shot.x + shot.vx / speed * length;
            const double nextY = shot.y + shot.vy / speed * length;

            if (!StraightPath(shot.x, shot.y, nextX, nextY, map, 0.08))
            {
                shot.remaining = 0;

                continue;
            }

            if (shot.hostile)
            {
                double fraction = 0;

                if (SegmentDistanceSquared(playerX, playerY, shot.x, shot.y, nextX, nextY,
                                           fraction) <= 0.16)
                {
                    HurtPlayer(shot.damage, playerX, playerY);
                    shot.remaining = 0;

                    continue;
                }
            }
            else
            {
                Enemy* hit = nullptr;
                double nearest = 2;

                for (Enemy& enemy : enemies)
                {
                    if (enemy.health <= 0 || (enemy.boss && !bossAwakened))
                    {
                        continue;
                    }

                    const double radius = enemy.boss ? 0.8 : 0.4;
                    double fraction = 0;

                    if (SegmentDistanceSquared(enemy.x, enemy.y, shot.x, shot.y, nextX, nextY,
                                               fraction) <= radius * radius &&
                        fraction < nearest)
                    {
                        nearest = fraction;
                        hit = &enemy;
                    }
                }

                if (hit)
                {
                    hit->health -= shot.damage;
                    shot.remaining = 0;
                    m_Dirty = true;

                    continue;
                }
            }

            shot.x = nextX;
            shot.y = nextY;
            shot.remaining -= static_cast<float>(length);
        }

        projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(),
                                         [](const Projectile& shot)
                                         {
                                             return shot.remaining <= 0;
                                         }),
                          projectiles.end());
    }

    void HurtPlayer(float damage, double x, double y)
    {
        if (m_Invulnerability > 0 || InSafeCamp(x, y) || PlayerDead())
        {
            return;
        }

        health = (std::max)(0.f, health - damage);
        m_Invulnerability = 0.7f;
        m_Dirty = true;
    }

    void AddDrop(double x, double y, DropKind kind, float value)
    {
        if (drops.size() >= 512)
        {
            // Loot has no expiry. Coalesce excess piles instead of deleting persistent rewards.
            Drop* nearest = nullptr;
            double distance = (std::numeric_limits<double>::max)();

            for (Drop& drop : drops)
            {
                const double candidate = DistanceSquared(drop.x, drop.y, x, y);

                if (drop.kind == kind && candidate < distance)
                {
                    nearest = &drop;
                    distance = candidate;
                }
            }

            if (nearest)
            {
                nearest->value = (std::min)(1000000.f, nearest->value + value);
            }

            return;
        }

        Drop drop;
        drop.x = x;
        drop.y = y;
        drop.kind = kind;
        drop.value = value;
        drops.push_back(drop);
    }

    void RemoveDefeatedEnemies()
    {
        for (const Enemy& enemy : enemies)
        {
            if (enemy.health > 0)
            {
                continue;
            }

            if (enemy.boss)
            {
                bossDefeated = true;
                Learn(Lesson::Boss);
                AddDrop(enemy.x, enemy.y, DropKind::Soulstone, 150);
                AddDrop(enemy.x + 0.25, enemy.y, DropKind::Weapon, 3);
                AddDrop(enemy.x, enemy.y + 0.25, DropKind::Health, 100);
            }
            else
            {
                kills = (std::min)(1000000, kills + 1);
                bossAwakened = kills >= BossKillsRequired();
                AddDrop(enemy.x, enemy.y, DropKind::Soulstone, 18);

                if (kills % 3 == 0)
                {
                    AddDrop(enemy.x, enemy.y + 0.15, DropKind::Health, 30);
                }

                if (kills % 4 == 0)
                {
                    AddDrop(enemy.x + 0.15, enemy.y, DropKind::Weapon, 1);
                }
            }

            m_Dirty = true;
        }

        enemies.erase(std::remove_if(enemies.begin(), enemies.end(),
                                     [](const Enemy& enemy)
                                     {
                                         return enemy.health <= 0;
                                     }),
                      enemies.end());
    }

    void AddExperience(int amount)
    {
        experience += amount;

        while (level < 50 && experience >= ExperienceNeeded())
        {
            experience -= ExperienceNeeded();
            ++level;
            Learn(Lesson::LevelUp);
            health = (std::min)(MaxHealth(), health + 28.f);
        }

        if (level == 50)
        {
            experience = 0;
        }

        m_Dirty = true;
    }

    void UpdateDrops(float dt, double playerX, double playerY)
    {
        for (Drop& drop : drops)
        {
            // Keep recovery drops available until they can restore actual HP.
            if (drop.kind == DropKind::Health && health >= MaxHealth())
            {
                drop.attracted = false;
                continue;
            }
            const double distance = std::sqrt(DistanceSquared(drop.x, drop.y, playerX, playerY));

            if (distance <= MagnetRadius())
            {
                drop.attracted = true;
            }

            if (!drop.attracted)
            {
                continue;
            }

            const double step = (std::min)(distance, (7.5 + distance * 1.5) * dt);

            if (distance > 0.001)
            {
                // Ethereal loot passes over obstacles; only actors collide with terrain.
                drop.x += (playerX - drop.x) / distance * step;
                drop.y += (playerY - drop.y) / distance * step;
            }

            if (distance - step > 0.45)
            {
                continue;
            }

            switch (drop.kind)
            {
            case DropKind::Soulstone:
                Learn(Lesson::Soulstone);
                AddExperience(static_cast<int>(drop.value));
                break;

            case DropKind::Health:
                Learn(Lesson::Healing);
                health = (std::min)(MaxHealth(), health + drop.value);
                break;

            case DropKind::Weapon:
            {
                const int shards = static_cast<int>(drop.value);
                const int accepted = (std::min)(20 - weaponRank, shards);
                weaponRank += accepted;
                if (accepted > 0)
                {
                    Learn(Lesson::WeaponUpgrade);
                }

                if (shards > accepted)
                {
                    AddExperience((shards - accepted) * 12);
                }

                break;
            }
            }

            drop.value = 0;
            m_Dirty = true;
        }

        drops.erase(std::remove_if(drops.begin(), drops.end(),
                                   [](const Drop& drop)
                                   {
                                       return drop.value <= 0;
                                   }),
                    drops.end());
    }
};
