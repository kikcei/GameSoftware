#pragma once
#include "Renderer.h"
#include "LegacyState.h"
#include "LevelOneMap.h"
#include "SceneGraph.h"
#include "WorldMonitoring.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <cstdint>
#include <map>
#include <sstream>
#include <vector>

// Prototype-only world rules and art. No lore or exchange mechanic is finalized here.
class Prototype
{
    enum Kind
    {
        Ground,
        Tree,
        Grave,
        House,
        Altar,
        Crystal
    };

    struct Tile
    {
        Kind kind = Ground;
        float tint = 0;
        bool road = false;
        int village = -1;
    };

    using Key = std::pair<std::int64_t, std::int64_t>;
    using Chunk = std::array<Tile, 256>;
    std::map<Key, Chunk> chunks;
    std::int64_t chunkX = 0, chunkY = 0;
    double localX = 8, localY = 11;
    float zoom = 1, time = 0;
    bool grid = false;
    bool showRange = true;
    int width = 1280, height = 800;

    struct SpriteAppearance
    {
        Kind kind;
        bool player;
        int successor = -1;
        int enemy = -1;
        int resident = -1;
    };

    SceneGraph scene;
    using FrameClock = std::chrono::steady_clock;
    FrameClock::time_point fpsSampleStart;
    unsigned fpsFrameCount = 0;
    bool fpsStarted = false;
    std::string fpsLabel = "프레임: --";
    std::uint64_t nextVisualId = 0;
    LegacyState legacy;
    Models::Repository* modelAssets = nullptr;
    double modelClock = 0;
    Monitoring::Publisher monitoring;
    bool showVillageMap = false;
    bool terrainInvalidated = false;
    LevelOneMap farmingMap;
    float sampleTimer = 0, saveTimer = 0, deathHold = 0, rebirthGlow = 0, noticeTimer = 10;
    bool deathLatch = false, showJournal = false;
    int selected = -1;
    int selectedResident = -1;
    std::string notice = "캠프 밖으로 나가 보세요. 사거리 안의 적을 자동으로 조준하고 공격합니다.";

    double WorldX() const
    {
        return static_cast<double>(chunkX) * 16 + localX;
    }

    double WorldY() const
    {
        return static_cast<double>(chunkY) * 16 + localY;
    }

    static std::string VillageId(std::int64_t x, std::int64_t y)
    {
        return VillageSociety::Id(
            VillageSociety::At(static_cast<double>(x) * 16 + 8, static_cast<double>(y) * 16 + 8));
    }

    void PublishMonitoring()
    {
        if (!monitoring.Due())
        {
            return;
        }
        Monitoring::Snapshot snapshot;
        snapshot.playerX = WorldX();
        snapshot.playerY = WorldY();
        snapshot.playerHealth = legacy.combat.health;
        snapshot.playerLevel = legacy.combat.level;
        snapshot.kills = legacy.combat.kills;
        snapshot.farmingLessons = legacy.combat.LearnedLessons();
        snapshot.bossAwakened = legacy.combat.bossAwakened;
        snapshot.bossDefeated = legacy.combat.bossDefeated;
        snapshot.chunks = chunks.size();
        const auto& society = legacy.society;
        snapshot.lettersSent = society.lettersSent;
        snapshot.lettersDelivered = society.lettersDelivered;
        snapshot.conversations = society.conversations;
        snapshot.migrations = society.migrations;
        for (int i = 0; i < VillageSociety::VillageCount; ++i)
        {
            const auto center = VillageSociety::Center(i);
            Monitoring::Village village;
            village.id = VillageSociety::Id(i);
            village.name = VillageSociety::Name(i);
            village.kind = "settlement";
            village.x = center.x;
            village.y = center.y;
            village.chunkX = static_cast<std::int64_t>(std::floor(center.x / 16));
            village.chunkY = static_cast<std::int64_t>(std::floor(center.y / 16));
            village.residents = society.Population(i);
            village.npcCount = village.residents;
            village.incoming = society.Reserved(i);
            village.departing = society.Departing(i);
            village.houses = VillageSociety::LotsPerVillage;
            const auto& local = society.boards[i][i];
            village.safety = local.safety;
            village.trade = local.trade;
            village.arcane = local.arcane;
            village.atmosphere =
                local.safety < 45 ? "fearful" : (local.trade > 75 ? "celebrating" : "calm");
            for (const auto& chunk : chunks)
            {
                const double left = static_cast<double>(chunk.first.first) * 16;
                const double top = static_cast<double>(chunk.first.second) * 16;
                if (left <= center.x + VillageSociety::HalfSize &&
                    left + 15 >= center.x - VillageSociety::HalfSize &&
                    top <= center.y + VillageSociety::HalfSize &&
                    top + 15 >= center.y - VillageSociety::HalfSize)
                {
                    village.loaded = true;
                    break;
                }
            }
            snapshot.villages.push_back(std::move(village));
            for (int lot = 0; lot < VillageSociety::LotsPerVillage; ++lot)
            {
                const auto position = VillageSociety::House(i, lot);
                Monitoring::Home home;
                home.id = VillageSociety::HomeId(i, lot);
                home.villageId = VillageSociety::Id(i);
                home.x = position.x;
                home.y = position.y;
                const int owner = society.Owner(i, lot);
                if (owner >= 0)
                {
                    home.ownerId = VillageSociety::ResidentId(society.residents[owner].id);
                }
                snapshot.homes.push_back(std::move(home));
            }
            for (int origin = 0; origin < VillageSociety::VillageCount; ++origin)
            {
                const auto& report = society.boards[i][origin];
                if (report.version)
                {
                    snapshot.news.push_back({VillageSociety::Id(i), VillageSociety::Id(origin),
                                             VillageSociety::Headline(report), report.version,
                                             report.rumor});
                }
            }
        }
        snapshot.npcs.reserve(society.residents.size() + legacy.people.size());
        for (const auto& resident : society.residents)
        {
            const auto home = VillageSociety::House(resident.village, resident.lot);
            Monitoring::Npc npc;
            npc.id = VillageSociety::ResidentId(resident.id);
            npc.name = VillageSociety::ResidentName(resident);
            npc.villageId = npc.homeVillageId = VillageSociety::Id(resident.village);
            npc.locationVillageId =
                VillageSociety::Id(VillageSociety::At(resident.position.x, resident.position.y));
            npc.role = resident.courier ? "courier" : "resident";
            npc.mood = "CALM";
            npc.trait = VillageSociety::Personality(resident.personality);
            npc.state = VillageSociety::StateCode(resident.state);
            npc.x = resident.position.x;
            npc.y = resident.position.y;
            npc.chunkX = static_cast<std::int64_t>(std::floor(npc.x / 16));
            npc.chunkY = static_cast<std::int64_t>(std::floor(npc.y / 16));
            npc.homeX = home.x;
            npc.homeY = home.y;
            npc.homeId = VillageSociety::HomeId(resident.village, resident.lot);
            npc.destinationVillageId = VillageSociety::Id(resident.destination);
            npc.knownVillages = VillageSociety::KnownVillages(resident);
            npc.waypoint = resident.waypoint;
            snapshot.npcs.push_back(std::move(npc));
            if (resident.state == VillageSociety::State::Migrating)
            {
                snapshot
                    .homes[resident.destination * VillageSociety::LotsPerVillage +
                           resident.reservedLot]
                    .reservedBy = VillageSociety::ResidentId(resident.id);
            }
            if (resident.state == VillageSociety::State::CourierOut ||
                resident.state == VillageSociety::State::CourierBack)
            {
                const bool returning = resident.state == VillageSociety::State::CourierBack;
                Monitoring::Letter letter;
                letter.courierId = VillageSociety::ResidentId(resident.id);
                letter.fromVillageId =
                    VillageSociety::Id(returning ? resident.destination : resident.village);
                letter.toVillageId =
                    VillageSociety::Id(returning ? resident.village : resident.destination);
                letter.x = resident.position.x;
                letter.y = resident.position.y;
                letter.returning = returning;
                for (int report = 0; report < VillageSociety::VillageCount; ++report)
                {
                    letter.reportVersions[report] = resident.letter[report].version;
                }
                snapshot.letters.push_back(std::move(letter));
            }
        }
        for (std::size_t i = 0; i < legacy.people.size(); ++i)
        {
            const auto& person = legacy.people[i];
            const auto& p = person.position;
            Monitoring::Npc npc;
            npc.id = "successor/" + std::to_string(i);
            npc.name = "전승 여행자 " + std::to_string(i + 1);
            npc.role = "successor";
            npc.chunkX = p.cx;
            npc.chunkY = p.cy;
            npc.x = static_cast<double>(p.cx) * 16 + p.x;
            npc.y = static_cast<double>(p.cy) * 16 + p.y;
            const int village = static_cast<int>(i % VillageSociety::VillageCount);
            const auto house = VillageSociety::SuccessorHouse(i);
            npc.villageId = npc.homeVillageId = VillageSociety::Id(village);
            npc.locationVillageId = VillageSociety::Id(VillageSociety::At(npc.x, npc.y));
            npc.homeId = VillageSociety::SuccessorHomeId(i);
            npc.homeX = house.x;
            npc.homeY = house.y;
            ++snapshot.villages[village].npcCount;
            ++snapshot.villages[village].houses;
            snapshot.homes.push_back({npc.homeId, npc.homeVillageId, npc.id, "", house.x, house.y});
            npc.mood = LegacyState::Mood(person.life.mood);
            npc.trait = LegacyState::Trait(person.life);
            const bool nearby = std::abs(p.cx - chunkX) <= 3 && std::abs(p.cy - chunkY) <= 3;
            npc.state =
                !nearby ? "dormant" : (person.life.trail.size() >= 2 ? "traveling" : "idle");
            npc.inheritedSeconds = person.life.seconds;
            npc.distance = person.life.distance;
            npc.gathered = person.life.gathered;
            npc.waypoint = person.waypoint;
            snapshot.npcs.push_back(std::move(npc));
        }
        for (const auto& enemy : legacy.combat.enemies)
        {
            if (enemy.health <= 0)
            {
                continue;
            }
            const int village = VillageSociety::At(enemy.x, enemy.y);
            if (village >= 0)
            {
                ++snapshot.villages[village].mobCount;
                snapshot.villages[village].atmosphere = "threatened";
            }
            Monitoring::Mob mob;
            mob.id = enemy.id;
            mob.x = enemy.x;
            mob.y = enemy.y;
            mob.health = enemy.health;
            mob.maxHealth = enemy.maxHealth;
            mob.boss = enemy.boss;
            mob.state = enemy.telegraph > 0 ? "telegraph" : "active";
            snapshot.mobs.push_back(std::move(mob));
        }
        monitoring.Submit(std::move(snapshot));
    }

    Point ProjectWorld(double x, double y) const
    {
        return Project(x - static_cast<double>(chunkX) * 16, y - static_cast<double>(chunkY) * 16);
    }

    LifePosition PlayerPosition() const
    {
        LifePosition p;
        p.cx = chunkX;
        p.cy = chunkY;
        p.x = localX;
        p.y = localY;

        return p;
    }

    void Notice(const std::string& text)
    {
        notice = text;
        noticeTimer = 7;
    }

    void Sample()
    {
        legacy.current.trail.push_back(PlayerPosition());

        if (legacy.current.trail.size() > 64)
        {
            legacy.current.trail.erase(legacy.current.trail.begin());
        }
    }

    void PassOn()
    {
        if (!legacy.CanSave())
        {
            Notice("전승하기 전에 저장 오류를 해결해 주세요.");

            return;
        }

        if (legacy.people.size() >= 100000)
        {
            Notice("시제품의 기록 한도에 도달했습니다. 기존 전승 기록은 보존됩니다.");

            return;
        }

        Sample();
        Successor npc;
        npc.position = PlayerPosition();
        npc.life = legacy.current;
        npc.waypoint = npc.life.trail.size() - 1;
        legacy.people.push_back(npc);
        // A newly inherited life also adds a home and, when needed, an access street.
        // Invalidate retained terrain so an already loaded ward receives the new plot.
        terrainInvalidated = true;
        selectedResident = -1;
        monitoring.Record("life_inherited", "하나의 죽음이 새로운 전승 생명을 만들었습니다.",
                          VillageId(npc.position.cx, npc.position.cy),
                          "successor/" + std::to_string(legacy.people.size() - 1));
        selected = static_cast<int>(legacy.people.size() - 1);
        showJournal = true;
        legacy.current = LifeRecord();
        // A new life begins in the connected safe camp; earned growth is retained.
        chunkX = chunkY = 0;
        localX = 8;
        localY = 11;
        legacy.combat.Respawn();

        sampleTimer = 0;
        Sample();
        rebirthGlow = 3;
        Notice("사망한 자리에 새 생명이 남았습니다. 성장을 이어받아 캠프에서 다시 시작합니다.");
        Save();
    }

    void UpdateSuccessors(float dt)
    {
        for (auto& npc : legacy.people)
        {
            if (std::abs(npc.position.cx - chunkX) > 3 || std::abs(npc.position.cy - chunkY) > 3 ||
                npc.life.trail.size() < 2)
            {
                continue;
            }

            const auto& target = npc.life.trail[npc.waypoint];
            double dx = LegacyState::RelativeX(target, npc.position.cx) - npc.position.x;
            double dy = LegacyState::RelativeY(target, npc.position.cy) - npc.position.y;
            double distance = std::sqrt(dx * dx + dy * dy);
            double speed =
                npc.life.movingSeconds > 0 ? npc.life.distance / npc.life.movingSeconds : .5;
            speed = (std::max)(.4, (std::min)(7., speed));

            if (distance < .05)
            {
                if (npc.waypoint == 0)
                {
                    npc.direction = 1;
                }

                if (npc.waypoint == npc.life.trail.size() - 1)
                {
                    npc.direction = -1;
                }

                npc.waypoint =
                    static_cast<std::size_t>(static_cast<int>(npc.waypoint) + npc.direction);
            }
            else
            {
                double step = (std::min)(distance, speed * dt);
                npc.position.x += dx / distance * step;
                npc.position.y += dy / distance * step;
                LegacyState::Normalize(npc.position);
            }
        }
    }

    static std::uint64_t Mix(std::uint64_t v)
    {
        v += 0x9e3779b97f4a7c15ULL;
        v = (v ^ (v >> 30)) * 0xbf58476d1ce4e5b9ULL;
        v = (v ^ (v >> 27)) * 0x94d049bb133111ebULL;

        return v ^ (v >> 31);
    }

    static int FloorDiv(int a)
    {
        return a >= 0 ? a / 16 : (a - 15) / 16;
    }

    Tile At(int x, int y)
    {
        int cx = FloorDiv(x), cy = FloorDiv(y);
        Key key(chunkX + cx, chunkY + cy);
        auto it = chunks.find(key);

        if (it == chunks.end())
        {
            Chunk tiles;

            for (int j = 0; j < 16; ++j)
            {
                for (int i = 0; i < 16; ++i)
                {
                    auto hash = Mix(Mix(static_cast<std::uint64_t>(key.first)) ^
                                    Mix(static_cast<std::uint64_t>(key.second) + 713ULL) ^
                                    Mix(i + j * 16 + 20260908ULL));
                    Tile t;
                    t.tint = static_cast<float>(hash % 100) / 100;
                    t.road = (i == 8 || j == 8);

                    if (!t.road)
                    {
                        unsigned v = static_cast<unsigned>((hash >> 16) % 100);

                        if (v < 19)
                        {
                            t.kind = Tree;
                        }
                        else if (v < 23)
                        {
                            t.kind = Grave;
                        }
                        else if (v < 25)
                        {
                            t.kind = Crystal;
                        }
                    }

                    // Level 1 is one finite teaching region within the extending world.
                    if (key.first >= 0 && key.first < 4 && key.second >= 0 && key.second < 4)
                    {
                        auto terrain = farmingMap.At(static_cast<int>(key.first) * 16 + i,
                                                     static_cast<int>(key.second) * 16 + j);
                        t.kind = terrain == LevelOneMap::Terrain::Tree
                                     ? Tree
                                     : (terrain == LevelOneMap::Terrain::Grave ? Grave : Ground);
                        t.road = terrain == LevelOneMap::Terrain::Path;
                    }

                    // A clear apron prevents an outer-world prop from sealing a level exit.
                    if (key.first >= -1 && key.first <= 4 && key.second >= -1 && key.second <= 4)
                    {
                        int worldTileX = static_cast<int>(key.first) * 16 + i;
                        int worldTileY = static_cast<int>(key.second) * 16 + j;
                        bool inside = worldTileX >= 0 && worldTileX < 64 && worldTileY >= 0 &&
                                      worldTileY < 64;
                        bool apron = worldTileX >= -2 && worldTileX <= 65 && worldTileY >= -2 &&
                                     worldTileY <= 65;

                        if (!inside && apron)
                        {
                            t.kind = Ground;
                            t.road = true;
                        }
                    }

                    const auto wx = key.first * 16 + i, wy = key.second * 16 + j;
                    const auto villageTile = VillageSociety::Tile(wx, wy, legacy.people.size());
                    t.village =
                        VillageSociety::At(static_cast<double>(wx), static_cast<double>(wy));
                    if (villageTile != VillageSociety::Terrain::Natural)
                    {
                        t.kind =
                            villageTile == VillageSociety::Terrain::House
                                ? House
                                : (villageTile == VillageSociety::Terrain::PostOffice ? Altar
                                                                                      : Ground);
                        t.road = villageTile == VillageSociety::Terrain::Road;
                    }
                    tiles[j * 16 + i] = t;
                }
            }

            it = chunks.emplace(key, tiles).first;
        }

        int index = (y - cy * 16) * 16 + (x - cx * 16);
        Tile tile = it->second[index];

        if (tile.kind == Crystal &&
            legacy.harvested.count(LegacyState::Harvest(key.first, key.second, index)))
        {
            tile.kind = Ground;
        }

        return tile;
    }

    bool Blocked(double x, double y)
    {
        double worldX = static_cast<double>(chunkX) * 16 + x;
        double worldY = static_cast<double>(chunkY) * 16 + y;

        if (LevelOneMap::Contains(worldX, worldY))
        {
            return !farmingMap.IsWalkable(worldX, worldY, .24);
        }

        int ix = static_cast<int>(std::floor(x + .5)), iy = static_cast<int>(std::floor(y + .5));

        for (int j = iy - 1; j <= iy + 1; ++j)
        {
            for (int i = ix - 1; i <= ix + 1; ++i)
            {
                Kind k = At(i, j).kind;

                if (k == Ground || k == Crystal)
                {
                    continue;
                }

                double radius = k == House ? .78 : (k == Altar ? .61 : .38);
                double dx = x - i, dy = y - j;

                if (dx * dx + dy * dy < radius * radius)
                {
                    return true;
                }
            }
        }

        return false;
    }

    Point Project(double x, double y) const
    {
        return {width * .5f + static_cast<float>((x - localX) - (y - localY)) * 48 * zoom,
                height * .54f + static_cast<float>((x - localX) + (y - localY)) * 24 * zoom};
    }

    void Diamond(Renderer& r, Point p, float a, float b, Color c)
    {
        r.Quad({p.x, p.y - b}, {p.x + a, p.y}, {p.x, p.y + b}, {p.x - a, p.y}, c);
    }

    void DrawSprite(Renderer& r, const Actor& actor, const SpriteAppearance& o)
    {
        const auto& transform = actor.WorldTransform();
        if (!OnScreen(transform.x, transform.y,
                      400 * static_cast<float>(std::abs(transform.scale))))
        {
            return;
        }
        Point p = Project(transform.x, transform.y);
        float x = p.x, y = p.y, s = zoom * static_cast<float>(transform.scale);
        r.Ellipse(x + 4 * s, y + 3 * s, (o.kind == House ? 42 : 19) * s, 8 * s,
                  Color(.025f, .04f, .05f, .38f));

        if (actor.model &&
            r.ModelSystem().Queue(
                *actor.model,
                {x, y, static_cast<float>((transform.x - localX + transform.y - localY) * .6123724),
                 static_cast<float>(transform.scale), zoom},
                transform.x + static_cast<double>(chunkX) * 16,
                transform.y + static_cast<double>(chunkY) * 16, modelClock))
        {
            // Gameplay markers are composited after the opaque model pass.
            if (o.enemy >= 0)
            {
                const auto& enemy = legacy.combat.enemies[o.enemy];
                const float size = enemy.boss ? 2.f : 1.f;
                const float hp = enemy.maxHealth > 0 ? enemy.health / enemy.maxHealth : 0;
                r.WorldOverlay(
                    [x, y, s, size, hp](Renderer& target)
                    {
                        const float barWidth = 30 * s * size;
                        target.Rect(x - barWidth / 2, y - 70 * s * size, barWidth, 3 * s,
                                    Color(.09f, .07f, .12f));
                        target.Rect(x - barWidth / 2, y - 70 * s * size,
                                    barWidth * (std::max)(0.f, (std::min)(1.f, hp)), 3 * s,
                                    Color(.90f, .30f, .35f));
                    });
            }
            if (o.successor >= 0)
            {
                r.WorldOverlay(
                    [this, x, y, s](Renderer& target)
                    {
                        Diamond(target, {x, y - 70 * s}, 4 * s, 7 * s,
                                Color(.65f, .94f, .78f, 1, 2.5f));
                    });
            }
            if (o.resident >= 0 && legacy.society.residents[o.resident].courier)
            {
                r.WorldOverlay(
                    [x, y, s](Renderer& target)
                    {
                        target.Rect(x - 6 * s, y - 72 * s, 12 * s, 8 * s, Color(.91f, .82f, .60f));
                        target.Line({x - 6 * s, y - 72 * s}, {x, y - 67 * s}, s,
                                    Color(.39f, .29f, .21f));
                        target.Line({x + 6 * s, y - 72 * s}, {x, y - 67 * s}, s,
                                    Color(.39f, .29f, .21f));
                    });
            }
            return;
        }

        if (o.enemy >= 0)
        {
            const auto& enemy = legacy.combat.enemies[o.enemy];
            float size = enemy.boss ? 2.f : 1.f;
            float bob = std::sin(time * 3 + enemy.id) * 2 * s;
            Color robe = enemy.boss ? Color(.40f, .16f, .24f) : Color(.26f, .22f, .37f);
            r.Triangle({x, y - 40 * s * size + bob}, {x - 14 * s * size, y - 3 * s},
                       {x + 14 * s * size, y - 3 * s}, robe);
            r.Triangle({x, y - 40 * s * size + bob}, {x, y - 3 * s}, {x + 14 * s * size, y - 3 * s},
                       Color(.15f, .12f, .20f));
            r.Ellipse(x, y - 32 * s * size + bob, 8 * s * size, 9 * s * size,
                      Color(.11f, .10f, .17f));
            r.Line({x - 4 * s * size, y - 34 * s * size + bob},
                   {x + 4 * s * size, y - 34 * s * size + bob}, 2 * s,
                   Color(.95f, .34f, .26f, 1, 2));

            if (enemy.boss)
            {
                r.Line({x - 15 * s, y - 65 * s + bob}, {x - 22 * s, y - 84 * s + bob}, 4 * s,
                       Color(.72f, .57f, .35f));
                r.Line({x + 15 * s, y - 65 * s + bob}, {x + 22 * s, y - 84 * s + bob}, 4 * s,
                       Color(.72f, .57f, .35f));
                r.Line({x + 30 * s, y}, {x + 30 * s, y - 65 * s}, 4 * s, Color(.45f, .35f, .29f));
                Diamond(r, {x + 30 * s, y - 68 * s}, 7 * s, 12 * s, Color(.96f, .35f, .20f, 1, 3));
            }

            float barWidth = 30 * s * size;
            float hp = enemy.maxHealth > 0 ? enemy.health / enemy.maxHealth : 0;
            r.Rect(x - barWidth / 2, y - 48 * s * size, barWidth, 3 * s, Color(.09f, .07f, .12f));
            r.Rect(x - barWidth / 2, y - 48 * s * size,
                   barWidth * (std::max)(0.f, (std::min)(1.f, hp)), 3 * s,
                   enemy.boss ? Color(.90f, .30f, .21f) : Color(.70f, .40f, .59f));
        }
        else if (o.player || o.successor >= 0 || o.resident >= 0)
        {
            const bool inherited = o.successor >= 0;
            const bool citizen = o.resident >= 0;
            int mood =
                citizen ? legacy.society.residents[o.resident].personality
                        : (inherited ? legacy.people[o.successor].life.mood : legacy.current.mood);
            Color feeling = mood == 1
                                ? Color(.62f, .51f, .83f)
                                : (mood == 2 ? Color(.96f, .72f, .35f) : Color(.65f, .94f, .78f));

            if (inherited)
            {
                Diamond(r, {x, y - 61 * s}, 4 * s, 7 * s,
                        Color(feeling.r, feeling.g, feeling.b, 1, 2.5f));
            }

            // Cloaked traveler with a staff and warm lantern.
            r.Line({x - 5 * s, y - 4 * s}, {x - 6 * s, y - 14 * s}, 4 * s, Color(.17f, .19f, .22f));
            r.Line({x + 5 * s, y - 4 * s}, {x + 4 * s, y - 14 * s}, 4 * s, Color(.17f, .19f, .22f));
            r.Triangle({x, y - 44 * s}, {x - 15 * s, y - 9 * s}, {x + 14 * s, y - 9 * s},
                       citizen ? Color(.32f + mood * .08f, .44f, .52f - mood * .08f)
                               : (inherited ? Color(.24f, .58f, .52f) : Color(.48f, .28f, .35f)));
            r.Triangle({x, y - 40 * s}, {x, y - 9 * s}, {x + 14 * s, y - 9 * s},
                       citizen ? Color(.20f, .27f, .34f)
                               : (inherited ? Color(.14f, .33f, .35f) : Color(.28f, .17f, .25f)));
            r.Ellipse(x, y - 40 * s, 9 * s, 10 * s, Color(.18f, .15f, .23f));
            r.Rect(x - 4 * s, y - 42 * s, 8 * s, 7 * s, Color(.76f, .64f, .48f));
            r.Line({x + 19 * s, y}, {x + 19 * s, y - 49 * s}, 3 * s, Color(.59f, .44f, .28f));
            // Only the lamp core emits; its halo is produced by post-processing.
            r.Ellipse(x + 19 * s, y - 43 * s, 4 * s, 5 * s,
                      Color(feeling.r, feeling.g, feeling.b, 1, 4.f));
            if (citizen && legacy.society.residents[o.resident].courier)
            {
                r.Rect(x - 14 * s, y - 30 * s, 12 * s, 8 * s, Color(.91f, .82f, .60f));
                r.Line({x - 14 * s, y - 30 * s}, {x - 8 * s, y - 25 * s}, s,
                       Color(.39f, .29f, .21f));
                r.Line({x - 2 * s, y - 30 * s}, {x - 8 * s, y - 25 * s}, s,
                       Color(.39f, .29f, .21f));
            }
        }
        else if (o.kind == Tree)
        {
            r.Rect(x - 4 * s, y - 33 * s, 8 * s, 33 * s, Color(.24f, .20f, .17f));

            for (int k = 0; k < 3; ++k)
            {
                float base = y - (15 + k * 19) * s, half = (28 - k * 6) * s;
                r.Triangle({x, base - 43 * s}, {x - half, base}, {x + half, base},
                           Color(.12f + k * .016f, .24f + k * .02f, .22f + k * .02f));
                r.Triangle({x, base - 43 * s}, {x, base}, {x + half, base},
                           Color(.09f, .18f + k * .016f, .19f));
            }
        }
        else if (o.kind == House)
        {
            r.Quad({x - 35 * s, y - 15 * s}, {x, y + 3 * s}, {x, y - 42 * s},
                   {x - 35 * s, y - 60 * s}, Color(.44f, .38f, .31f));
            r.Quad({x, y + 3 * s}, {x + 35 * s, y - 15 * s}, {x + 35 * s, y - 60 * s},
                   {x, y - 42 * s}, Color(.29f, .28f, .27f));
            r.Quad({x - 44 * s, y - 56 * s}, {x - 6 * s, y - 83 * s}, {x + 8 * s, y - 43 * s},
                   {x - 3 * s, y - 35 * s}, Color(.35f, .23f, .26f));
            r.Quad({x - 6 * s, y - 83 * s}, {x + 31 * s, y - 65 * s}, {x + 44 * s, y - 56 * s},
                   {x + 8 * s, y - 43 * s}, Color(.23f, .17f, .22f));
            r.Line({x - 32 * s, y - 17 * s}, {x - 32 * s, y - 54 * s}, 3 * s,
                   Color(.19f, .17f, .17f));
            r.Line({x - 2 * s, y}, {x - 2 * s, y - 37 * s}, 3 * s, Color(.19f, .17f, .17f));
            r.Rect(x - 25 * s, y - 39 * s, 10 * s, 14 * s, Color(.95f, .70f, .36f, 1, 3.f));
            r.Line({x - 20 * s, y - 39 * s}, {x - 20 * s, y - 25 * s}, 1.5f * s,
                   Color(.20f, .17f, .14f));
            r.Line({x - 25 * s, y - 32 * s}, {x - 15 * s, y - 32 * s}, 1.5f * s,
                   Color(.20f, .17f, .14f));
            r.Quad({x + 10 * s, y - 3 * s}, {x + 22 * s, y - 9 * s}, {x + 22 * s, y - 34 * s},
                   {x + 10 * s, y - 28 * s}, Color(.12f, .14f, .16f));
            r.Rect(x + 23 * s, y - 85 * s, 8 * s, 22 * s, Color(.30f, .29f, .28f));
        }
        else if (o.kind == Grave)
        {
            r.Rect(x - 7 * s, y - 25 * s, 14 * s, 24 * s, Color(.40f, .46f, .44f));
            r.Ellipse(x, y - 25 * s, 7 * s, 5 * s, Color(.40f, .46f, .44f));
            r.Line({x, y - 26 * s}, {x, y - 9 * s}, 2 * s, Color(.20f, .28f, .28f));
            r.Line({x - 4 * s, y - 21 * s}, {x + 4 * s, y - 21 * s}, 2 * s,
                   Color(.20f, .28f, .28f));
        }
        else if (o.kind == Crystal)
        {
            r.Triangle({x, y - 24 * s}, {x - 7 * s, y - 4 * s}, {x, y},
                       Color(.43f, .86f, .77f, 1, 2.8f));
            r.Triangle({x, y - 24 * s}, {x, y}, {x + 8 * s, y - 6 * s}, Color(.21f, .48f, .53f));
        }
        else if (o.kind == Altar)
        {
            Diamond(r, {x, y}, 37 * s, 18 * s, Color(.24f, .28f, .30f));

            for (int k = 0; k < 12; ++k)
            {
                float a = k * 6.2831853f / 12;
                r.Line({x + std::cos(a) * 22 * s, y - 5 * s + std::sin(a) * 10 * s},
                       {x + std::cos(a) * 27 * s, y - 5 * s + std::sin(a) * 13 * s}, 2 * s,
                       Color(.59f, .82f, .68f, 1, 1.4f));
            }

            r.Rect(x - 10 * s, y - 30 * s, 20 * s, 23 * s, Color(.31f, .35f, .36f));
            Diamond(r, {x, y - 30 * s}, 15 * s, 7 * s, Color(.49f, .51f, .46f));
            float fy = y - (47 + std::sin(time * 1.6f) * 3) * s;
            Diamond(r, {x, fy}, 7 * s, 13 * s, Color(.57f, .88f, .76f, 1, 4.f));
        }
    }

    void WorldRing(Renderer& r, double x, double y, float radius, Color color, bool dashed = false)
    {
        Point center = ProjectWorld(x, y);
        float reach = radius * 72 * zoom;

        if (center.x < -reach || center.x > width + reach || center.y < -reach ||
            center.y > height + reach)
        {
            return;
        }

        for (int i = 0; i < 64; ++i)
        {
            if (dashed && i % 2 != 0)
            {
                continue;
            }

            double a = i * 6.283185307 / 64;
            double b = (i + 1) * 6.283185307 / 64;
            r.Line(ProjectWorld(x + std::cos(a) * radius, y + std::sin(a) * radius),
                   ProjectWorld(x + std::cos(b) * radius, y + std::sin(b) * radius), 1.5f * zoom,
                   color);
        }
    }

    void DrawDrop(Renderer& r, const Actor& actor, const LevelOneCombat::Drop& drop)
    {
        const auto& transform = actor.WorldTransform();
        if (!OnScreen(transform.x, transform.y,
                      150 * static_cast<float>(std::abs(transform.scale))))
        {
            return;
        }
        Point p = Project(transform.x, transform.y);
        float s = zoom * static_cast<float>(transform.scale);
        using DropKind = LevelOneCombat::DropKind;
        Color tint = drop.kind == DropKind::Health
                         ? Color(.83f, .25f, .31f, 1, 1.2f)
                         : (drop.kind == DropKind::Weapon ? Color(.97f, .73f, .29f, 1, 1.4f)
                                                          : Color(.43f, .83f, .91f, 1, 1.6f));
        r.Ellipse(p.x, p.y + 2 * s, 6 * s, 3 * s, Color(.025f, .035f, .05f, .45f));

        if (drop.kind == DropKind::Health)
        {
            r.Rect(p.x - 5 * s, p.y - 9 * s, 10 * s, 9 * s, tint);
            r.Rect(p.x - 2 * s, p.y - 13 * s, 4 * s, 4 * s, Color(.77f, .68f, .47f));
        }
        else
        {
            Diamond(r, {p.x, p.y - 6 * s}, 5 * s, 8 * s, tint);
        }

        if (drop.attracted)
        {
            r.Line({p.x, p.y}, {p.x, p.y + 8 * s}, s, Color(tint.r, tint.g, tint.b, .5f));
        }
    }

    void DrawProjectile(Renderer& r, const Actor& actor, const LevelOneCombat::Projectile& shot)
    {
        const auto& transform = actor.WorldTransform();
        if (!OnScreen(transform.x, transform.y,
                      150 * static_cast<float>(std::abs(transform.scale))))
        {
            return;
        }
        float s = zoom * static_cast<float>(transform.scale);
        Point p = Project(transform.x, transform.y);
        Point tail = Project(transform.x - shot.vx * .035 * transform.scale,
                             transform.y - shot.vy * .035 * transform.scale);
        p.y -= 15 * s;
        tail.y -= 15 * s;
        Color tint =
            shot.hostile ? Color(.95f, .27f, .20f, 1, 2.f) : Color(.43f, .85f, .97f, 1, 2.4f);
        r.Line(tail, p, 3 * s, tint);
        r.Ellipse(p.x, p.y, 3.5f * s, 3.5f * s, tint);
    }

    void DrawLevelMap(Renderer& r)
    {
        if (showVillageMap || !LevelOneMap::Contains(WorldX(), WorldY()))
        {
            DrawVillageGuide(r);
            return;
        }
        if (width < 850 || showJournal)
        {
            return;
        }

        float x = static_cast<float>(width) - 178;
        float y = 60;
        r.Rect(x - 12, y, 170, 192, Color(.045f, .065f, .08f, .95f));
        r.Text(x, y + 21, "레벨 1 / 지도", Color(.76f, .79f, .64f));

        for (int row = 0; row < LevelOneMap::Size; ++row)
        {
            for (int col = 0; col < LevelOneMap::Size; ++col)
            {
                auto tile = farmingMap.At(col, row);
                bool blocked =
                    tile == LevelOneMap::Terrain::Tree || tile == LevelOneMap::Terrain::Grave;
                Color tint = blocked
                                 ? Color(.09f, .14f, .13f)
                                 : (tile == LevelOneMap::Terrain::Path ? Color(.37f, .35f, .28f)
                                                                       : Color(.21f, .30f, .25f));
                r.Rect(x + col * 2.f, y + 32 + row * 2.f, 2, 2, tint);
            }
        }

        r.Ellipse(x + 16, y + 54, 4, 4, Color(.64f, .90f, .60f));
        r.Ellipse(x + 104, y + 136, 4, 4,
                  legacy.combat.bossDefeated ? Color(.58f, .74f, .55f) : Color(.95f, .36f, .28f));

        if (LevelOneMap::Contains(WorldX(), WorldY()))
        {
            r.Ellipse(x + static_cast<float>(WorldX()) * 2,
                      y + 32 + static_cast<float>(WorldY()) * 2, 3, 3, Color(1, .97f, .85f));
        }

        const auto legend = r.FitText("초록 캠프 / 빨강 보스", 148);
        r.Text(x, y + 180, legend.c_str(), Color(.66f, .73f, .64f));
    }

    void DrawVillageGuide(Renderer& r)
    {
        if (width < 850 || showJournal)
        {
            return;
        }
        const float x = static_cast<float>(width) - 320;
        r.Rect(x, 60, 300, 282, Color(.045f, .065f, .08f, .96f));
        auto text = [&](float y, const std::string& value, Color color)
        {
            const auto fitted = r.FitText(value, 268);
            r.Text(x + 16, y, fitted.c_str(), color);
        };
        text(84, "일곱 마을 / M 지도 전환", Color(.55f, .85f, .72f));
        const int current = VillageSociety::At(WorldX(), WorldY());
        for (int i = 0; i < VillageSociety::VillageCount; ++i)
        {
            const auto center = VillageSociety::Center(i);
            const auto distance =
                static_cast<int>(std::hypot(WorldX() - center.x, WorldY() - center.y));
            const std::string line =
                std::string(VillageSociety::Name(i)) + " " +
                std::to_string(legacy.society.Population(i)) + "명 / " +
                (current == i ? "현재 위치" : std::to_string(distance) + "타일");
            text(112 + i * 25.f, line,
                 current == i ? Color(.96f, .79f, .46f) : Color(.76f, .80f, .73f));
        }
        text(294, "이웃 마을 경계까지 걷기 약 20초", Color(.58f, .69f, .66f));
        text(320,
             "배달 중 " + std::to_string(legacy.society.PendingLetters()) + " / 이사 완료 " +
                 std::to_string(legacy.society.migrations),
             Color(.58f, .69f, .66f));
    }

    void DrawFarmingGuide(Renderer& r)
    {
        if (height < 700 || (showJournal && width < 820))
        {
            return;
        }
        const float panel = (std::min)(366.f, width - 40.f);
        if (panel < 240)
        {
            return;
        }
        r.Rect(20, 306, panel, 183, Color(.045f, .065f, .08f, .94f));
        r.Text(36, 329, "파밍 배우기", Color(.55f, .85f, .72f));
        for (unsigned i = 0; i < static_cast<unsigned>(LevelOneCombat::Lesson::Count); ++i)
        {
            const auto lesson = static_cast<LevelOneCombat::Lesson>(i);
            const bool done = legacy.combat.HasLearned(lesson);
            std::string text =
                std::string(done ? "[x] " : "[ ] ") + LevelOneCombat::LessonTitle(lesson);
            text = r.FitText(text, panel - 28);
            r.Text(36, 354 + i * 22.f, text.c_str(),
                   done ? Color(.55f, .85f, .72f) : Color(.70f, .75f, .67f));
        }
    }

    void DrawInterface(Renderer& r)
    {
        const Color ink(.86f, .86f, .75f), muted(.58f, .69f, .66f), accent(.55f, .85f, .72f);
        auto label = [&](float x, float y, const std::string& text, Color color, float available)
        {
            std::string fitted = r.FitText(text, available);
            r.Text(x, y, fitted.c_str(), color);
        };
        const auto& combat = legacy.combat;
        float panel = (std::min)(366.f, width - 40.f);
        r.Rect(20, 20, panel, 270, Color(.045f, .065f, .08f, .94f));
        r.Rect(20, 20, 3, 270, accent);
        label(36, 43, "레벨 1 / 잿빛 숲", ink, panel - 28);
        std::ostringstream line;
        line << "레벨 " << combat.level << " / 무기 +" << combat.weaponRank << " / 생애 "
             << legacy.people.size() + 1;
        label(36, 67, line.str(), accent, panel - 28);
        line.str("");
        line.clear();
        line << "체력 " << static_cast<int>(combat.health) << " / "
             << static_cast<int>(combat.MaxHealth());
        label(36, 89, line.str(), ink, panel - 28);
        float hp = (std::max)(0.f, (std::min)(1.f, combat.health / combat.MaxHealth()));
        r.Rect(36, 97, panel - 32, 7, Color(.19f, .12f, .16f));
        r.Rect(36, 97, (panel - 32) * hp, 7, Color(.68f, .30f, .36f));
        line.str("");
        line.clear();
        line << "경험치 " << combat.experience << " / " << combat.ExperienceNeeded();
        label(36, 125, line.str(), muted, panel - 28);
        float xp = (std::max)(0.f, (std::min)(1.f, static_cast<float>(combat.experience) /
                                                       combat.ExperienceNeeded()));
        r.Rect(36, 133, panel - 32, 5, Color(.12f, .21f, .24f));
        r.Rect(36, 133, (panel - 32) * xp, 5, Color(.42f, .77f, .83f));
        line.str("");
        line.clear();
        line << "공격력 " << static_cast<int>(combat.Damage()) << " / 공격 간격 " << std::fixed
             << std::setprecision(2) << combat.FireCooldown() << "초";
        label(36, 160, line.str(), muted, panel - 28);
        line.str("");
        line.clear();
        line << "사거리 " << std::setprecision(1) << combat.AttackRange() << " / 습득 반경 "
             << combat.MagnetRadius();
        label(36, 181, line.str(), muted, panel - 28);
        line.str("");
        line.clear();
        line << "처치 " << combat.kills << " / " << combat.BossKillsRequired()
             << (combat.bossAwakened ? " : 파수꾼 등장" : " : 보스 해금");
        label(36, 206, combat.bossDefeated ? "레벨 완료 / 파밍을 이어가세요" : line.str(), accent,
              panel - 28);
        label(36, 228, combat.FarmingObjective(), ink, panel - 28);
        label(36, 252, "Q 사거리 / J 기억 / 1~3 감정", muted, panel - 28);
        const auto& fx = r.Effects().settings;
        line.str("");
        line.clear();
        line << "후처리 " << (r.Effects().IsReady() ? (fx.enabled ? "켜짐" : "꺼짐") : "사용 불가")
             << " / 노출 " << std::setprecision(2) << fx.exposure << " / F1~7 효과";
        label(36, 275, line.str(), muted, panel - 28);

        if (showJournal && height > 490 && (width >= 820 || height > 760))
        {
            float w = (std::min)(374.f, width - 40.f), x = width >= 820 ? width - w - 20.f : 20.f;
            float y = width >= 820 ? 20.f : 302.f;
            r.Rect(x, y, w, 204, Color(.045f, .065f, .08f, .96f));
            r.Rect(x, y, 3, 204, accent);
            label(x + 16, y + 24,
                  selectedResident >= 0 ? "주민 기록 / J 닫기" : "기억 / [ ] 둘러보기 / J 닫기",
                  accent, w - 30);
            int index = selected >= 0 ? selected : static_cast<int>(legacy.people.size()) - 1;

            if (selectedResident >= 0 &&
                selectedResident < static_cast<int>(legacy.society.residents.size()))
            {
                const auto& resident = legacy.society.residents[selectedResident];
                label(x + 16, y + 49,
                      VillageSociety::ResidentName(resident) + " / " +
                          (resident.courier ? "우편 배달부"
                                            : VillageSociety::Personality(resident.personality)),
                      ink, w - 30);
                label(x + 16, y + 72, VillageSociety::StateLabel(resident.state), accent, w - 30);
                label(x + 16, y + 96,
                      std::string("집: ") + VillageSociety::Name(resident.village) + " " +
                          std::to_string(resident.lot + 1) + "번",
                      ink, w - 30);
                label(x + 16, y + 118,
                      "소식을 아는 마을: " +
                          std::to_string(VillageSociety::KnownVillages(resident)) + " / 7",
                      muted, w - 30);
                label(x + 16, y + 144,
                      resident.destination >= 0
                          ? std::string("목적지: ") + VillageSociety::Name(resident.destination)
                          : "소식과 성향에 따라 이사를 결정합니다.",
                      muted, w - 30);
                label(x + 16, y + 186, "[ ] 전승 기록 / J 닫기", accent, w - 30);
            }
            else if (index >= 0 && index < static_cast<int>(legacy.people.size()))
            {
                const auto& life = legacy.people[index].life;
                line.str("");
                line.clear();
                line << "여행자 " << index + 1 << " / " << LegacyState::TraitLabel(life);
                label(x + 16, y + 49, line.str(), ink, w - 30);
                label(x + 16, y + 72,
                      std::string("선택한 감정: ") + LegacyState::MoodLabel(life.mood), muted,
                      w - 30);
                line.str("");
                line.clear();
                line << "살아온 시간: " << static_cast<int>(life.seconds)
                     << "초 / 이동: " << static_cast<int>(life.distance);
                label(x + 16, y + 96, line.str(), ink, w - 30);
                line.str("");
                line.clear();
                line << "수정: " << life.gathered << " / 발자취: " << life.trail.size();
                label(x + 16, y + 118, line.str(), ink, w - 30);
                label(x + 16, y + 144, "당신이 남긴 길을 따라 걸어갑니다.", accent, w - 30);
                float run = life.movingSeconds > 0
                                ? static_cast<float>(life.runSeconds / life.movingSeconds)
                                : 0;
                r.Rect(x + 16, y + 156, w - 32, 5, Color(.16f, .22f, .23f));
                r.Rect(x + 16, y + 156, (w - 32) * run, 5, accent);
                label(x + 16, y + 186,
                      std::string("집: ") +
                          VillageSociety::Name(index % VillageSociety::VillageCount) +
                          " 전승 주택 " + std::to_string(index + 1),
                      muted, w - 30);
            }
            else
            {
                label(x + 16, y + 55, "아직 전승된 생명이 없습니다.", ink, w - 30);
            }
        }

        float bottom = static_cast<float>(height) - 111;
        r.Rect(20, bottom, width - 40.f, 91, Color(.045f, .065f, .08f, .95f));
        label(36, bottom + 20, "WASD 이동 / Shift 달리기 / 자동 조준·공격·습득 / Q 사거리", ink,
              width - 70.f);
        label(36, bottom + 40,
              "E 교류·주택·채집 / J 기록 / M 마을 / +/- 확대·축소 / G 격자 / R 캠프 / X 길게 전승 "
              "/ Esc 저장·종료",
              muted, width - 70.f);
        line.str("");
        line.clear();
        line << "청크 " << chunkX << "," << chunkY << " / 로딩된 청크 " << chunks.size() << " / "
             << legacy.saveStatus;
        label(36, bottom + 65, line.str(),
              legacy.saveStatus.find("오류") != std::string::npos ||
                      legacy.saveStatus.find("실패") != std::string::npos || !legacy.CanSave()
                  ? Color(1, .58f, .40f)
                  : accent,
              width - 70.f);

        if (deathHold > 0)
        {
            float w = (std::min)(390.f, width - 40.f), x = (width - w) * .5f;
            r.Rect(x, bottom - 87, w, 55, Color(.10f, .08f, .13f, .96f));
            label(x + 14, bottom - 64, "전승 중… X 키를 놓으면 취소", ink, w - 28);
            r.Rect(x + 14, bottom - 50, (w - 28) * (std::min)(1.f, deathHold / 1.5f), 4, accent);
        }
        else if (noticeTimer > 0 && height > 400)
        {
            float w = (std::min)(710.f, width - 40.f), x = (width - w) * .5f;
            r.Rect(x, bottom - 44, w, 30, Color(.06f, .09f, .10f, .94f));
            label(x + 12, bottom - 24, notice, ink, w - 24);
        }

        if (rebirthGlow > 0)
        {
            float alpha = rebirthGlow / 3 * .13f;
            r.Rect(0, 0, static_cast<float>(width), static_cast<float>(height),
                   Color(.50f, .82f, .72f, alpha));
        }
    }

    bool OnScreen(double x, double y, float margin = 150) const
    {
        Point p = Project(x, y);
        return p.x >= -margin && p.x <= width + margin && p.y >= -margin && p.y <= height + margin;
    }

    Actor& Place(const std::string& name, const std::string& parent, double x, double y,
                 ActorLayer layer)
    {
        Actor& actor = scene.Ensure(name, parent);
        actor.transform.x = x;
        actor.transform.y = y;
        actor.layer = layer;
        return actor;
    }

    void PlaceSprite(const std::string& name, const std::string& parent, double x, double y,
                     SpriteAppearance appearance)
    {
        Actor& actor = Place(name, parent, x, y, ActorLayer::Object);
        if (modelAssets && modelAssets->Ready())
        {
            const bool character =
                appearance.player || appearance.successor >= 0 || appearance.resident >= 0;
            std::string identity = name;
            if (appearance.player || appearance.successor >= 0)
            {
                identity =
                    "life/" + std::to_string(appearance.player
                                                 ? legacy.people.size()
                                                 : static_cast<std::size_t>(appearance.successor));
            }
            if (character)
            {
                auto found = legacy.appearances.find(identity);
                if (found == legacy.appearances.end())
                {
                    found = legacy.appearances
                                .emplace(identity, modelAssets->DefaultAppearance(identity))
                                .first;
                }
                if (!actor.model || actor.model->meshId != identity)
                {
                    actor.model = std::make_shared<Models::Component>();
                    actor.model->npc = true;
                    actor.model->movementHoldSeconds = appearance.resident >= 0 ? .35f : .08f;
                    actor.model->meshId = identity;
                    actor.model->appearance = found->second;
                }
            }
            else if (!actor.model)
            {
                unsigned variant = 2166136261u;
                for (const unsigned char byte : name)
                {
                    variant = (variant ^ byte) * 16777619u;
                }
                std::string role;
                if (appearance.enemy >= 0)
                {
                    role = legacy.combat.enemies[appearance.enemy].boss ? "boss" : "mob";
                    variant = legacy.combat.enemies[appearance.enemy].id;
                }
                else
                {
                    switch (appearance.kind)
                    {
                    case Tree:
                        role = "tree";
                        break;
                    case House:
                        role = "house";
                        break;
                    case Grave:
                        role = "grave";
                        break;
                    case Altar:
                        role = "altar";
                        break;
                    case Crystal:
                        role = "crystal";
                        break;
                    default:
                        break;
                    }
                }
                const auto meshId = modelAssets->Role(role, variant);
                if (!meshId.empty())
                {
                    actor.model = std::make_shared<Models::Component>();
                    actor.model->meshId = meshId;
                }
            }
        }
        actor.onDraw = [this, appearance](Renderer& r, const Actor& object)
        {
            DrawSprite(r, object, appearance);
        };
    }

    void PlaceRing(const std::string& name, const std::string& parent, double x, double y,
                   float radius, Color color, bool dashed)
    {
        Actor& actor = Place(name, parent, x, y, ActorLayer::Decal);
        actor.onDraw = [this, radius, color, dashed](Renderer& r, const Actor& object)
        {
            const auto& pose = object.WorldTransform();
            WorldRing(r, pose.x + static_cast<double>(chunkX) * 16,
                      pose.y + static_cast<double>(chunkY) * 16,
                      radius * static_cast<float>(pose.scale), color, dashed);
        };
    }

    bool ChunkInView(double x, double y, double scale = 1) const
    {
        const Point center = Project(x + 7.5 * scale, y + 7.5 * scale);
        const double margin = 400 * std::abs(scale);
        const double halfWidth = 720 * zoom * std::abs(scale) + margin;
        const double halfHeight = 360 * zoom * std::abs(scale) + margin;
        return center.x + halfWidth >= 0 && center.x - halfWidth <= width &&
               center.y + halfHeight >= 0 && center.y - halfHeight <= height;
    }

    void SyncScene()
    {
        scene.BeginSync();
        scene.Ensure("simulation");
        scene.Ensure("society-simulation");
        scene.Ensure("world");
        scene.Ensure("terrain", "world").enabled = false;
        scene.Ensure("characters", "world");
        scene.Ensure("residents", "world");
        scene.Ensure("enemies", "world");
        scene.Ensure("drops", "world");
        scene.Ensure("projectiles", "world");
        scene.Ensure("effects", "world");
        scene.Ensure("ui");

        int radius = static_cast<int>(std::ceil((width / 192.f + height / 96.f) / zoom)) + 7;
        int px = static_cast<int>(std::floor(localX));
        int py = static_cast<int>(std::floor(localY));

        // One cache lookup per intersecting chunk, rather than per visible tile.
        for (int cy = FloorDiv(py - radius); cy <= FloorDiv(py + radius); ++cy)
        {
            for (int cx = FloorDiv(px - radius); cx <= FloorDiv(px + radius); ++cx)
            {
                if (ChunkInView(cx * 16, cy * 16))
                {
                    At(cx * 16, cy * 16);
                }
            }
        }

        int keep = radius / 16 + 2;
        for (auto it = chunks.begin(); it != chunks.end();)
        {
            if (std::abs(it->first.first - chunkX) > keep ||
                std::abs(it->first.second - chunkY) > keep)
            {
                it = chunks.erase(it);
                continue;
            }

            auto key = it->first;
            std::string chunkName =
                "chunk/" + std::to_string(key.first) + "/" + std::to_string(key.second);
            int offsetX = static_cast<int>(key.first - chunkX) * 16;
            int offsetY = static_cast<int>(key.second - chunkY) * 16;
            const bool cached = scene.Find(chunkName) != nullptr;
            Actor& chunkActor = Place(chunkName, "terrain", offsetX, offsetY, ActorLayer::Ground);
            if (cached)
            {
                ++it;
                continue;
            }

            chunkActor.inView = [this](const Actor& actor)
            {
                const auto& pose = actor.WorldTransform();
                return ChunkInView(pose.x, pose.y, pose.scale);
            };

            for (int i = 0; i < 256; ++i)
            {
                int x = i % 16, y = i / 16;
                Tile tile = At(offsetX + x, offsetY + y);
                std::string tileName = chunkName + "/tile/" + std::to_string(i);
                Actor& ground = Place(tileName, chunkName, x, y, ActorLayer::Ground);
                ground.inView = [this](const Actor& actor)
                {
                    const auto& pose = actor.WorldTransform();
                    return OnScreen(pose.x, pose.y, 400 * static_cast<float>(std::abs(pose.scale)));
                };
                ground.onDraw = [this, tile](Renderer& r, const Actor& actor)
                {
                    const auto& pose = actor.WorldTransform();
                    Point p = Project(pose.x, pose.y);
                    float scale = zoom * static_cast<float>(pose.scale);
                    Color c = tile.road ? Color(.32f + tile.tint * .045f, .31f + tile.tint * .04f,
                                                .27f + tile.tint * .035f)
                                        : Color(.13f + tile.tint * .045f, .22f + tile.tint * .05f,
                                                .20f + tile.tint * .04f);
                    if (tile.village >= 0 && !tile.road)
                    {
                        c = Color(.24f + tile.tint * .035f, .29f + tile.tint * .035f, .23f);
                    }
                    Diamond(r, p, 48 * scale + .35f, 24 * scale + .2f, c);
                    if (grid)
                    {
                        r.Line({p.x - 48 * scale, p.y}, {p.x, p.y - 24 * scale}, 1,
                               Color(.55f, .72f, .61f, .25f));
                        r.Line({p.x, p.y - 24 * scale}, {p.x + 48 * scale, p.y}, 1,
                               Color(.55f, .72f, .61f, .25f));
                    }
                };

                if (tile.kind != Ground)
                {
                    PlaceSprite(tileName + "/prop", tileName, 0, 0, {tile.kind, false});
                }
            }
            scene.RetainChildren(chunkName);
            ++it;
        }

        PlaceSprite("player", "characters", localX, localY, {Ground, true});
        for (std::size_t i = 0; i < legacy.society.residents.size(); ++i)
        {
            const auto& resident = legacy.society.residents[i];
            const double x = resident.position.x - static_cast<double>(chunkX) * 16;
            const double y = resident.position.y - static_cast<double>(chunkY) * 16;
            if (OnScreen(x, y, 160))
            {
                PlaceSprite(VillageSociety::ResidentId(resident.id), "residents", x, y,
                            {Ground, false, -1, -1, static_cast<int>(i)});
            }
        }
        for (std::size_t i = 0; i < legacy.people.size(); ++i)
        {
            const auto& p = legacy.people[i].position;
            if (std::abs(p.cx - chunkX) > keep || std::abs(p.cy - chunkY) > keep)
            {
                continue;
            }
            double x = LegacyState::RelativeX(p, chunkX), y = LegacyState::RelativeY(p, chunkY);
            std::string name = "successor/" + std::to_string(i);
            PlaceSprite(name, "characters", x, y, {Ground, false, static_cast<int>(i)});
        }

        for (std::size_t i = 0; i < legacy.combat.enemies.size(); ++i)
        {
            const auto& enemy = legacy.combat.enemies[i];
            if (enemy.health <= 0)
            {
                continue;
            }
            double x = enemy.x - static_cast<double>(chunkX) * 16;
            double y = enemy.y - static_cast<double>(chunkY) * 16;
            std::string name = "enemy/" + std::to_string(enemy.id);
            PlaceSprite(name, "enemies", x, y, {Ground, false, -1, static_cast<int>(i)});
            if (enemy.telegraph > 0)
            {
                PlaceRing(name + "/warning", "effects",
                          enemy.aimX - static_cast<double>(chunkX) * 16,
                          enemy.aimY - static_cast<double>(chunkY) * 16, .85f,
                          Color(1, .34f, .21f, .85f), false);
                Actor& aim = Place(name + "/aim", name, 0, 0, ActorLayer::Decal);
                aim.onDraw = [this, enemy](Renderer& r, const Actor& actor)
                {
                    const auto& pose = actor.WorldTransform();
                    r.Line(Project(pose.x, pose.y),
                           Project(pose.x + (enemy.aimX - enemy.x) * pose.scale,
                                   pose.y + (enemy.aimY - enemy.y) * pose.scale),
                           2 * zoom, Color(.93f, .28f, .18f, .6f));
                };
            }
        }

        for (auto& drop : legacy.combat.drops)
        {
            if (!drop.visualId)
            {
                drop.visualId = ++nextVisualId;
            }
            double x = drop.x - static_cast<double>(chunkX) * 16;
            double y = drop.y - static_cast<double>(chunkY) * 16;
            Actor& actor =
                Place("drop/" + std::to_string(drop.visualId), "drops", x, y, ActorLayer::Decal);
            actor.onDraw = [this, drop](Renderer& r, const Actor& object)
            {
                DrawDrop(r, object, drop);
            };
        }

        for (auto& shot : legacy.combat.projectiles)
        {
            if (!shot.visualId)
            {
                shot.visualId = ++nextVisualId;
            }
            double x = shot.x - static_cast<double>(chunkX) * 16;
            double y = shot.y - static_cast<double>(chunkY) * 16;
            Actor& actor = Place("projectile/" + std::to_string(shot.visualId), "projectiles", x, y,
                                 ActorLayer::Projectile);
            actor.onDraw = [this, shot](Renderer& r, const Actor& object)
            {
                DrawProjectile(r, object, shot);
            };
        }

        double originX = static_cast<double>(chunkX) * 16,
               originY = static_cast<double>(chunkY) * 16;
        PlaceRing("camp/ring", "effects", 8 - originX, 11 - originY, 5,
                  Color(.55f, .75f, .50f, .50f), true);
        PlaceRing("boss/ring", "effects", 52 - originX, 52 - originY, 6.5f,
                  legacy.combat.bossAwakened ? Color(.75f, .25f, .25f, .65f)
                                             : Color(.52f, .43f, .62f, .45f),
                  false);
        PlaceRing("boss/inner", "boss/ring", 0, 0, 5.7f, Color(.42f, .31f, .50f, .35f), true);
        if (showRange && LevelOneMap::Contains(WorldX(), WorldY()))
        {
            PlaceRing("player/range", "player", 0, 0, legacy.combat.AttackRange(),
                      Color(.52f, .79f, .78f, .22f), true);
        }

        Actor& hud = Place("hud", "ui", 0, 0, ActorLayer::Interface);
        hud.onDraw = [this](Renderer& r, const Actor&)
        {
            DrawInterface(r);
        };
        Actor& guide = Place("farming-guide", "ui", 0, 0, ActorLayer::Interface);
        guide.onDraw = [this](Renderer& r, const Actor&)
        {
            DrawFarmingGuide(r);
        };
        Actor& minimap = Place("minimap", "ui", 0, 0, ActorLayer::Interface);
        minimap.onDraw = [this](Renderer& r, const Actor&)
        {
            DrawLevelMap(r);
        };

        Actor& fps = Place("fps", "ui", (std::max)(0, width - 190), 20, ActorLayer::Interface);
        fps.onDraw = [this](Renderer& r, const Actor&)
        {
            r.Rect(0, 0, 170, 30, Color(.045f, .065f, .08f, .95f));
            r.Text(12, 20, fpsLabel.c_str(), Color(.55f, .85f, .72f));
        };
        scene.EndSync();
    }

    void RecordFrame()
    {
        const auto now = FrameClock::now();

        if (!fpsStarted)
        {
            fpsSampleStart = now;
            fpsStarted = true;
            return;
        }

        ++fpsFrameCount;
        const double elapsed = std::chrono::duration<double>(now - fpsSampleStart).count();

        if (elapsed >= .5)
        {
            std::ostringstream label;
            label << "프레임: " << std::fixed << std::setprecision(1) << fpsFrameCount / elapsed;
            fpsLabel = label.str();
            fpsFrameCount = 0;
            fpsSampleStart = now;
        }
    }

public:

    std::pair<double, double> GetWorldPosition() const
    {
        return {WorldX(), WorldY()};
    }

    SceneGraph& Scene()
    {
        return scene;
    }

    void OpenSave(Models::Repository* assets = nullptr)
    {
        modelAssets = assets;
        monitoring.Record("session_started", "게임 상태 관측을 시작했습니다.");
        legacy.Open();
        legacy.society.Initialize();
        if (modelAssets && modelAssets->Ready())
        {
            const auto preserve = [this](const std::string& identity)
            {
                if (!legacy.appearances.count(identity))
                {
                    legacy.appearances.emplace(identity, modelAssets->DefaultAppearance(identity));
                }
            };
            for (const auto& resident : legacy.society.residents)
            {
                preserve(VillageSociety::ResidentId(resident.id));
            }
            for (std::size_t i = 0; i <= legacy.people.size(); ++i)
            {
                preserve("life/" + std::to_string(i));
            }
        }
        farmingMap.Generate(legacy.combat.seed);
        chunkX = legacy.player.cx;
        chunkY = legacy.player.cy;
        localX = legacy.player.x;
        localY = legacy.player.y;

        // A v1 player may overlap a new level obstacle; preserve the life and move to safety.
        if (!legacy.combat.initialized || Blocked(localX, localY))
        {
            chunkX = chunkY = 0;
            localX = 8;
            localY = 11;
            legacy.current.trail.clear();
        }

        if (legacy.current.trail.empty())
        {
            Sample();
        }
    }

    void Save()
    {
        legacy.player = PlayerPosition();
        legacy.Save();
        saveTimer = 0;
    }

    void ToggleVillageMap()
    {
        showVillageMap = !showVillageMap;
    }

    void Mood(int value)
    {
        legacy.current.mood = value;
        monitoring.Record("mood_changed", LegacyState::MoodLabel(value), VillageId(chunkX, chunkY),
                          "player");
        Notice(std::string("캐릭터의 감정: ") + LegacyState::MoodLabel(value));
        Save();
    }

    void Journal()
    {
        showJournal = !showJournal;
    }

    void Browse(int step)
    {
        selectedResident = -1;
        if (legacy.people.empty())
        {
            showJournal = true;

            return;
        }

        int count = static_cast<int>(legacy.people.size());

        if (selected < 0)
        {
            selected = count - 1;
        }

        selected = (selected + step + count) % count;
        showJournal = true;
    }

    void Interact()
    {
        double nearest = 2.4;
        int found = -1;

        for (std::size_t i = 0; i < legacy.people.size(); ++i)
        {
            const auto& p = legacy.people[i].position;

            if (std::abs(p.cx - chunkX) > 1 || std::abs(p.cy - chunkY) > 1)
            {
                continue;
            }

            double dx = LegacyState::RelativeX(p, chunkX) - localX,
                   dy = LegacyState::RelativeY(p, chunkY) - localY;
            double d = std::sqrt(dx * dx + dy * dy);

            if (d < nearest)
            {
                nearest = d;
                found = static_cast<int>(i);
            }
        }

        if (found >= 0)
        {
            selectedResident = -1;
            selected = found;
            showJournal = true;
            Notice(std::string("이 생명에 남은 성향: ") +
                   LegacyState::TraitLabel(legacy.people[found].life) + ".");

            return;
        }

        int citizen = -1;
        double distance = 2.4;
        for (std::size_t i = 0; i < legacy.society.residents.size(); ++i)
        {
            const auto& resident = legacy.society.residents[i];
            const double d =
                std::hypot(resident.position.x - WorldX(), resident.position.y - WorldY());
            if (d < distance)
            {
                citizen = static_cast<int>(i);
                distance = d;
            }
        }
        if (citizen >= 0)
        {
            selectedResident = citizen;
            showJournal = true;
            const auto& resident = legacy.society.residents[citizen];
            Notice(VillageSociety::ResidentName(resident) + ": " +
                   VillageSociety::StateLabel(resident.state));
            return;
        }
        const int village = VillageSociety::At(WorldX(), WorldY());
        if (village >= 0)
        {
            const auto center = VillageSociety::Center(village);
            if (std::hypot(WorldX() - center.x, WorldY() - (center.y - 3)) <= 2.4)
            {
                unsigned latest = 0;
                int origin = village;
                for (int i = 0; i < VillageSociety::VillageCount; ++i)
                {
                    const auto version = legacy.society.boards[village][i].version;
                    if (version > latest)
                    {
                        latest = version;
                        origin = i;
                    }
                }
                Notice(std::string("게시판: ") + VillageSociety::Name(origin) + "의 " +
                       VillageSociety::Headline(legacy.society.boards[village][origin]));
                return;
            }
            for (int lot = 0; lot < VillageSociety::LotsPerVillage; ++lot)
            {
                const auto house = VillageSociety::House(village, lot);
                if (std::hypot(WorldX() - house.x, WorldY() - house.y) <= 2)
                {
                    const int owner = legacy.society.Owner(village, lot);
                    const int booking = legacy.society.ReservationOwner(village, lot);
                    if (owner >= 0)
                    {
                        selectedResident = owner;
                        showJournal = true;
                    }
                    Notice(std::string(VillageSociety::Name(village)) + " " +
                           std::to_string(lot + 1) + "번 집: " +
                           (owner >= 0
                                ? VillageSociety::ResidentName(legacy.society.residents[owner])
                                : (booking >= 0
                                       ? "입주 예약: " + VillageSociety::ResidentName(
                                                             legacy.society.residents[booking])
                                       : "현재 빈집")));
                    return;
                }
            }
        }

        for (std::size_t i = 0; i < legacy.people.size(); ++i)
        {
            const auto house = VillageSociety::SuccessorHouse(i);
            if (std::hypot(WorldX() - house.x, WorldY() - house.y) <= 2)
            {
                selectedResident = -1;
                selected = static_cast<int>(i);
                showJournal = true;
                Notice("전승 여행자 " + std::to_string(i + 1) + "의 집입니다.");
                return;
            }
        }

        if (!legacy.CanSave())
        {
            Notice("세계를 변경하기 전에 저장 오류를 해결해 주세요.");

            return;
        }

        int px = static_cast<int>(std::floor(localX + .5)),
            py = static_cast<int>(std::floor(localY + .5));

        for (int y = py - 1; y <= py + 1; ++y)
        {
            for (int x = px - 1; x <= px + 1; ++x)
            {
                if (At(x, y).kind != Crystal ||
                    (x - localX) * (x - localX) + (y - localY) * (y - localY) > 2.25)
                {
                    continue;
                }

                if (legacy.harvested.size() >= 1000000)
                {
                    Notice("시제품의 채집 기록 한도에 도달했습니다.");

                    return;
                }

                int cx = FloorDiv(x), cy = FloorDiv(y), index = (y - cy * 16) * 16 + (x - cx * 16);
                legacy.harvested.emplace(chunkX + cx, chunkY + cy, index);
                scene.Remove("chunk/" + std::to_string(chunkX + cx) + "/" +
                             std::to_string(chunkY + cy));
                ++legacy.current.gathered;
                monitoring.Record("crystal_gathered", "수정을 채집했습니다.",
                                  VillageId(chunkX + cx, chunkY + cy), "player");
                Notice("수정을 채집했습니다. 죽음 이후에도 이곳에 흔적이 남습니다.");
                Save();

                return;
            }
        }

        Notice("주민·주택·수정에 다가가 E 키를 누르세요. M 키로 마을 안내를 봅니다.");
    }

    void Resize(int w, int h)
    {
        width = w > 0 ? w : 1;
        height = h > 0 ? h : 1;
    }

    void ToggleGrid()
    {
        grid = !grid;
    }

    void ToggleRange()
    {
        showRange = !showRange;
    }

    void Zoom(float amount)
    {
        zoom = (std::max)(.65f, (std::min)(1.6f, zoom + amount));
    }

    void Home()
    {
        chunkX = chunkY = 0;
        localX = 8;
        localY = 11;
        scene.Remove("terrain");
        chunks.clear();
        legacy.current.trail.clear();
        Sample();
        Save();
        Notice("캠프로 돌아왔습니다. 체력과 적 상태, 성장 기록은 유지됩니다.");
    }

    void Update(float dt, float horizontal, float vertical, bool fast, bool passing,
                float societyDelta = -1)
    {
        const float elapsed = societyDelta >= 0 ? societyDelta : dt;
        modelClock += (std::max)(0.f, elapsed);
        Actor& simulation = scene.Ensure("simulation");
        simulation.onUpdate = [this, horizontal, vertical, fast, passing](Actor&, float step)
        {
            UpdateGameplay(step, horizontal, vertical, fast, passing);
        };
        Actor& societySimulation = scene.Ensure("society-simulation");
        societySimulation.onUpdate = [this, elapsed](Actor&, float)
        {
            if (legacy.CanSave())
            {
                UpdateSociety(elapsed);
            }
        };
        scene.Update(dt);
        // PassOn can run inside the scene traversal. Apply topology mutations only after it ends.
        if (terrainInvalidated)
        {
            scene.Remove("terrain");
            chunks.clear();
            terrainInvalidated = false;
        }
        if (legacy.CanSave())
        {
            if (dt <= 0)
            {
                saveTimer += elapsed;
                if (saveTimer >= 10)
                {
                    Save();
                }
            }
        }
        PublishMonitoring();
    }

    void UpdateSociety(float dt)
    {
        legacy.society.Update(dt);
        std::ostringstream audit;
        for (const auto& event : legacy.society.TakeEvents())
        {
            monitoring.Record(event.type, event.message, VillageSociety::Id(event.village),
                              event.resident >= 0 ? VillageSociety::ResidentId(event.resident) : "",
                              event.rumor ? "unverified" : "confirmed");
            audit << "type=" << event.type << " village=" << VillageSociety::Id(event.village)
                  << " resident=" << event.resident
                  << " status=" << (event.rumor ? "unverified" : "confirmed")
                  << " message=" << event.message << '\n';
        }
        const auto text = audit.str();
        if (!text.empty())
        {
            RenderDiagnostics::Get().Event("society_events\n" + text);
        }
    }

    void UpdateGameplay(float dt, float horizontal, float vertical, bool fast, bool passing)
    {
        time += dt;
        rebirthGlow = (std::max)(0.f, rebirthGlow - dt);
        noticeTimer = (std::max)(0.f, noticeTimer - dt);

        if (!passing)
        {
            deathHold = 0;
            deathLatch = false;
        }

        if (passing && !deathLatch)
        {
            deathHold += dt;

            if (deathHold >= 1.5f)
            {
                deathLatch = true;
                deathHold = 0;
                PassOn();
            }
        }

        legacy.current.seconds += dt;
        float length = std::sqrt(horizontal * horizontal + vertical * vertical);

        if (length > 0 && !passing && !legacy.combat.PlayerDead())
        {
            horizontal /= length;
            vertical /= length;
            // Inverse isometric projection: WASD follows the screen axes.
            double dx = (horizontal + vertical) * .70710678,
                   dy = (vertical - horizontal) * .70710678;
            double speed = fast ? static_cast<double>(VillageSociety::RunSpeed)
                                : static_cast<double>(VillageSociety::WalkSpeed);
            double oldX = localX, oldY = localY;

            if (!Blocked(localX + dx * speed * dt, localY))
            {
                localX += dx * speed * dt;
            }

            if (!Blocked(localX, localY + dy * speed * dt))
            {
                localY += dy * speed * dt;
            }

            double moved =
                std::sqrt((localX - oldX) * (localX - oldX) + (localY - oldY) * (localY - oldY));
            legacy.current.distance += moved;

            if (moved > .0001)
            {
                legacy.current.movingSeconds += dt;

                if (fast)
                {
                    legacy.current.runSeconds += dt;
                }
            }

            while (localX < 0)
            {
                localX += 16;
                --chunkX;
            }

            while (localX >= 16)
            {
                localX -= 16;
                ++chunkX;
            }

            while (localY < 0)
            {
                localY += 16;
                --chunkY;
            }

            while (localY >= 16)
            {
                localY -= 16;
                ++chunkY;
            }
        }

        sampleTimer += dt;
        saveTimer += dt;

        if (sampleTimer >= .75f)
        {
            sampleTimer = 0;
            Sample();
        }

        UpdateSuccessors(dt);

        if (legacy.CanSave())
        {
            int oldLevel = legacy.combat.level;
            int oldWeapon = legacy.combat.weaponRank;
            bool wasCleared = legacy.combat.bossDefeated;
            const unsigned previousLessons = legacy.combat.LearnedLessons();
            const int previousKills = legacy.combat.kills;
            const bool previouslyAwakened = legacy.combat.bossAwakened;
            legacy.combat.Update(dt, WorldX(), WorldY(), farmingMap);
            const unsigned newLessons = legacy.combat.LearnedLessons() & ~previousLessons;
            for (unsigned i = 0; i < static_cast<unsigned>(LevelOneCombat::Lesson::Count); ++i)
            {
                if (newLessons & (1u << i))
                {
                    monitoring.Record(
                        "farming_lesson",
                        LevelOneCombat::LessonTitle(static_cast<LevelOneCombat::Lesson>(i)),
                        VillageId(chunkX, chunkY), "player");
                }
            }
            if (legacy.combat.kills > previousKills)
            {
                monitoring.Record("mob_defeated",
                                  std::to_string(legacy.combat.kills - previousKills) +
                                      "마리의 적을 처치했습니다.",
                                  VillageId(chunkX, chunkY));
            }
            if (!previouslyAwakened && legacy.combat.bossAwakened)
            {
                monitoring.Record("boss_awakened", "파수꾼이 깨어났습니다.", VillageId(3, 3));
            }

            if (legacy.combat.PlayerDead())
            {
                PassOn();
            }
            else if (!wasCleared && legacy.combat.bossDefeated)
            {
                monitoring.Record("boss_defeated", "파수꾼을 처치했습니다.", VillageId(3, 3));
                Notice("레벨 1 완료! 파수꾼을 처치했습니다. 보상을 모으세요.");
            }
            else if (legacy.combat.level > oldLevel)
            {
                Notice("레벨 상승! 공격력·공격 속도·최대 체력·습득 반경이 증가했습니다.");
            }
            else if (legacy.combat.weaponRank > oldWeapon)
            {
                Notice("무기 조각을 흡수해 발사체 공격력이 증가했습니다.");
            }

            if (legacy.combat.TakeDirty())
            {
                Save();
            }
        }

        if (saveTimer >= 10)
        {
            Save();
        }
    }

    void Draw(Renderer& r)
    {
        RecordFrame();
        const auto start = FrameClock::now();
        SyncScene();
        const auto synced = FrameClock::now();
        scene.PrepareDraw();
        const auto prepared = FrameClock::now();
        r.Begin();
        scene.Draw(r, false);
        // Keep world upload/driver submission in the world timing, not the post timing.
        r.FlushWorldModels();
        r.Flush();
        const auto worldEnd = FrameClock::now();
        r.FinishScene();
        const auto postEnd = FrameClock::now();
        scene.Draw(r, true);
        r.Flush();
        const auto uiEnd = FrameClock::now();
        auto ms = [](FrameClock::time_point a, FrameClock::time_point b)
        {
            return std::chrono::duration<double, std::milli>(b - a).count();
        };
        r.SetSceneProfile(scene.Size(), ms(start, synced), ms(synced, prepared),
                          ms(prepared, worldEnd), ms(worldEnd, postEnd), ms(postEnd, uiEnd));
    }
};
