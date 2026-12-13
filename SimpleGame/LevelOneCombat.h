#pragma once

#include "LevelOneMap.h"
#include "BossAttackTiming.h"
#include "BossTactics.h"
#include "RpgProgress.h"
#include "PlayerSkills.h"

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
            return "전용 구역의 보스 3종 처치";
        default:
            return "";
        }
    }

    const char* FarmingObjective() const
    {
        if (bossDefeated)
        {
            return "첫 토벌의 기록이 남았습니다. 성장하는 야생과 월드 침공을 살펴보세요.";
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
        Weapon,
        Herb,
        Essence
    };

    struct Enemy
    {
        unsigned id = 0;
        double x = 0;
        double y = 0;
        float health = 36;
        float maxHealth = 36;
        bool boss = false;
        int bossArena = -1;
        float attackCooldown = 0;
        float telegraph = 0;
        double aimX = 0;
        double aimY = 0;
        float chargeRemaining = 0;
        BossTactics::Pattern pattern = BossTactics::Pattern::None;
        unsigned attackTurn = 0;                // Encounter-local, like in-flight projectiles.
        float visualAttack = -1, visualHit = 0; // Presentation only, not serialized.
        // World ecology owns recurring encounters. Their compact state is saved separately.
        int worldBoss = 0, lastHunter = -1;
        bool playerHit = false, evolved = false;
        float toughness = 1, strength = 1;
    };

    struct EcologyDefeat
    {
        unsigned species = 0;
        int worldBoss = 0, hunter = -1;
        bool playerCredit = false, regular = false;
        double x = 0, y = 0;
    };

    void ConfigureEcology(float toughness, float strength)
    {
        m_EcologyHealth = toughness;
        m_EcologyDamage = strength;
        for (auto& enemy : enemies)
        {
            Evolve(enemy);
        }
    }

    std::vector<EcologyDefeat> TakeEcologyDefeats()
    {
        std::vector<EcologyDefeat> result;
        result.swap(m_EcologyDefeats);
        return result;
    }

    void CalamityHazard(double x, double y, float damage, const LevelOneMap& map)
    {
        if (!map.CombatArea(x, y, .2) || !map.IsWalkable(x, y, .2) ||
            LevelOneMap::BossArenaAt(x, y) >= 0 || projectiles.size() >= 256)
        {
            return;
        }
        Projectile hazard;
        hazard.x = x;
        hazard.y = y;
        hazard.hazard = hazard.hostile = true;
        hazard.worldBoss = 2;
        hazard.warning = 1.4f;
        hazard.radius = 2.1f;
        hazard.remaining = 2.2f;
        hazard.damage = damage;
        projectiles.push_back(hazard);
    }

    bool SpawnWorldBoss(int kind, double x, double y, float fraction, float toughness,
                        float strength, const LevelOneMap& map, bool restoring = false)
    {
        if (StageTwo() || (kind != 1 && kind != 2) || !map.CombatArea(x, y, .3) ||
            !map.IsWalkable(x, y, .3) || LevelOneMap::BossArenaAt(x, y, .3) >= 0)
        {
            return false;
        }
        if (std::any_of(enemies.begin(), enemies.end(),
                        [kind](const Enemy& e)
                        {
                            return e.worldBoss == kind;
                        }))
        {
            return true;
        }
        if (!restoring && std::any_of(enemies.begin(), enemies.end(),
                                      [x, y](const Enemy& e)
                                      {
                                          return DistanceSquared(x, y, e.x, e.y) < 9;
                                      }))
        {
            return false;
        }
        Enemy boss;
        boss.id = AllocateEnemyId();
        boss.x = boss.aimX = x;
        boss.y = boss.aimY = y;
        boss.boss = boss.evolved = true;
        boss.worldBoss = kind;
        boss.health = 360.f * fraction;
        boss.maxHealth = 360;
        boss.toughness = toughness;
        boss.strength = strength;
        boss.attackCooldown = 3;
        enemies.push_back(boss);
        m_Dirty = true;
        return true;
    }

    void WithdrawWorldBoss(int kind)
    {
        const auto before = enemies.size();
        enemies.erase(std::remove_if(enemies.begin(), enemies.end(),
                                     [kind](const Enemy& e)
                                     {
                                         return e.worldBoss == kind;
                                     }),
                      enemies.end());
        if (before != enemies.size())
        {
            // No defeat callback, loot or quest progress on a timed retreat.
            projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(),
                                             [kind](const Projectile& p)
                                             {
                                                 return p.hostile && p.worldBoss == kind;
                                             }),
                              projectiles.end());
            m_Dirty = true;
        }
    }

    float NpcStrike(unsigned id, unsigned hunter, float damage, double x, double y)
    {
        for (auto& enemy : enemies)
        {
            if (!enemy.boss && enemy.id == id && enemy.health > 0 &&
                DistanceSquared(x, y, enemy.x, enemy.y) <= 2.56)
            {
                enemy.lastHunter = static_cast<int>(hunter);
                ApplyEnemyDamage(enemy, damage, x, y, false);
                const float counter = enemy.health > 0 ? 9.f * enemy.strength : 0;
                RemoveDefeatedEnemies();
                m_Dirty = true;
                return counter;
            }
        }
        return 0;
    }

    static float BossAttackTime(const Enemy& enemy)
    {
        if (!enemy.boss)
        {
            return -1;
        }
        if (enemy.telegraph > 0)
        {
            return (std::max)(0.f, BossAttackTiming::Windup - enemy.telegraph);
        }
        const float recovery = BossAttackTiming::Cooldown - enemy.attackCooldown;
        return recovery >= 0 && recovery < BossAttackTiming::Recovery
                   ? BossAttackTiming::Windup + recovery
                   : -1.f;
    }

    static bool Guarding(const Enemy& enemy)
    {
        return enemy.telegraph <= 0 && enemy.attackCooldown > .8f &&
               (!enemy.boss ||
                enemy.attackCooldown <= BossAttackTiming::Cooldown - BossAttackTiming::Recovery);
    }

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
        int arena = -1;
        bool hazard = false;
        float warning = 0;
        float radius = .85f;
        FocusKind focus = FocusKind::Simple;
        bool skill = false;
        int worldBoss = 0;
    };

    struct HitNotice
    {
        unsigned id = 0;
        double x = 0, y = 0;
        float damage = 0, remaining = .75f;
        bool player = false;
    };

    const std::vector<HitNotice>& Hits() const
    {
        return m_Hits;
    }

    float HurtFlash() const
    {
        return m_HurtFlash;
    }

    struct Drop
    {
        std::uint64_t visualId = 0;
        double x = 0;
        double y = 0;
        DropKind kind = DropKind::Soulstone;
        double value = 0;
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
    double renown = 0;

    void CopyProgressFrom(const LevelOneCombat& other)
    {
        level = other.level;
        experience = other.experience;
        weaponRank = other.weaponRank;
        kills = other.kills;
        health = other.health;
        renown = other.renown;
        m_ExperienceFraction = other.m_ExperienceFraction;
        m_RewardCycle = other.m_RewardCycle;
        m_Build = other.m_Build;
        m_LearnedLessons = other.m_LearnedLessons;
        bossAwakened = kills >= BossKillsRequired();
    }

    void RecoverLoot(double x, double y, DropKind kind, double value)
    {
        if (value > 0)
        {
            AddDrop(x, y, kind, value);
            m_Dirty = true;
        }
    }

    // Dedicated road encounters reuse targeting/skills/AI but cannot enter the reward path.
    // Their compact enemy state is owned and serialized by ConvoyAmbush, not LEVEL_ONE_V7.
    void BeginRoadEncounter()
    {
        *this = LevelOneCombat();
        seed = LevelOneMap::StageTwoSeed;
        initialized = m_RoadEncounter = true;
        m_Invulnerability = 1;
    }

    void SuspendRoadEncounter()
    {
        if (!m_RoadEncounter)
        {
            return;
        }
        projectiles.clear();
        m_Hits.clear();
        m_HurtFlash = 0;
        for (auto& enemy : enemies)
        {
            enemy.telegraph = enemy.chargeRemaining = 0;
            enemy.visualAttack = -1;
            enemy.attackCooldown = (std::max)(.8f, enemy.attackCooldown);
        }
    }

    bool BossArenaDefeated(int arena) const
    {
        return arena >= 0 && arena < LevelOneMap::BossArenaCount &&
               (m_DefeatedBosses & (1u << arena)) != 0;
    }

    int BossesDefeated() const
    {
        int count = 0;
        for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
        {
            count += BossArenaDefeated(i);
        }
        return count;
    }

    void RestoreRegionBosses(unsigned mask)
    {
        if (!initialized || StageTwo() || mask > 7)
        {
            return;
        }
        m_DefeatedBosses |= mask;
        bossDefeated = m_DefeatedBosses == AllBosses;
        enemies.erase(std::remove_if(enemies.begin(), enemies.end(),
                                     [this](const Enemy& enemy)
                                     {
                                         return enemy.boss && !enemy.worldBoss &&
                                                BossArenaDefeated(enemy.bossArena);
                                     }),
                      enemies.end());
        // These were rewarded when originally defeated. Restoration never calls the reward path.
    }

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

    std::vector<Enemy> TakeVisualDefeats()
    {
        std::vector<Enemy> result;
        result.swap(m_VisualDefeats);
        return result;
    }

    bool StageTwo() const
    {
        return seed == LevelOneMap::StageTwoSeed;
    }

    bool FinalSealOpen() const
    {
        return m_StageTwoSeals == 3;
    }

    bool SealActive(int index) const
    {
        return index >= 0 && index < 2 && (m_StageTwoSeals & (1u << index));
    }

    bool ActivateSeal(int index)
    {
        if (!StageTwo() || index < 0 || index > 1 || !BossArenaDefeated(index) || SealActive(index))
        {
            return false;
        }
        m_StageTwoSeals |= 1u << index;
        m_Dirty = true;
        return true;
    }

    float MaxHealth() const
    {
        return 100.f + 16.f * (level - 1);
    }

    float Damage() const
    {
        const float scale = m_Build.focus == FocusKind::Ash      ? 1.35f
                            : m_Build.focus == FocusKind::Spirit ? .9f
                                                                 : 1.f;
        return (18.f + 3.5f * (level - 1) + 5.f * weaponRank + 2.f * m_Build.power) * scale;
    }

    float FireCooldown() const
    {
        const float scale = m_Build.focus == FocusKind::Ash      ? 1.25f
                            : m_Build.focus == FocusKind::Spirit ? .8f
                                                                 : 1.f;
        return (std::max)(0.18f, 0.70f / (1.f + 0.12f * (level - 1))) * scale;
    }

    float AttackRange() const
    {
        return (std::min)(11.f, 7.f + 0.2f * (level - 1));
    }

    float MagnetRadius() const
    {
        return (std::min)(10.f,
                          (std::min)(6.f, 2.2f + 0.25f * (level - 1)) + .08f * m_Build.spirit);
    }

    void ConfigureBuild(const RpgBuild& build)
    {
        m_Build = build;
    }

    void ConfigureSkills(const PlayerSkills& skills)
    {
        m_SkillReduction = skills.WardReduction();
        m_Evading = skills.EvasionRemaining() > 0;
    }

    PlayerSkills::Status CastSkill(PlayerSkills& skills, PlayerSkills::Id id, double x, double y,
                                   const LevelOneMap& map)
    {
        using Status = PlayerSkills::Status;
        if (PlayerDead())
        {
            return Status::Dead;
        }
        if (!initialized || !std::isfinite(x) || !std::isfinite(y) || !map.CombatArea(x, y))
        {
            return Status::SafeArea;
        }
        const auto status = skills.Check(id);
        if (status != Status::Ready)
        {
            return status;
        }
        const int arena = LevelOneMap::BossArenaAt(x, y);
        const Enemy* target =
            id == PlayerSkills::Id::Bolt ? NearestTarget(x, y, arena, map) : nullptr;
        if (id == PlayerSkills::Id::Bolt && !target)
        {
            return Status::NoTarget;
        }
        if (id == PlayerSkills::Id::Dash)
        {
            return Status::Blocked;
        }
        if (id == PlayerSkills::Id::Reclaim || id == PlayerSkills::Id::Surge)
        {
            bool found = false;
            for (const auto& enemy : enemies)
            {
                if (ReclaimTarget(enemy, x, y, arena, map) &&
                    (id == PlayerSkills::Id::Reclaim ||
                     DistanceSquared(enemy.x, enemy.y, x, y) <= 9))
                {
                    found = true;
                    break;
                }
            }
            if (!found)
            {
                return Status::NoTarget;
            }
        }
        // No resource is spent until all location, target and readiness checks pass.
        if (!skills.CommitCast(id))
        {
            return skills.Check(id);
        }
        const int rank = skills.Rank(id);
        if (id == PlayerSkills::Id::Bolt)
        {
            const double angle = std::atan2(target->y - y, target->x - x);
            for (int i = -1; i <= 1; ++i)
            {
                const double direction = angle + i * .12;
                AddProjectile(x, y, std::cos(direction), std::sin(direction), 16, AttackRange(),
                              Damage() * PlayerSkills::BoltPercent(rank) * .01f, false, arena,
                              true);
            }
            Learn(Lesson::AutoAim);
        }
        else if (id == PlayerSkills::Id::Reclaim || id == PlayerSkills::Id::Surge)
        {
            double dealt = 0;
            const bool surge = id == PlayerSkills::Id::Surge;
            const float damage =
                Damage() * (surge ? .9f : PlayerSkills::ReclaimPercent(rank) * .01f);
            for (auto& enemy : enemies)
            {
                if (ReclaimTarget(enemy, x, y, arena, map) &&
                    (!surge || DistanceSquared(enemy.x, enemy.y, x, y) <= 9))
                {
                    dealt += ApplyEnemyDamage(enemy, damage, x, y);
                    if (surge && !enemy.boss && enemy.health > 0)
                    {
                        const auto distance = std::hypot(enemy.x - x, enemy.y - y);
                        if (distance > .01)
                        {
                            const double nx = enemy.x + (enemy.x - x) / distance * .8;
                            const double ny = enemy.y + (enemy.y - y) / distance * .8;
                            if (StraightPath(enemy.x, enemy.y, nx, ny, map, .24, arena))
                            {
                                enemy.x = nx;
                                enemy.y = ny;
                            }
                        }
                    }
                }
            }
            if (!surge)
            {
                Heal(dealt * PlayerSkills::AbsorbPercent(rank) * .01);
            }
            RemoveDefeatedEnemies();
            m_Dirty = true;
        }
        ConfigureSkills(skills);
        return Status::Ready;
    }

    PlayerSkills::Status Dash(PlayerSkills& skills, double& x, double& y, double dx, double dy,
                              const LevelOneMap& map)
    {
        using Status = PlayerSkills::Status;
        if (PlayerDead())
        {
            return Status::Dead;
        }
        if (!initialized || !std::isfinite(x) || !std::isfinite(y) || !map.CombatArea(x, y))
        {
            return Status::SafeArea;
        }
        if (skills.Check(PlayerSkills::Id::Dash) != Status::Ready)
        {
            return skills.Check(PlayerSkills::Id::Dash);
        }
        const auto length = std::hypot(dx, dy);
        if (!std::isfinite(length) || length < .01)
        {
            return Status::Blocked;
        }
        dx /= length;
        dy /= length;
        double targetX = x, targetY = y;
        const int arena = LevelOneMap::BossArenaAt(x, y);
        for (int step = 1; step <= 14; ++step)
        {
            const double nx = x + dx * step * .2, ny = y + dy * step * .2;
            if (!StraightPath(targetX, targetY, nx, ny, map, .26, arena))
            {
                break;
            }
            targetX = nx;
            targetY = ny;
        }
        if (DistanceSquared(x, y, targetX, targetY) < .01)
        {
            return Status::Blocked;
        }
        if (!skills.CommitCast(PlayerSkills::Id::Dash))
        {
            return skills.Check(PlayerSkills::Id::Dash);
        }
        x = targetX;
        y = targetY;
        ConfigureSkills(skills);
        m_Dirty = true;
        return Status::Ready;
    }

    double Heal(double amount)
    {
        const double restored =
            (std::max)(0.0, (std::min)(amount, static_cast<double>(MaxHealth() - health)));
        health += static_cast<float>(restored);
        m_Dirty = m_Dirty || restored > 0;
        return restored;
    }

    bool UseTonic(RpgProgress& rpg)
    {
        if (PlayerDead() || health >= MaxHealth() || !rpg.UseTonic())
        {
            return false;
        }
        Heal(40 + 3 * m_Build.spirit);
        Learn(Lesson::Healing);
        return true;
    }

    void GrantExperience(double amount)
    {
        if (std::isfinite(amount) && amount > 0)
        {
            AddExperience(amount);
        }
    }

    int ExperienceNeeded() const
    {
        return 30 + 15 * (level - 1);
    }

    static int BossKillsRequired()
    {
        return 12;
    }

    bool PlayerDead() const
    {
        return health <= 0;
    }

    bool Wilderness() const
    {
        return m_Wilderness;
    }

    void Respawn()
    {
        health = MaxHealth();
        m_Invulnerability = 3.f;
        m_FireTimer = 0;
        projectiles.clear();
        m_Dirty = true;
        ResetEncounters();
    }

    bool TakeDirty()
    {
        const bool result = m_Dirty;
        m_Dirty = false;

        return result;
    }

    unsigned TakeRegularDefeats()
    {
        const unsigned result = m_RecentDefeats;
        m_RecentDefeats = 0;
        return result;
    }

    void Update(float dt, double playerX, double playerY, const LevelOneMap& map,
                RpgProgress* rpg = nullptr, const PlayerSkills* skills = nullptr)
    {
        if (rpg)
        {
            ConfigureBuild(rpg->Build());
        }
        if (skills)
        {
            ConfigureSkills(*skills);
        }
        m_Wilderness = map.Wilderness();
        if (!initialized)
        {
            Initialize(map);
        }

        if (!std::isfinite(dt) || dt <= 0 || !std::isfinite(playerX) || !std::isfinite(playerY) ||
            PlayerDead())
        {
            return;
        }

        m_HurtFlash = (std::max)(0.f, m_HurtFlash - dt);
        for (auto& hit : m_Hits)
        {
            hit.remaining -= dt;
        }
        m_Hits.erase(std::remove_if(m_Hits.begin(), m_Hits.end(),
                                    [](const HitNotice& hit)
                                    {
                                        return hit.remaining <= 0;
                                    }),
                     m_Hits.end());

        if (!map.CombatArea(playerX, playerY))
        {
            // Returning through a gate breaks pursuit and cancels in-flight attacks.
            projectiles.clear();
            ResetEncounters();
            if (m_TargetX >= 0)
            {
                for (auto& enemy : enemies)
                {
                    CancelAttack(enemy);
                }
                for (auto& drop : drops)
                {
                    drop.attracted = false;
                }
                m_TargetX = m_TargetY = -1;
            }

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

        const int playerArena = LevelOneMap::BossArenaAt(playerX, playerY);
        ResetEncounters(playerArena);
        UpdateEnemies(dt, playerX, playerY, playerArena, map);
        SeparateEnemies(dt, map);
        FireAtNearestEnemy(playerX, playerY, playerArena, map);
        UpdateProjectiles(dt, playerX, playerY, playerArena, map);
        RemoveDefeatedEnemies();

        if (PlayerDead())
        {
            return;
        }

        if (m_RoadEncounter)
        {
            return;
        }
        UpdateDrops(dt, playerX, playerY, map, rpg);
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
        out << "LEVEL_ONE_V7 " << seed << ' ' << initialized << ' ' << level << ' ' << experience
            << ' ' << weaponRank << ' ' << kills << ' ' << health << ' ' << bossAwakened << ' '
            << bossDefeated << ' ' << m_Random << ' ' << m_NextId << ' ' << m_SpawnTimer << ' '
            << m_LearnedLessons << ' ' << m_DefeatedBosses << ' ' << renown << ' ' << m_Wilderness
            << ' ' << m_ExperienceFraction << ' ' << m_RewardCycle << ' ' << m_StageTwoSeals
            << '\n';
        out << std::count_if(enemies.begin(), enemies.end(),
                             [](const Enemy& e)
                             {
                                 return !e.worldBoss;
                             })
            << '\n';

        for (const Enemy& enemy : enemies)
        {
            if (enemy.worldBoss)
            {
                continue;
            }
            out << enemy.id << ' ' << enemy.x << ' ' << enemy.y << ' ' << enemy.health << ' '
                << enemy.maxHealth << ' ' << enemy.boss << ' ' << enemy.attackCooldown << ' '
                << enemy.telegraph << ' ' << enemy.aimX << ' ' << enemy.aimY << ' '
                << enemy.bossArena << ' ' << enemy.toughness << ' ' << enemy.strength << ' '
                << enemy.playerHit << ' ' << enemy.lastHunter << '\n';
        }

        out << drops.size() << '\n';

        for (const Drop& drop : drops)
        {
            out << drop.x << ' ' << drop.y << ' ' << static_cast<int>(drop.kind) << ' '
                << drop.value << ' ' << drop.attracted << '\n';
        }
    }

    bool Read(std::istream& in, bool wilderness = false)
    {
        LevelOneCombat loaded;
        std::string marker;

        if (!(in >> marker >> loaded.seed >> loaded.initialized >> loaded.level >>
              loaded.experience >> loaded.weaponRank >> loaded.kills >> loaded.health >>
              loaded.bossAwakened >> loaded.bossDefeated >> loaded.m_Random >> loaded.m_NextId >>
              loaded.m_SpawnTimer) ||
            (marker != "LEVEL_ONE_V1" && marker != "LEVEL_ONE_V2" && marker != "LEVEL_ONE_V3" &&
             marker != "LEVEL_ONE_V4" && marker != "LEVEL_ONE_V5" && marker != "LEVEL_ONE_V6" &&
             marker != "LEVEL_ONE_V7") ||
            loaded.level < 1 || loaded.level > 50 || loaded.experience < 0 ||
            loaded.experience >= loaded.ExperienceNeeded() || loaded.weaponRank < 0 ||
            loaded.weaponRank > 20 || loaded.kills < 0 || loaded.kills > 1000000 ||
            !InRange(loaded.health, 0, loaded.MaxHealth()) ||
            !InRange(loaded.m_SpawnTimer, 0, 25) || loaded.m_NextId < 1 ||
            loaded.m_NextId > MaxNextId ||
            loaded.bossAwakened != (loaded.kills >= BossKillsRequired()) ||
            (loaded.bossDefeated && !loaded.bossAwakened))
        {
            return false;
        }

        const bool hasArenas = marker == "LEVEL_ONE_V3" || marker == "LEVEL_ONE_V4" ||
                               marker == "LEVEL_ONE_V5" || marker == "LEVEL_ONE_V6" ||
                               marker == "LEVEL_ONE_V7";
        if (marker != "LEVEL_ONE_V1")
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

        if (hasArenas && (!(in >> loaded.m_DefeatedBosses) || loaded.m_DefeatedBosses > AllBosses ||
                          (loaded.m_DefeatedBosses != 0 && !loaded.bossAwakened) ||
                          loaded.bossDefeated != (loaded.m_DefeatedBosses == AllBosses)))
        {
            return false;
        }

        if ((marker == "LEVEL_ONE_V4" || marker == "LEVEL_ONE_V5" || marker == "LEVEL_ONE_V6" ||
             marker == "LEVEL_ONE_V7") &&
            (!(in >> loaded.renown >> loaded.m_Wilderness >> loaded.m_ExperienceFraction >>
               loaded.m_RewardCycle) ||
             !InRange(loaded.renown, 0, 1e100) || !InRange(loaded.m_ExperienceFraction, 0, 1) ||
             loaded.m_ExperienceFraction >= 1 || loaded.m_RewardCycle >= 12))
        {
            return false;
        }
        if (marker != "LEVEL_ONE_V4" && marker != "LEVEL_ONE_V5" && marker != "LEVEL_ONE_V6" &&
            marker != "LEVEL_ONE_V7")
        {
            loaded.m_RewardCycle = static_cast<unsigned>(loaded.kills % 12);
        }
        if ((marker == "LEVEL_ONE_V6" || marker == "LEVEL_ONE_V7") &&
            (!(in >> loaded.m_StageTwoSeals) || loaded.m_StageTwoSeals > 3 ||
             (!loaded.StageTwo() && loaded.m_StageTwoSeals) ||
             (loaded.m_StageTwoSeals & loaded.m_DefeatedBosses) != loaded.m_StageTwoSeals ||
             (loaded.StageTwo() && loaded.BossArenaDefeated(2) && !loaded.FinalSealOpen())))
        {
            return false;
        }
        LevelOneMap map(loaded.seed, wilderness || loaded.m_Wilderness);
        std::size_t count = 0;

        if (!(in >> count) || count > 28 + LevelOneMap::BossArenaCount)
        {
            return false;
        }

        std::set<unsigned> ids;
        unsigned activeBosses = 0;

        for (std::size_t i = 0; i < count; ++i)
        {
            Enemy enemy;

            if (!(in >> enemy.id >> enemy.x >> enemy.y >> enemy.health >> enemy.maxHealth >>
                  enemy.boss >> enemy.attackCooldown >> enemy.telegraph >> enemy.aimX >>
                  enemy.aimY) ||
                enemy.id == 0 || enemy.id >= loaded.m_NextId || !ids.insert(enemy.id).second ||
                !ValidPosition(enemy.x, enemy.y) ||
                !InRange(enemy.maxHealth, 1, loaded.StageTwo() ? 2000 : 360) ||
                !InRange(enemy.health, 0.001, enemy.maxHealth) ||
                !InRange(enemy.attackCooldown, 0, 5) || !InRange(enemy.telegraph, 0, 0.91) ||
                !ValidPosition(enemy.aimX, enemy.aimY) ||
                (enemy.boss && enemy.maxHealth != 360 &&
                 (!loaded.StageTwo() || (enemy.maxHealth != 1000 && enemy.maxHealth != 1800))) ||
                (!enemy.boss &&
                 (enemy.maxHealth > (loaded.StageTwo() ? 360 : 52) ||
                  (!loaded.StageTwo() && enemy.telegraph != 0) || enemy.telegraph > .65f)))
            {
                return false;
            }

            if (enemy.boss)
            {
                enemy.bossArena = LevelOneMap::SentinelArena;
            }

            if (hasArenas && !(in >> enemy.bossArena))
            {
                return false;
            }
            if (enemy.bossArena < -1 || enemy.bossArena >= LevelOneMap::BossArenaCount ||
                enemy.boss != (enemy.bossArena >= 0))
            {
                return false;
            }
            if (loaded.StageTwo() && enemy.boss && enemy.maxHealth != 360 &&
                enemy.maxHealth != (enemy.bossArena == 2 ? 1800.f : 1000.f))
            {
                return false;
            }
            enemy.playerHit = enemy.health < enemy.maxHealth;
            if (marker == "LEVEL_ONE_V7")
            {
                if (!(in >> enemy.toughness >> enemy.strength >> enemy.playerHit >>
                      enemy.lastHunter) ||
                    !InRange(enemy.toughness, 1, 1e9) || !InRange(enemy.strength, 1, 1e6) ||
                    enemy.lastHunter < -1 || enemy.lastHunter > 6)
                {
                    return false;
                }
                enemy.evolved = true;
            }
            if (enemy.boss)
            {
                const unsigned bit = 1u << enemy.bossArena;
                if ((activeBosses | loaded.m_DefeatedBosses) & bit)
                {
                    return false;
                }
                activeBosses |= bit;
            }

            loaded.enemies.push_back(enemy);
        }

        const unsigned expectedBosses =
            hasArenas ? AllBosses : (loaded.bossDefeated ? 0u : 1u << LevelOneMap::SentinelArena);
        if ((activeBosses | loaded.m_DefeatedBosses) != (loaded.initialized ? expectedBosses : 0) ||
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
                !ValidPosition(drop.x, drop.y) || kind < 0 ||
                kind > ((marker == "LEVEL_ONE_V5" || marker == "LEVEL_ONE_V6" ||
                         marker == "LEVEL_ONE_V7")
                            ? 4
                            : 2) ||
                !InRange(drop.value, 0, 1e100) || drop.value == 0 ||
                (kind >= 3 && std::floor(drop.value) != drop.value))
            {
                return false;
            }

            drop.kind = static_cast<DropKind>(kind);
            loaded.drops.push_back(drop);
        }

        if (!hasArenas && loaded.initialized)
        {
            if (loaded.m_NextId > MaxNextId - (LevelOneMap::BossArenaCount - 1))
            {
                return false;
            }
            if (loaded.bossDefeated)
            {
                // Credit the original clearing and open the two new encounters.
                loaded.m_DefeatedBosses = 1u << LevelOneMap::SentinelArena;
                loaded.bossDefeated = false;
            }
            for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
            {
                if (i != LevelOneMap::SentinelArena)
                {
                    loaded.AddBoss(i);
                }
            }
        }

        // Older saves may put enemies or loot where the expanded village or arenas now stand.
        loaded.FitToMap(map);
        loaded.ResetEncounters();
        loaded.m_Invulnerability = 1.f;
        *this = std::move(loaded);

        return true;
    }

private:

    void FitToMap(const LevelOneMap& map)
    {
        const auto nearest = [&](double& x, double& y, const Enemy* moving)
        {
            int bestX = LevelOneMap::HuntEast + 4, bestY = LevelOneMap::EastGateY;
            double bestDistance = (std::numeric_limits<double>::max)();
            for (int row = 0; row < LevelOneMap::Size; ++row)
            {
                for (int col = 0; col < LevelOneMap::Size; ++col)
                {
                    const double distance = DistanceSquared(x, y, col, row);
                    if (distance >= bestDistance || !map.CombatArea(col, row, .24) ||
                        !map.IsWalkable(col, row, .24) ||
                        (moving && LevelOneMap::BossArenaAt(col, row, .24) >= 0))
                    {
                        continue;
                    }
                    if (moving && std::any_of(enemies.begin(), enemies.end(),
                                              [&](const Enemy& other)
                                              {
                                                  return &other != moving &&
                                                         DistanceSquared(col, row, other.x,
                                                                         other.y) < 2.25;
                                              }))
                    {
                        continue;
                    }
                    bestDistance = distance;
                    bestX = col;
                    bestY = row;
                }
            }
            x = bestX;
            y = bestY;
        };
        for (auto& enemy : enemies)
        {
            if (!map.CombatArea(enemy.x, enemy.y, .24) ||
                !InsideCombatZone(enemy.bossArena, enemy.x, enemy.y) ||
                !map.IsWalkable(enemy.x, enemy.y, .24))
            {
                if (enemy.boss && !enemy.worldBoss)
                {
                    const auto arena = LevelOneMap::BossArena(enemy.bossArena);
                    enemy.x = arena.x;
                    enemy.y = arena.y;
                }
                else
                {
                    nearest(enemy.x, enemy.y, &enemy);
                }
            }
            enemy.aimX = enemy.x;
            enemy.aimY = enemy.y;
            CancelAttack(enemy);
        }
        for (auto& drop : drops)
        {
            if (!map.CombatArea(drop.x, drop.y))
            {
                nearest(drop.x, drop.y, nullptr);
            }
            drop.attracted = false;
        }
    }

    static constexpr unsigned AllBosses = (1u << LevelOneMap::BossArenaCount) - 1;
    static constexpr unsigned MaxNextId = 1000001 + LevelOneMap::BossArenaCount;
    unsigned m_LearnedLessons = 0;
    unsigned m_DefeatedBosses = 0;
    unsigned m_StageTwoSeals = 0;
    std::vector<Enemy> m_VisualDefeats;
    std::vector<EcologyDefeat> m_EcologyDefeats;
    float m_EcologyHealth = 1, m_EcologyDamage = 1;

    void Evolve(Enemy& enemy)
    {
        if (!StageTwo() && !enemy.worldBoss &&
            (!enemy.evolved || (enemy.health == enemy.maxHealth && !enemy.playerHit)))
        {
            enemy.toughness = (std::max)(enemy.toughness, m_EcologyHealth);
            enemy.strength = (std::max)(enemy.strength, m_EcologyDamage);
            enemy.evolved = true;
        }
    }

    unsigned AllocateEnemyId()
    {
        if (m_NextId < MaxNextId)
        {
            return m_NextId++;
        }
        unsigned id = 4;
        while (std::any_of(enemies.begin(), enemies.end(),
                           [id](const Enemy& e)
                           {
                               return e.id == id;
                           }))
        {
            ++id;
        }
        return id;
    }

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
    bool m_Wilderness = false;
    bool m_RoadEncounter = false;
    double m_ExperienceFraction = 0;
    unsigned m_RewardCycle = 0;
    RpgBuild m_Build;
    float m_SkillReduction = 0;
    bool m_Evading = false;
    float m_HurtFlash = 0;
    unsigned m_NextHit = 0;
    std::vector<HitNotice> m_Hits;
    unsigned m_RecentDefeats = 0;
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

    static bool InsideCombatZone(int arena, double x, double y)
    {
        return arena >= 0 ? LevelOneMap::InBossArena(arena, x, y)
                          : LevelOneMap::BossArenaAt(x, y) < 0;
    }

    bool CanEngage(const Enemy& enemy, int arena) const
    {
        return enemy.health > 0 && enemy.bossArena == arena &&
               (!enemy.boss || bossAwakened || enemy.worldBoss) &&
               !(StageTwo() && enemy.bossArena == 2 && !FinalSealOpen());
    }

    void ResetEncounters(int keepArena = -1)
    {
        for (auto& enemy : enemies)
        {
            if (!enemy.boss || enemy.worldBoss || enemy.bossArena == keepArena)
            {
                continue;
            }
            const auto center = LevelOneMap::BossArena(enemy.bossArena);
            if (enemy.health != enemy.maxHealth || enemy.x != center.x || enemy.y != center.y)
            {
                m_Dirty = true;
            }
            enemy.health = enemy.maxHealth;
            enemy.playerHit = false;
            enemy.lastHunter = -1;
            enemy.x = enemy.aimX = center.x;
            enemy.y = enemy.aimY = center.y;
            enemy.attackCooldown = 2;
            CancelAttack(enemy);
        }
    }

    static void CancelAttack(Enemy& enemy)
    {
        enemy.telegraph = 0;
        enemy.chargeRemaining = 0;
        enemy.pattern = BossTactics::Pattern::None;
        enemy.visualAttack = -1;
        if (enemy.boss)
        {
            enemy.attackCooldown = (std::min)(enemy.attackCooldown, BossAttackTiming::Cooldown -
                                                                        BossAttackTiming::Recovery);
        }
    }

    bool StraightPath(double x, double y, double targetX, double targetY, const LevelOneMap& map,
                      double radius, int arena) const
    {
        const double length = std::sqrt(DistanceSquared(x, y, targetX, targetY));
        const int steps = (std::max)(1, static_cast<int>(std::ceil(length / 0.15)));

        for (int i = 1; i <= steps; ++i)
        {
            const double fraction = static_cast<double>(i) / steps;
            const double pointX = x + (targetX - x) * fraction;
            const double pointY = y + (targetY - y) * fraction;

            if (!map.CombatArea(pointX, pointY, radius) ||
                !InsideCombatZone(arena, pointX, pointY) || !map.IsWalkable(pointX, pointY, radius))
            {
                return false;
            }
        }

        return true;
    }

    void AddBoss(int arena)
    {
        const auto center = LevelOneMap::BossArena(arena);
        Enemy boss;
        boss.id = AllocateEnemyId();
        boss.x = boss.aimX = center.x;
        boss.y = boss.aimY = center.y;
        boss.health = boss.maxHealth = StageTwo() ? (arena == 2 ? 1800.f : 1000.f) : 360.f;
        boss.boss = true;
        boss.bossArena = arena;
        boss.attackCooldown = 2;
        Evolve(boss);
        enemies.push_back(boss);
    }

    void Initialize(const LevelOneMap& map)
    {
        m_Random = seed;
        enemies.clear();
        drops.clear();
        projectiles.clear();
        m_NextId = 1;

        for (int arena = 0; arena < LevelOneMap::BossArenaCount; ++arena)
        {
            AddBoss(arena);
        }

        const int firstX[3] = {LevelOneMap::HuntEast + 4, LevelOneMap::SouthGateX,
                               LevelOneMap::HuntEast + 5};
        const int firstY[3] = {LevelOneMap::EastGateY, LevelOneMap::HuntSouth + 4, 15};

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
        if (!map.CombatArea(x, y, .3) || !map.IsWalkable(x, y, 0.3) ||
            LevelOneMap::BossArenaAt(x, y, .3) >= 0)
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
        Enemy enemy;
        enemy.id = AllocateEnemyId();
        enemy.x = enemy.aimX = x;
        enemy.y = enemy.aimY = y;
        enemy.maxHealth = 36.f + static_cast<float>((NextRandom() >> 16) % 3) * 8.f;
        if (StageTwo())
        {
            enemy.maxHealth = enemy.id % 3 == 2 ? 360.f : 210.f;
        }
        enemy.health = enemy.maxHealth;
        Evolve(enemy);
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
            const int x = 3 + static_cast<int>((NextRandom() >> 16) % (LevelOneMap::Size - 6));
            const int y = 3 + static_cast<int>((NextRandom() >> 16) % (LevelOneMap::Size - 6));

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
            targetY >= LevelOneMap::Size || !map.CombatArea(targetX, targetY, .24) ||
            LevelOneMap::BossArenaAt(targetX, targetY) >= 0 ||
            !map.IsWalkable(targetX, targetY, 0.24))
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

                if (m_Distance[index] < 0 && map.CombatArea(x, y, .24) &&
                    LevelOneMap::BossArenaAt(x, y) < 0 && map.IsWalkable(x, y, 0.24))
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

        if (!StraightPath(enemy.x, enemy.y, playerX, playerY, map, 0.24, enemy.bossArena))
        {
            if (enemy.boss && !enemy.worldBoss)
            {
                return;
            }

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

        if (map.CombatArea(nextX, enemy.y, .24) &&
            InsideCombatZone(enemy.bossArena, nextX, enemy.y) &&
            map.IsWalkable(nextX, enemy.y, 0.24))
        {
            enemy.x = nextX;
        }

        if (map.CombatArea(enemy.x, nextY, .24) &&
            InsideCombatZone(enemy.bossArena, enemy.x, nextY) &&
            map.IsWalkable(enemy.x, nextY, 0.24))
        {
            enemy.y = nextY;
        }
    }

    bool EnemyGround(const Enemy& enemy, double x, double y, const LevelOneMap& map) const
    {
        return map.CombatArea(x, y, .24) && InsideCombatZone(enemy.bossArena, x, y) &&
               map.IsWalkable(x, y, .24);
    }

    void SeparateEnemies(float dt, const LevelOneMap& map)
    {
        for (std::size_t i = 0; i < enemies.size(); ++i)
        {
            for (std::size_t j = i + 1; j < enemies.size(); ++j)
            {
                auto& a = enemies[i];
                auto& b = enemies[j];
                if (a.bossArena != b.bossArena || a.health <= 0 || b.health <= 0)
                {
                    continue;
                }
                double dx = b.x - a.x, dy = b.y - a.y;
                double distance = std::hypot(dx, dy);
                if (distance >= .8)
                {
                    continue;
                }
                if (distance < .0001)
                {
                    dx = a.id < b.id ? 1 : -1;
                    dy = 0;
                    distance = 1;
                }
                const double step = (.8 - std::hypot(b.x - a.x, b.y - a.y)) * .5;
                const double push = (std::min)(step, 3.0 * dt);
                dx = dx / distance * push;
                dy = dy / distance * push;
                if (EnemyGround(a, a.x - dx, a.y - dy, map))
                {
                    a.x -= dx;
                    a.y -= dy;
                }
                if (EnemyGround(b, b.x + dx, b.y + dy, map))
                {
                    b.x += dx;
                    b.y += dy;
                }
            }
        }
    }

    void UpdateBoss(Enemy& enemy, float dt, double playerX, double playerY, const LevelOneMap& map)
    {
        using Pattern = BossTactics::Pattern;
        if (enemy.telegraph > 0)
        {
            if (enemy.pattern == Pattern::None)
            {
                enemy.pattern = BossTactics::Legacy(StageTwo(), enemy.bossArena);
            }
            enemy.telegraph = (std::max)(0.f, enemy.telegraph - dt);
            if (enemy.telegraph <= 0)
            {
                FireBossAttack(enemy, map);
                enemy.attackCooldown = BossAttackTiming::Cooldown;
                m_Dirty = true;
            }
            return;
        }
        if (enemy.chargeRemaining > 0)
        {
            const double dx = enemy.aimX - enemy.x, dy = enemy.aimY - enemy.y;
            const double length = std::hypot(dx, dy);
            const double step = (std::min)(length, 9.0 * dt);
            if (length > .01)
            {
                const double nx = enemy.x + dx / length * step, ny = enemy.y + dy / length * step;
                if (StraightPath(enemy.x, enemy.y, nx, ny, map, .24, enemy.bossArena))
                {
                    double fraction = 0;
                    if (SegmentDistanceSquared(playerX, playerY, enemy.x, enemy.y, nx, ny,
                                               fraction) < .64)
                    {
                        HurtPlayer((StageTwo() ? 32.f : 24.f) * enemy.strength, playerX, playerY);
                    }
                    enemy.x = nx;
                    enemy.y = ny;
                }
                else
                {
                    enemy.chargeRemaining = 0;
                }
            }
            else
            {
                enemy.chargeRemaining = 0;
            }
            enemy.chargeRemaining = (std::max)(0.f, enemy.chargeRemaining - dt);
            return;
        }
        // Recovery is a readable punish window; no locomotion or new attack during it.
        if (enemy.attackCooldown > BossAttackTiming::Cooldown - BossAttackTiming::Recovery)
        {
            return;
        }
        const double dx = playerX - enemy.x, dy = playerY - enemy.y;
        const double distance = std::hypot(dx, dy);
        if (distance > 14)
        {
            return;
        }
        if (enemy.attackCooldown <= 0 &&
            StraightPath(enemy.x, enemy.y, playerX, playerY, map, .08, enemy.bossArena))
        {
            enemy.pattern = BossTactics::Select(StageTwo(), enemy.bossArena,
                                                enemy.health <= enemy.maxHealth * .5f, distance,
                                                enemy.attackTurn);
            if (enemy.worldBoss)
            {
                const Pattern cycle[] = {Pattern::Charge, Pattern::Ring,  Pattern::Roots,
                                         Pattern::Volley, Pattern::Sweep, Pattern::Ring};
                enemy.pattern = cycle[enemy.attackTurn % 6];
            }
            enemy.attackTurn = (enemy.attackTurn + 1) % 6;
            enemy.aimX = playerX;
            enemy.aimY = playerY;
            enemy.telegraph = BossAttackTiming::Windup;
            enemy.visualAttack = 0;
            m_Dirty = true;
            return;
        }
        const double preferred = enemy.bossArena == 1 ? 4.6 : 2.4;
        if (distance > preferred + .6)
        {
            MoveEnemy(enemy, dt, playerX, playerY, map);
        }
        else if (distance > .01)
        {
            const double side = enemy.attackTurn % 2 ? 1 : -1;
            const bool retreat = enemy.bossArena == 1 && distance < 2.8;
            const double nx = enemy.x + (retreat ? -dx : -dy * side) / distance * dt * .85;
            const double ny = enemy.y + (retreat ? -dy : dx * side) / distance * dt * .85;
            if (EnemyGround(enemy, nx, ny, map))
            {
                enemy.x = nx;
                enemy.y = ny;
            }
        }
    }

    void UpdateEnemies(float dt, double playerX, double playerY, int playerArena,
                       const LevelOneMap& map)
    {
        for (Enemy& enemy : enemies)
        {
            enemy.visualHit = (std::max)(0.f, enemy.visualHit - dt);
            if (enemy.visualAttack >= 0)
            {
                enemy.visualAttack += dt;
                if (enemy.visualAttack > 2)
                {
                    enemy.visualAttack = -1;
                }
            }
            if (!CanEngage(enemy, playerArena))
            {
                CancelAttack(enemy);
                continue;
            }
            enemy.attackCooldown = (std::max)(0.f, enemy.attackCooldown - dt);
            if (enemy.boss)
            {
                UpdateBoss(enemy, dt, playerX, playerY, map);
                continue;
            }
            const double distance = std::hypot(enemy.x - playerX, enemy.y - playerY);
            if (enemy.telegraph > 0)
            {
                enemy.telegraph = (std::max)(0.f, enemy.telegraph - dt);
                if (enemy.telegraph <= 0)
                {
                    if (enemy.id % 3 == 1)
                    {
                        const double angle = std::atan2(enemy.aimY - enemy.y, enemy.aimX - enemy.x);
                        for (int i = -1; i <= 1; ++i)
                        {
                            AddProjectile(enemy.x, enemy.y, std::cos(angle + i * .16),
                                          std::sin(angle + i * .16), 7, 14, 24 * enemy.strength,
                                          true, enemy.bossArena);
                        }
                    }
                    else if (enemy.id % 3 == 0)
                    {
                        enemy.chargeRemaining = .28f;
                    }
                    else if (distance < 1.7)
                    {
                        HurtPlayer(24.f * enemy.strength, playerX, playerY);
                    }
                    enemy.attackCooldown = 2.4f;
                }
                continue;
            }
            if (StageTwo() && enemy.chargeRemaining > 0)
            {
                const double dx = enemy.aimX - enemy.x, dy = enemy.aimY - enemy.y;
                const double length = std::hypot(dx, dy);
                const double step = (std::min)(length, 9.0 * dt);
                if (length > .001)
                {
                    const double nx = enemy.x + dx / length * step,
                                 ny = enemy.y + dy / length * step;
                    if (EnemyGround(enemy, nx, ny, map))
                    {
                        double fraction = 0;
                        if (SegmentDistanceSquared(playerX, playerY, enemy.x, enemy.y, nx, ny,
                                                   fraction) < .55)
                        {
                            HurtPlayer(22.f * enemy.strength, playerX, playerY);
                        }
                        enemy.x = nx;
                        enemy.y = ny;
                    }
                }
                enemy.chargeRemaining = (std::max)(0.f, enemy.chargeRemaining - dt);
                continue;
            }
            if (distance > 11)
            {
                continue;
            }
            if (StageTwo() && enemy.attackCooldown <= 0 &&
                distance < (enemy.id % 3 == 1 ? 9 : 2.0) &&
                StraightPath(enemy.x, enemy.y, playerX, playerY, map, .08, playerArena))
            {
                enemy.aimX = playerX;
                enemy.aimY = playerY;
                enemy.telegraph = .65f;
                enemy.visualAttack = 0;
                m_Dirty = true;
                continue;
            }
            const double approach = StageTwo() ? (enemy.id % 3 == 1 ? 7.0 : 1.2) : .65;
            if (distance > approach)
            {
                MoveEnemy(enemy, dt, playerX, playerY, map);
            }
            if (!StageTwo() && distance < .75 && enemy.attackCooldown <= 0)
            {
                HurtPlayer(9.f * enemy.strength, playerX, playerY);
                enemy.attackCooldown = .9f;
            }
        }
    }

    const Enemy* NearestTarget(double playerX, double playerY, int playerArena,
                               const LevelOneMap& map) const
    {
        const Enemy* target = nullptr;
        double closest = AttackRange() * AttackRange();

        for (const Enemy& enemy : enemies)
        {
            if (!CanEngage(enemy, playerArena))
            {
                continue;
            }

            const double distance = DistanceSquared(enemy.x, enemy.y, playerX, playerY);

            if (distance <= closest &&
                StraightPath(playerX, playerY, enemy.x, enemy.y, map, 0.08, playerArena))
            {
                target = &enemy;
                closest = distance;
            }
        }
        return target;
    }

    bool ReclaimTarget(const Enemy& enemy, double x, double y, int arena,
                       const LevelOneMap& map) const
    {
        return CanEngage(enemy, arena) &&
               DistanceSquared(enemy.x, enemy.y, x, y) <=
                   PlayerSkills::ReclaimRadius() * PlayerSkills::ReclaimRadius() &&
               StraightPath(x, y, enemy.x, enemy.y, map, .08, arena);
    }

    void FireAtNearestEnemy(double playerX, double playerY, int playerArena, const LevelOneMap& map)
    {
        if (m_FireTimer > 0 || PlayerDead())
        {
            return;
        }
        const Enemy* target = NearestTarget(playerX, playerY, playerArena, map);

        if (!target)
        {
            return;
        }

        const double distance = std::hypot(target->x - playerX, target->y - playerY);
        const double dx = distance > 0.001 ? (target->x - playerX) / distance : 1;
        const double dy = distance > 0.001 ? (target->y - playerY) / distance : 0;
        AddProjectile(playerX, playerY, dx, dy, 16, AttackRange(), Damage(), false, playerArena);
        m_FireTimer = FireCooldown();
        Learn(Lesson::AutoAim);
    }

    void AddProjectile(double x, double y, double dx, double dy, double speed, float range,
                       float damage, bool hostile, int arena, bool skill = false, int worldBoss = 0)
    {
        Projectile shot;
        shot.x = x;
        shot.y = y;
        shot.vx = dx * speed;
        shot.vy = dy * speed;
        shot.remaining = range;
        shot.damage = damage;
        shot.hostile = hostile;
        shot.arena = arena;
        shot.focus = m_Build.focus;
        shot.skill = skill;
        shot.worldBoss = worldBoss;
        projectiles.push_back(shot);
    }

    void FireBossAttack(Enemy& boss, const LevelOneMap& map)
    {
        using Pattern = BossTactics::Pattern;
        const double angle = std::atan2(boss.aimY - boss.y, boss.aimX - boss.x);
        if (boss.pattern == Pattern::Charge)
        {
            boss.chargeRemaining = .35f;
        }
        else if (boss.pattern == Pattern::Volley || boss.pattern == Pattern::Ring)
        {
            const bool ring = boss.pattern == Pattern::Ring;
            const int count = ring ? 12 : 5;
            for (int i = 0; i < count; ++i)
            {
                const double direction =
                    ring ? angle + i * 6.283185307 / count : angle + (i - 2) * .18;
                AddProjectile(boss.x, boss.y, std::cos(direction), std::sin(direction),
                              ring ? 4.2 : 5.5, 15, (ring ? 22.f : 20.f) * boss.strength, true,
                              boss.bossArena, false, boss.worldBoss);
            }
        }
        else
        {
            const bool sweep = boss.pattern == Pattern::Sweep;
            const double dx[] = {0, -1.6, 1.6}, dy[] = {0, 1.2, -1.2};
            for (int i = 0; i < (sweep ? 1 : 3); ++i)
            {
                Projectile hazard;
                hazard.x = sweep ? boss.x : boss.aimX + dx[i];
                hazard.y = sweep ? boss.y : boss.aimY + dy[i];
                if (!EnemyGround(boss, hazard.x, hazard.y, map))
                {
                    continue;
                }
                hazard.remaining = sweep ? .6f : 2.f;
                hazard.warning = sweep ? .12f : .55f;
                hazard.radius = sweep ? 2.1f : .85f;
                hazard.damage = (sweep ? 28.f : 18.f) * boss.strength;
                hazard.arena = boss.bossArena;
                hazard.worldBoss = boss.worldBoss;
                hazard.hostile = hazard.hazard = true;
                projectiles.push_back(hazard);
            }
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

    void UpdateProjectiles(float dt, double playerX, double playerY, int playerArena,
                           const LevelOneMap& map)
    {
        for (Projectile& shot : projectiles)
        {
            if (shot.hazard)
            {
                shot.remaining -= dt;
                shot.warning -= dt;
                if (shot.arena != playerArena)
                {
                    shot.remaining = 0;
                }
                else if (shot.remaining > 0 && shot.warning <= 0 &&
                         DistanceSquared(playerX, playerY, shot.x, shot.y) <=
                             shot.radius * shot.radius)
                {
                    HurtPlayer(shot.damage, playerX, playerY);
                }
                continue;
            }
            const double speed = std::sqrt(shot.vx * shot.vx + shot.vy * shot.vy);
            const double length = (std::min)(static_cast<double>(shot.remaining), speed * dt);
            const double nextX = shot.x + shot.vx / speed * length;
            const double nextY = shot.y + shot.vy / speed * length;

            if (shot.arena != playerArena ||
                !StraightPath(shot.x, shot.y, nextX, nextY, map, 0.08, shot.arena))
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
                    if (!CanEngage(enemy, shot.arena))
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
                    ApplyEnemyDamage(*hit, shot.damage, shot.x, shot.y);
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

    float ApplyEnemyDamage(Enemy& enemy, float damage, double sourceX, double sourceY,
                           bool player = true)
    {
        enemy.playerHit = enemy.playerHit || player;
        if (player)
        {
            enemy.lastHunter = -1;
        }
        damage /= enemy.toughness;
        if (StageTwo() && (enemy.boss ? enemy.bossArena == 2 : enemy.id % 3 == 2) &&
            Guarding(enemy))
        {
            const double ax = enemy.aimX - enemy.x, ay = enemy.aimY - enemy.y;
            const double px = sourceX - enemy.x, py = sourceY - enemy.y;
            if (ax * px + ay * py > .5 * std::hypot(ax, ay) * std::hypot(px, py))
            {
                damage *= .35f;
            }
        }
        enemy.visualHit = .4f;
        const float before = enemy.health;
        enemy.health = (std::max)(0.f, before - damage);
        // Avoid positive float residue below the minimum HP accepted by the save reader.
        if (enemy.health < .001f)
        {
            enemy.health = 0;
        }
        const float dealt = before - enemy.health;
        RecordHit(enemy.x, enemy.y, dealt * enemy.toughness, false);
        return dealt * enemy.toughness;
    }

    void RecordHit(double x, double y, float damage, bool player)
    {
        if (damage <= 0)
        {
            return;
        }
        if (m_Hits.size() >= 32)
        {
            m_Hits.erase(m_Hits.begin());
        }
        m_Hits.push_back({++m_NextHit, x, y, damage, .75f, player});
    }

    void HurtPlayer(float damage, double x, double y)
    {
        if (m_Invulnerability > 0 || m_Evading || PlayerDead())
        {
            return;
        }

        const float mitigation = (std::min)(.3f, .01f * m_Build.vitality);
        const float before = health;
        health = (std::max)(0.f, health - damage * (1 - mitigation) * (1 - m_SkillReduction));
        RecordHit(x, y, before - health, true);
        m_HurtFlash = .22f;
        m_Invulnerability = 0.7f;
        m_Dirty = true;
    }

    void AddDrop(double x, double y, DropKind kind, double value)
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
                nearest->value += value;
                return;
            }
            // With five kinds and 512 piles, two existing piles necessarily share a kind.
            for (std::size_t i = 1; i < drops.size(); ++i)
            {
                const auto same = std::find_if(drops.begin(), drops.begin() + i,
                                               [&](const Drop& drop)
                                               {
                                                   return drop.kind == drops[i].kind;
                                               });
                if (same != drops.begin() + i)
                {
                    same->value += drops[i].value;
                    drops.erase(drops.begin() + i);
                    break;
                }
            }
        }

        Drop drop;
        drop.x = (std::max)(-.49, (std::min)(x, LevelOneMap::Size - .51));
        drop.y = (std::max)(-.49, (std::min)(y, LevelOneMap::Size - .51));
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

            if (m_RoadEncounter)
            {
                m_EcologyDefeats.push_back(
                    {enemy.id % 3, 0, enemy.lastHunter, enemy.playerHit, false, enemy.x, enemy.y});
                if (m_VisualDefeats.size() < 3)
                {
                    m_VisualDefeats.push_back(enemy);
                }
                m_Dirty = true;
                continue;
            }
            if (!StageTwo())
            {
                m_EcologyDefeats.push_back({enemy.id % 3, enemy.worldBoss, enemy.lastHunter,
                                            enemy.playerHit, !enemy.boss, enemy.x, enemy.y});
            }
            if (enemy.lastHunter >= 0 && !enemy.playerHit)
            {
                m_Dirty = true;
                continue;
            }

            if (StageTwo())
            {
                if (m_VisualDefeats.size() >= 32)
                {
                    m_VisualDefeats.erase(m_VisualDefeats.begin());
                }
                m_VisualDefeats.push_back(enemy);
            }
            if (enemy.boss)
            {
                if (!enemy.worldBoss)
                {
                    m_DefeatedBosses |= 1u << enemy.bossArena;
                    bossDefeated = m_DefeatedBosses == AllBosses;
                    if (bossDefeated)
                    {
                        Learn(Lesson::Boss);
                    }
                }
                AddDrop(enemy.x, enemy.y, DropKind::Soulstone, StageTwo() ? 300 : 150);
                AddDrop(enemy.x + 0.25, enemy.y, DropKind::Weapon, 3);
                AddDrop(enemy.x, enemy.y + 0.25, DropKind::Health, 100);
                AddDrop(enemy.x - .25, enemy.y, DropKind::Essence, 3);
            }
            else
            {
                kills = (std::min)(1000000, kills + 1);
                ++m_RecentDefeats;
                m_RewardCycle = (m_RewardCycle + 1) % 12;
                bossAwakened = kills >= BossKillsRequired();
                AddDrop(enemy.x, enemy.y, DropKind::Soulstone, StageTwo() ? 36 : 18);
                AddDrop(enemy.x - .15, enemy.y, DropKind::Herb, 1);
                if (m_RewardCycle % 2 == 0)
                {
                    AddDrop(enemy.x, enemy.y - .15, DropKind::Essence, 1);
                }

                if (m_RewardCycle % 3 == 0)
                {
                    AddDrop(enemy.x, enemy.y + 0.15, DropKind::Health, 30);
                }

                if (m_RewardCycle % 4 == 0)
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

    void AddExperience(double amount)
    {
        amount += m_ExperienceFraction;
        m_ExperienceFraction = 0;
        while (level < 50 && amount >= ExperienceNeeded() - experience)
        {
            amount -= ExperienceNeeded() - experience;
            experience = 0;
            ++level;
            Learn(Lesson::LevelUp);
            health = (std::min)(MaxHealth(), health + 28.f);
        }

        if (level == 50)
        {
            renown += amount + experience;
            experience = 0;
        }
        else
        {
            experience += static_cast<int>(amount);
            m_ExperienceFraction = amount - std::floor(amount);
        }

        m_Dirty = true;
    }

    void UpdateDrops(float dt, double playerX, double playerY, const LevelOneMap& map,
                     RpgProgress* rpg)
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
                const double nextX = drop.x + (playerX - drop.x) / distance * step;
                const double nextY = drop.y + (playerY - drop.y) / distance * step;
                if (!map.CombatArea(nextX, nextY))
                {
                    drop.attracted = false;
                    continue;
                }
                drop.x = nextX;
                drop.y = nextY;
            }

            if (distance - step > 0.45)
            {
                continue;
            }

            switch (drop.kind)
            {
            case DropKind::Soulstone:
                Learn(Lesson::Soulstone);
                AddExperience(drop.value);
                if (m_Build.focus == FocusKind::Spirit)
                {
                    Heal(drop.value * .1);
                }
                break;

            case DropKind::Herb:
            case DropKind::Essence:
                if (rpg)
                {
                    const unsigned material = drop.kind == DropKind::Herb ? 0 : 1;
                    const double accepted = rpg->StoreMaterial(material, drop.value);
                    drop.value -= accepted;
                    m_Dirty = m_Dirty || accepted > 0;
                }
                continue;

            case DropKind::Health:
            {
                Learn(Lesson::Healing);
                const double healed =
                    (std::min)(static_cast<double>(MaxHealth() - health), drop.value);
                health += static_cast<float>(healed);
                drop.value -= healed;
                m_Dirty = true;
                continue;
            }
            break;

            case DropKind::Weapon:
            {
                const int accepted =
                    static_cast<int>((std::min)(static_cast<double>(20 - weaponRank), drop.value));
                weaponRank += accepted;
                if (accepted > 0)
                {
                    Learn(Lesson::WeaponUpgrade);
                }

                if (drop.value > accepted)
                {
                    AddExperience((drop.value - accepted) * 12);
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
