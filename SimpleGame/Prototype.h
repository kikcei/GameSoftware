#pragma once
#include "Renderer.h"
#include "LegacyState.h"
#include "LevelOneMap.h"
#include "SceneGraph.h"
#include "WorldMonitoring.h"
#include "RpgMenu.h"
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
        Crystal,
        Board,
        Shop,
        Lantern,
        Barrel,
        Flowers,
        FenceX,
        FenceY
    };

    struct Tile
    {
        Kind kind = Ground;
        float tint = 0;
        bool road = false;
        int village = -1;
        bool bossClearing = false;
        bool plaza = false, market = false, garden = false, gate = false;
    };

    using Key = std::pair<std::int64_t, std::int64_t>;
    using Chunk = std::array<Tile, 256>;
    std::map<Key, Chunk> chunks;
    std::int64_t chunkX = 0, chunkY = 0;
    double localX = LevelOneMap::PlazaX, localY = LevelOneMap::PlazaY;
    float zoom = 1, time = 0;
    bool grid = false;
    bool showRange = true;
    int width = 1280, height = 800;

    struct SpriteAppearance
    {
        Kind kind;
        bool player;
        int enemy = -1;
        int resident = -1;
    };

    SceneGraph scene;
    using FrameClock = std::chrono::steady_clock;

    static double FrameMilliseconds(FrameClock::time_point start, FrameClock::time_point end)
    {
        return std::chrono::duration<double, std::milli>(end - start).count();
    }

    double gameplayMs = 0, societyMs = 0, monitorMs = 0;
    FrameClock::time_point fpsSampleStart;
    unsigned fpsFrameCount = 0;
    bool fpsStarted = false;
    std::string fpsLabel = "프레임: --";
    std::uint64_t nextVisualId = 0;
    LegacyState legacy;
    Models::Repository* modelAssets = nullptr;
    double modelClock = 0;
    std::array<Models::Component, 2> dungeonFloors;

    struct FallenVisual
    {
        unsigned id;
        double x, y;
        float age;
        std::shared_ptr<Models::Component> model;
    };

    std::vector<FallenVisual> fallen;
    Monitoring::Publisher monitoring;
    bool showVillageMap = false, showMinimap = true;
    LevelOneMap farmingMap;

    struct MinimapSpan
    {
        int column, row, length;
        Color tint;
    };

    std::vector<MinimapSpan> minimapSpans;
    float saveTimer = 0, noticeTimer = 10;
    bool savePending = false, resetRegionScene = false;
    bool showJournal = false;
    RpgMenu rpgMenu;
    unsigned dialogueResident = 0;
    float relationshipTimer = 0;
    WorldPosition skillEffectPosition;

    struct QuestDestination
    {
        bool valid = false;
        double x = 0, y = 0;
        std::string name;
    };

    int selectedResident = -1;
    std::string notice =
        "잿빛 마을에 도착했습니다. K에서 첫 스킬을 배우고 동문·남문 밖 사냥터로 나가세요.";

    double WorldX() const
    {
        return static_cast<double>(chunkX) * 16 + localX;
    }

    double WorldY() const
    {
        return static_cast<double>(chunkY) * 16 + localY;
    }

    double CombatX() const
    {
        return legacy.journey.LocalX(chunkX, localX);
    }

    double CombatY() const
    {
        return legacy.journey.LocalY(chunkY, localY);
    }

    double CombatOffsetX() const
    {
        return static_cast<double>(legacy.journey.ActiveRegion().first * 5 - chunkX) * 16;
    }

    double CombatOffsetY() const
    {
        return static_cast<double>(legacy.journey.ActiveRegion().second * 5 - chunkY) * 16;
    }

    bool InHunting() const
    {
        return farmingMap.CombatArea(CombatX(), CombatY());
    }

    void RefreshCombatRegion()
    {
        if (legacy.journey.Select(legacy.combat, chunkX, chunkY))
        {
            farmingMap.Generate(legacy.combat.seed, legacy.journey.Away());
            legacy.combat.Update(0, CombatX(), CombatY(), farmingMap, &legacy.rpg, &legacy.skills);
            BuildMinimap();
            chunks.clear();
            resetRegionScene = true;
            savePending = true;
            Notice(legacy.journey.Away()
                       ? "새 사냥 원정에 들어왔습니다. 보스 3종에 도전하세요."
                       : "마을 지대로 돌아왔습니다. 미회수 원정 보상은 보관됩니다.");
        }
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
        snapshot.playerMana = legacy.skills.Mana();
        snapshot.wardRemaining = legacy.skills.WardRemaining();
        for (unsigned i = 0; i < 3; ++i)
        {
            const auto id = static_cast<PlayerSkills::Id>(i);
            snapshot.skillRanks[i] = legacy.skills.Rank(id);
            snapshot.skillCooldowns[i] = legacy.skills.Remaining(id);
        }
        snapshot.chunks = chunks.size();
        for (const auto& definition : Quests::Catalog())
        {
            Monitoring::Quest quest;
            const auto& journal = legacy.rpg.Journal();
            quest.id = definition.id;
            quest.title = definition.title;
            quest.status = journal.Status(quest.id);
            quest.tracked = quest.id == journal.Tracked();
            quest.choice = journal.Choice(quest.id);
            quest.reward = journal.RewardText(quest.id);
            quest.destination = QuestDirection(quest.id);
            for (std::size_t i = 0; i < definition.objectives.size(); ++i)
            {
                quest.counts.push_back(journal.Count(quest.id, i));
                quest.targets.push_back(definition.objectives[i].target);
            }
            snapshot.quests.push_back(std::move(quest));
        }
        const auto& society = legacy.society;
        snapshot.lettersSent = society.lettersSent;
        snapshot.lettersDelivered = society.lettersDelivered;
        snapshot.conversations = society.conversations;
        snapshot.migrations = society.migrations;
        snapshot.markets.reserve(VillageSociety::VillageCount);
        for (int village = 0; village < VillageSociety::VillageCount; ++village)
        {
            const auto* market = legacy.economy.At(village);
            if (!market)
            {
                continue;
            }
            Monitoring::Market record;
            record.villageId = VillageSociety::Id(village);
            record.specialty = VillageEconomy::Industry(village).specialty;
            record.stock = market->stock;
            record.produced = market->produced;
            record.consumed = market->consumed;
            record.nextCycle = legacy.economy.NextCycle();
            const auto& story = *WorldStories::At(village);
            const auto* bond = society.bonds.Find(story.giver, story.partner);
            record.cooperating = bond && bond->reconciled;
            for (unsigned item = 0; item < 3; ++item)
            {
                record.capacity[item] =
                    VillageEconomy::StorageLimit(static_cast<VillageTrade::Item>(item));
                record.buy[item] =
                    legacy.economy.GetQuote(legacy.rpg, society, village, item, 1).total;
                record.sell[item] =
                    legacy.economy.GetQuote(legacy.rpg, society, village, item + 3, 1).total;
            }
            snapshot.markets.push_back(std::move(record));
        }
        snapshot.npcBonds.reserve(society.bonds.All().size());
        for (const auto& edge : society.bonds.All())
        {
            snapshot.npcBonds.push_back({VillageSociety::ResidentId(edge.first.first),
                                         VillageSociety::ResidentId(edge.first.second),
                                         edge.second.affinity, edge.second.meetings,
                                         edge.second.reconciled});
        }
        snapshot.villages.reserve(VillageSociety::VillageCount);
        const int lastVillage = VillageSociety::VillageCount - 1;
        snapshot.homes.reserve(VillageSociety::HomeOffset(lastVillage) +
                               VillageSociety::LotCount(lastVillage));
        snapshot.news.reserve(VillageSociety::VillageCount * VillageSociety::VillageCount);
        snapshot.mobs.reserve(legacy.combat.enemies.size());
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
            village.houses = VillageSociety::LotCount(i);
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
                const bool northDistrict = left <= center.x + VillageSociety::HalfSize &&
                                           left + 15 >= center.x - VillageSociety::HalfSize &&
                                           top <= center.y + VillageSociety::HalfSize &&
                                           top + 15 >= center.y - VillageSociety::HalfSize;
                const bool starterDistrict = i == 0 && left <= LevelOneMap::VillageEast &&
                                             left + 15 >= 0 && top <= LevelOneMap::VillageSouth &&
                                             top + 15 >= 0;
                if (northDistrict || starterDistrict)
                {
                    village.loaded = true;
                    break;
                }
            }
            snapshot.villages.push_back(std::move(village));
            for (int lot = 0; lot < VillageSociety::LotCount(i); ++lot)
            {
                const auto position = VillageSociety::House(i, lot);
                Monitoring::Home home;
                home.id = VillageSociety::HomeId(i, lot);
                home.villageId = VillageSociety::Id(i);
                home.x = position.x;
                home.y = position.y;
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
        snapshot.npcs.reserve(society.residents.size());
        for (const auto& resident : society.residents)
        {
            const auto home = VillageSociety::House(resident.village, resident.lot);
            Monitoring::Npc npc;
            npc.id = VillageSociety::ResidentId(resident.id);
            // Fill all ownership/count information in the same resident pass.
            // Searching the full population once per house made each capture quadratic.
            snapshot.homes[VillageSociety::HomeOffset(resident.village) + resident.lot].ownerId =
                npc.id;
            auto& village = snapshot.villages[resident.village];
            ++village.residents;
            ++village.npcCount;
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
            npc.playerRelation = legacy.relationships.Score(resident, legacy.rpg);
            npc.playerStanding = NpcRelationships::Label(npc.playerRelation);
            npc.talkingToPlayer = society.InPlayerDialogue(resident.id);
            snapshot.npcs.push_back(std::move(npc));
            if (resident.state == VillageSociety::State::Migrating)
            {
                ++village.departing;
                ++snapshot.villages[resident.destination].incoming;
                snapshot
                    .homes[VillageSociety::HomeOffset(resident.destination) + resident.reservedLot]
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
        for (const auto& enemy : legacy.combat.enemies)
        {
            if (enemy.health <= 0 || (enemy.boss && !legacy.combat.bossAwakened) ||
                (legacy.journey.StageTwo() && enemy.bossArena == 2 &&
                 !legacy.combat.FinalSealOpen()))
            {
                continue;
            }
            const int village = VillageSociety::At(enemy.x + legacy.journey.OriginX(),
                                                   enemy.y + legacy.journey.OriginY());
            if (village >= 0)
            {
                ++snapshot.villages[village].mobCount;
                snapshot.villages[village].atmosphere = "threatened";
            }
            Monitoring::Mob mob;
            mob.id = enemy.id;
            mob.x = enemy.x + legacy.journey.OriginX();
            mob.y = enemy.y + legacy.journey.OriginY();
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

    WorldPosition PlayerPosition() const
    {
        WorldPosition p;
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

    void RespawnAtPlaza()
    {
        chunkX = chunkY = 0;
        localX = LevelOneMap::PlazaX;
        localY = LevelOneMap::PlazaY;
        legacy.combat.Respawn();
        legacy.skills.CancelEffects();
        RefreshCombatRegion();
        monitoring.Record("player_respawned", "플레이어가 잿빛 마을 광장에서 회복했습니다.",
                          VillageSociety::Id(0), "player");
        Notice("쓰러진 뒤 잿빛 마을 광장에서 회복했습니다. 성장 기록은 유지됩니다.");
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

    Tile ResolveHarvestedTile(const Key& key, int index, Tile tile) const
    {
        if ((tile.kind == Crystal || tile.kind == Flowers) &&
            legacy.harvested.count(LegacyState::Harvest(key.first, key.second, index)))
        {
            tile.kind = Ground;
        }
        return tile;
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
                    constexpr int levelChunks = LevelOneMap::Size / 16;
                    static_assert(LevelOneMap::Size % 16 == 0, "Level map must align with chunks");
                    const auto tileWorldX = key.first * 16 + i;
                    const auto tileWorldY = key.second * 16 + j;
                    const auto region = HuntingJourney::TileRegion(tileWorldX, tileWorldY);
                    if (legacy.journey.StageTwo() && region != HuntingJourney::StageTwoRegion())
                    {
                        t.kind = Ground;
                        t.road = true;
                        tiles[j * 16 + i] = t;
                        continue;
                    }
                    if (region == HuntingJourney::Key{0, 0} || HuntingJourney::Expedition(region))
                    {
                        auto terrain = legacy.journey.Terrain(tileWorldX, tileWorldY);
                        switch (terrain)
                        {
                        case LevelOneMap::Terrain::Tree:
                            t.kind = Tree;
                            break;
                        case LevelOneMap::Terrain::Grave:
                            t.kind = Grave;
                            break;
                        case LevelOneMap::Terrain::House:
                            t.kind = House;
                            break;
                        case LevelOneMap::Terrain::Board:
                            t.kind = Board;
                            break;
                        case LevelOneMap::Terrain::Shop:
                            t.kind = Shop;
                            break;
                        case LevelOneMap::Terrain::Lantern:
                            t.kind = Lantern;
                            break;
                        case LevelOneMap::Terrain::Barrel:
                            t.kind = Barrel;
                            break;
                        case LevelOneMap::Terrain::Flowers:
                            t.kind = Flowers;
                            break;
                        case LevelOneMap::Terrain::FenceX:
                            t.kind = FenceX;
                            break;
                        case LevelOneMap::Terrain::FenceY:
                            t.kind = FenceY;
                            break;
                        default:
                            t.kind = Ground;
                            break;
                        }
                        const int mapX = static_cast<int>(tileWorldX - region.first * 80);
                        const int mapY = static_cast<int>(tileWorldY - region.second * 80);
                        t.plaza = terrain == LevelOneMap::Terrain::Plaza;
                        t.market = terrain == LevelOneMap::Terrain::Market;
                        t.garden = terrain == LevelOneMap::Terrain::Garden || t.kind == Flowers;
                        t.bossClearing = LevelOneMap::BossArenaAt(mapX, mapY) >= 0;
                        t.road = terrain == LevelOneMap::Terrain::Path || t.plaza || t.market;
                        t.gate =
                            region == HuntingJourney::Key{0, 0} &&
                            ((mapX == LevelOneMap::VillageEast && mapY == LevelOneMap::EastGateY) ||
                             (mapY == LevelOneMap::VillageSouth &&
                              mapX == LevelOneMap::SouthGateX));
                    }

                    // A clear apron prevents an outer-world prop from sealing a level exit.
                    if (key.first >= -1 && key.first <= levelChunks && key.second >= -1 &&
                        key.second <= levelChunks)
                    {
                        int worldTileX = static_cast<int>(key.first) * 16 + i;
                        int worldTileY = static_cast<int>(key.second) * 16 + j;
                        const bool inside = LevelOneMap::Contains(worldTileX, worldTileY);
                        const bool apron = worldTileX >= -2 &&
                                           worldTileX <= LevelOneMap::Size + 1 &&
                                           worldTileY >= -2 && worldTileY <= LevelOneMap::Size + 1;

                        if (!inside && apron)
                        {
                            t.kind = Ground;
                            t.road = true;
                        }
                    }

                    const auto wx = key.first * 16 + i, wy = key.second * 16 + j;
                    const auto villageTile = VillageSociety::Tile(wx, wy);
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
        return ResolveHarvestedTile(key, index, it->second[index]);
    }

    bool Blocked(double x, double y)
    {
        if (legacy.journey.StageTwo())
        {
            const double lx = x - CombatOffsetX(), ly = y - CombatOffsetY();
            if (lx < 2.5 || ly < 2.5 || lx > 76.5 || ly > 76.5)
            {
                return true;
            }
        }
        double worldX = static_cast<double>(chunkX) * 16 + x;
        double worldY = static_cast<double>(chunkY) * 16 + y;

        const auto region =
            HuntingJourney::TileRegion(static_cast<std::int64_t>(std::floor(worldX)),
                                       static_cast<std::int64_t>(std::floor(worldY)));
        if (region == HuntingJourney::Key{0, 0} || HuntingJourney::Expedition(region))
        {
            const int firstX = static_cast<int>(std::floor(x - .24 + .5));
            const int lastX = static_cast<int>(std::floor(x + .24 + .5));
            const int firstY = static_cast<int>(std::floor(y - .24 + .5));
            const int lastY = static_cast<int>(std::floor(y + .24 + .5));
            for (int row = firstY; row <= lastY; ++row)
            {
                for (int col = firstX; col <= lastX; ++col)
                {
                    const auto tile = At(col, row);
                    if (tile.kind == Ground || tile.kind == Crystal || tile.kind == Flowers)
                    {
                        continue;
                    }
                    const double dx = x - (std::max)(col - .5, (std::min)(x, col + .5));
                    const double dy = y - (std::max)(row - .5, (std::min)(y, row + .5));
                    if (dx * dx + dy * dy <= .24 * .24)
                    {
                        return true;
                    }
                }
            }
            return false;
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

    Actor& PlaceAsset(const std::string& name, const std::string& parent, double x, double y,
                      const std::string& role, unsigned variant = 0)
    {
        Actor& actor = Place(name, parent, x, y, ActorLayer::Object);
        if (modelAssets && modelAssets->Ready())
        {
            const auto id = modelAssets->Role(role, variant);
            if (!id.empty() && (!actor.model || actor.model->meshId != id))
            {
                actor.model = std::make_shared<Models::Component>();
                actor.model->meshId = id;
                actor.model->autoLocomotion = false;
            }
        }
        actor.inView = [this](const Actor& object)
        {
            const auto& p = object.WorldTransform();
            return OnScreen(p.x, p.y, 400);
        };
        actor.onDraw = [this](Renderer& r, const Actor& object)
        {
            if (!object.model)
            {
                return;
            }
            const auto& p = object.WorldTransform();
            const auto screen = Project(p.x, p.y);
            r.ModelSystem().Queue(*object.model,
                                  {screen.x, screen.y,
                                   static_cast<float>((p.x - localX + p.y - localY) * .6123724),
                                   static_cast<float>(p.scale), zoom},
                                  p.x - CombatOffsetX(), p.y - CombatOffsetY(), modelClock);
        };
        return actor;
    }

    void DrawGroundChunk(Renderer& r, const Actor& actor, const Chunk& tiles)
    {
        const auto& pose = actor.WorldTransform();
        const float scale = zoom * static_cast<float>(pose.scale);
        const float extentX = std::abs(48 * scale + .35f) + 1;
        const float extentY = std::abs(24 * scale + .2f) + 1;
        for (int i = 0; i < 256; ++i)
        {
            const auto& tile = tiles[i];
            const Point p = Project(pose.x + (i % 16) * pose.scale, pose.y + (i / 16) * pose.scale);
            // A ground diamond has no tall model. Prop actors use their own wider culling.
            if (p.x + extentX < 0 || p.x - extentX > width || p.y + extentY < 0 ||
                p.y - extentY > height)
            {
                continue;
            }
            Color c = tile.road ? Color(.32f + tile.tint * .045f, .31f + tile.tint * .04f,
                                        .27f + tile.tint * .035f)
                                : Color(.13f + tile.tint * .045f, .22f + tile.tint * .05f,
                                        .20f + tile.tint * .04f);
            if (legacy.journey.StageTwo())
            {
                c = Color(.25f + tile.tint * .05f, .24f + tile.tint * .04f,
                          .31f + tile.tint * .05f);
            }
            if (tile.village >= 0 && !tile.road)
            {
                c = Color(.24f + tile.tint * .035f, .29f + tile.tint * .035f, .23f);
            }
            if (tile.plaza)
            {
                c = Color(.43f + tile.tint * .055f, .41f + tile.tint * .05f, .34f);
            }
            if (tile.market)
            {
                c = Color(.48f + tile.tint * .04f, .37f + tile.tint * .03f, .27f);
            }
            if (tile.garden)
            {
                c = Color(.23f + tile.tint * .04f, .38f + tile.tint * .04f, .25f);
            }
            if (tile.bossClearing && !tile.road)
            {
                c = Color(.28f + tile.tint * .04f, .25f + tile.tint * .04f, .32f);
            }
            if (tile.gate)
            {
                c = Color(.62f, .47f, .28f);
            }
            bool modelFloor = false;
            if (legacy.journey.StageTwo() && !grid && modelAssets && modelAssets->Ready())
            {
                const unsigned variant =
                    (i + (static_cast<int>(pose.x) + static_cast<int>(pose.y))) % 5 == 0 ? 1 : 0;
                auto& floor = dungeonFloors[variant];
                if (floor.meshId.empty())
                {
                    floor.meshId = modelAssets->Role("stage2_floor", variant);
                    floor.autoLocomotion = false;
                }
                const double x = pose.x + (i % 16) * pose.scale, y = pose.y + (i / 16) * pose.scale;
                modelFloor = r.ModelSystem().Queue(
                    floor,
                    {p.x, p.y, static_cast<float>((x - localX + y - localY) * .6123724),
                     static_cast<float>(pose.scale), zoom},
                    x, y, modelClock);
            }
            if (!modelFloor)
            {
                Diamond(r, p, 48 * scale + .35f, 24 * scale + .2f, c);
            }
            if (grid)
            {
                r.Line({p.x - 48 * scale, p.y}, {p.x, p.y - 24 * scale}, 1,
                       Color(.55f, .72f, .61f, .25f));
                r.Line({p.x, p.y - 24 * scale}, {p.x + 48 * scale, p.y}, 1,
                       Color(.55f, .72f, .61f, .25f));
            }
        }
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
        if ((o.kind == FenceX || o.kind == FenceY) &&
            (!legacy.journey.StageTwo() || !actor.model || !r.ModelSystem().enabled ||
             !r.ModelSystem().Ready()))
        {
            const double dx = o.kind == FenceX ? .5 : 0;
            const double dy = o.kind == FenceY ? .5 : 0;
            const auto a = Project(transform.x - dx, transform.y - dy);
            const auto b = Project(transform.x + dx, transform.y + dy);
            r.Line({a.x, a.y - 17 * s}, {b.x, b.y - 17 * s}, 5 * s, Color(.42f, .31f, .21f));
            r.Line({a.x, a.y - 29 * s}, {b.x, b.y - 29 * s}, 5 * s, Color(.53f, .40f, .27f));
            r.Line({x, y}, {x, y - 34 * s}, 7 * s, Color(.32f, .23f, .17f));
            return;
        }
        if (o.kind == Board)
        {
            r.Line({x - 12 * s, y}, {x - 12 * s, y - 37 * s}, 5 * s, Color(.35f, .24f, .16f));
            r.Line({x + 12 * s, y}, {x + 12 * s, y - 37 * s}, 5 * s, Color(.35f, .24f, .16f));
            r.Rect(x - 16 * s, y - 38 * s, 32 * s, 22 * s, Color(.52f, .37f, .22f));
            r.Rect(x - 11 * s, y - 34 * s, 22 * s, 13 * s, Color(.89f, .77f, .53f));
            return;
        }
        if (o.kind != Flowers)
        {
            const float shadow = o.kind == House || o.kind == Shop ? 42 : 19;
            r.Ellipse(x + 4 * s, y + 3 * s, shadow * s, 8 * s, Color(.025f, .04f, .05f, .38f));
        }

        if (actor.model &&
            r.ModelSystem().Queue(
                *actor.model,
                {x, y, static_cast<float>((transform.x - localX + transform.y - localY) * .6123724),
                 static_cast<float>(transform.scale), zoom},
                transform.x - CombatOffsetX(), transform.y - CombatOffsetY(), modelClock))
        {
            // Gameplay markers are composited after the opaque model pass.
            if (o.enemy >= 0)
            {
                const auto& enemy = legacy.combat.enemies[o.enemy];
                const float size = enemy.boss ? (legacy.journey.StageTwo() ? 1.15f : 2.f) : 1.f;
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
            float size = enemy.boss ? (legacy.journey.StageTwo() ? 1.15f : 2.f) : 1.f;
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
        else if (o.player || o.resident >= 0)
        {
            const bool citizen = o.resident >= 0;
            int mood = citizen ? legacy.society.residents[o.resident].personality : legacy.mood;
            Color feeling = mood == 1
                                ? Color(.62f, .51f, .83f)
                                : (mood == 2 ? Color(.96f, .72f, .35f) : Color(.65f, .94f, .78f));

            // Cloaked traveler with a staff and warm lantern.
            r.Line({x - 5 * s, y - 4 * s}, {x - 6 * s, y - 14 * s}, 4 * s, Color(.17f, .19f, .22f));
            r.Line({x + 5 * s, y - 4 * s}, {x + 4 * s, y - 14 * s}, 4 * s, Color(.17f, .19f, .22f));
            r.Triangle({x, y - 44 * s}, {x - 15 * s, y - 9 * s}, {x + 14 * s, y - 9 * s},
                       citizen ? Color(.32f + mood * .08f, .44f, .52f - mood * .08f)
                               : Color(.48f, .28f, .35f));
            r.Triangle({x, y - 40 * s}, {x, y - 9 * s}, {x + 14 * s, y - 9 * s},
                       citizen ? Color(.20f, .27f, .34f) : Color(.28f, .17f, .25f));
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
        else if (o.kind == Lantern)
        {
            r.Line({x, y}, {x, y - 25 * s}, 4 * s, Color(.38f, .29f, .22f));
            r.Rect(x - 4 * s, y - 28 * s, 8 * s, 8 * s, Color(1.f, .72f, .35f, 1, 3));
        }
        else if (o.kind == Barrel)
        {
            r.Rect(x - 8 * s, y - 13 * s, 16 * s, 13 * s, Color(.49f, .33f, .20f));
            r.Ellipse(x, y - 13 * s, 8 * s, 4 * s, Color(.62f, .44f, .27f));
        }
        else if (o.kind == Flowers)
        {
            r.Ellipse(x, y - 3 * s, 10 * s, 4 * s, Color(.31f, .48f, .25f));
            r.Ellipse(x - 4 * s, y - 6 * s, 3 * s, 3 * s, Color(.82f, .58f, .38f));
            r.Ellipse(x + 4 * s, y - 8 * s, 3 * s, 3 * s, Color(.80f, .56f, .75f));
        }
        else if (o.kind == House || o.kind == Shop)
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
        if (drop.kind == DropKind::Herb)
        {
            tint = Color(.40f, .82f, .39f);
        }
        else if (drop.kind == DropKind::Essence)
        {
            tint = Color(.78f, .49f, .96f, 1, 1.5f);
        }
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
        if (shot.hazard)
        {
            const Color tint =
                shot.warning > 0 ? Color(.95f, .73f, .23f, .8f) : Color(.85f, .25f, .18f, .9f);
            WorldRing(r, transform.x + static_cast<double>(chunkX) * 16,
                      transform.y + static_cast<double>(chunkY) * 16, shot.radius, tint,
                      shot.warning > 0);
            return;
        }
        Point p = Project(transform.x, transform.y);
        Point tail = Project(transform.x - shot.vx * .035 * transform.scale,
                             transform.y - shot.vy * .035 * transform.scale);
        p.y -= 15 * s;
        tail.y -= 15 * s;
        Color tint =
            shot.hostile ? Color(.95f, .27f, .20f, 1, 2.f) : Color(.43f, .85f, .97f, 1, 2.4f);
        if (!shot.hostile && shot.focus == FocusKind::Ash)
        {
            tint = Color(.98f, .55f, .22f, 1, 2.4f);
        }
        else if (!shot.hostile && shot.focus == FocusKind::Spirit)
        {
            tint = Color(.69f, .44f, .96f, 1, 2.4f);
        }
        if (!shot.hostile && shot.skill)
        {
            tint = Color(.98f, .87f, .46f, 1, 2.8f);
        }
        r.Line(tail, p, 3 * s, tint);
        r.Ellipse(p.x, p.y, 3.5f * s, 3.5f * s, tint);
    }

    Color MinimapTint(int column, int row) const
    {
        if (LevelOneMap::BossArenaAt(column, row) >= 0)
        {
            return Color(.36f, .32f, .40f);
        }
        const auto tile = farmingMap.At(column, row);
        const bool blocked = LevelOneMap::IsSolid(tile);
        const bool road = tile == LevelOneMap::Terrain::Path || tile == LevelOneMap::Terrain::Plaza;
        if (legacy.journey.Away() || !LevelOneMap::IsVillage(column, row))
        {
            return blocked ? Color(.09f, .14f, .13f)
                           : (road ? Color(.39f, .37f, .27f) : Color(.21f, .30f, .25f));
        }
        if (blocked)
        {
            return Color(.32f, .24f, .16f);
        }
        if (LevelOneMap::IsMarket(column, row))
        {
            return Color(.76f, .54f, .36f);
        }
        if (LevelOneMap::IsGarden(column, row))
        {
            return Color(.42f, .62f, .39f);
        }
        return road ? Color(.68f, .63f, .43f) : Color(.47f, .48f, .31f);
    }

    void BuildMinimap()
    {
        minimapSpans.clear();
        for (int row = 0; row < LevelOneMap::Size; ++row)
        {
            for (int column = 0; column < LevelOneMap::Size;)
            {
                const Color tint = MinimapTint(column, row);
                int end = column + 1;
                for (; end < LevelOneMap::Size; ++end)
                {
                    const Color next = MinimapTint(end, row);
                    if (next.r != tint.r || next.g != tint.g || next.b != tint.b)
                    {
                        break;
                    }
                }
                minimapSpans.push_back({column, row, end - column, tint});
                column = end;
            }
        }
    }

    void DrawLevelMap(Renderer& r)
    {
        if (showVillageMap || !LevelOneMap::Contains(CombatX(), CombatY()))
        {
            DrawVillageGuide(r);
            return;
        }
        if (!showMinimap || width < 580 || height < 400 || showJournal)
        {
            return;
        }

        float x = static_cast<float>(width) - 178;
        float y = 60;
        r.Rect(x - 12, y, 170, 192, Color(.045f, .065f, .08f, .95f));
        r.Text(x, y + 21, legacy.journey.Away() ? "원정 사냥터" : "잿빛 마을과 숲",
               Color(.76f, .79f, .64f));

        constexpr float scale = 128.f / LevelOneMap::Size;
        for (const auto& span : minimapSpans)
        {
            r.Rect(x + span.column * scale, y + 32 + span.row * scale, span.length * scale, scale,
                   span.tint);
        }

        const auto marker = [&](double tileX, double tileY, float radius, Color tint)
        {
            r.Ellipse(x + static_cast<float>(tileX + .5) * scale,
                      y + 32 + static_cast<float>(tileY + .5) * scale, radius, radius, tint);
        };
        if (!legacy.journey.Away())
        {
            marker(LevelOneMap::VillageEast, LevelOneMap::EastGateY, 4, Color(.98f, .78f, .32f));
            marker(LevelOneMap::SouthGateX, LevelOneMap::VillageSouth, 4, Color(.98f, .78f, .32f));
        }
        for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
        {
            const auto arena = LevelOneMap::BossArena(i);
            marker(arena.x, arena.y, 4, BossArenaColor(i));
        }
        marker(CombatX(), CombatY(), 3, Color(1, .97f, .85f));
        const auto target = QuestTarget(legacy.rpg.Journal().Tracked());
        const double tx = target.x - legacy.journey.OriginX(),
                     ty = target.y - legacy.journey.OriginY();
        if (target.valid && LevelOneMap::Contains(tx, ty))
        {
            marker(tx, ty, 5, Color(.78f, .53f, 1));
        }

        const auto legend = r.FitText("보라 의뢰 / 원 보스", 148);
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
        const auto target = QuestTarget(legacy.rpg.Journal().Tracked());
        const int targetVillage = target.valid ? VillageSociety::At(target.x, target.y) : -1;
        std::array<unsigned, VillageSociety::VillageCount> populations = {};
        unsigned pendingLetters = 0;
        for (const auto& resident : legacy.society.residents)
        {
            ++populations[resident.village];
            pendingLetters += resident.state == VillageSociety::State::CourierOut;
        }
        for (int i = 0; i < VillageSociety::VillageCount; ++i)
        {
            const auto center = VillageSociety::Center(i);
            const auto distance =
                static_cast<std::int64_t>(std::hypot(WorldX() - center.x, WorldY() - center.y));
            const std::string line =
                std::string(targetVillage == i ? "> " : "") + VillageSociety::Name(i) + " " +
                std::to_string(populations[i]) + "명 / " +
                (current == i ? "현재 위치" : std::to_string(distance) + "타일");
            text(112 + i * 25.f, line,
                 targetVillage == i ? Color(.78f, .53f, 1)
                 : current == i     ? Color(.96f, .79f, .46f)
                                    : Color(.76f, .80f, .73f));
        }
        text(294, target.valid ? "> " + target.name : "이웃 마을 경계까지 걷기 약 20초",
             Color(.58f, .69f, .66f));
        text(320,
             "배달 중 " + std::to_string(pendingLetters) + " / 이사 완료 " +
                 std::to_string(legacy.society.migrations),
             Color(.58f, .69f, .66f));
    }

    void DrawFarmingGuide(Renderer& r)
    {
        if (legacy.journey.StageTwo())
        {
            r.Rect(20, 306, 366, 130, Color(.045f, .065f, .08f, .94f));
            r.Text(36, 330, "2단계: 봉인된 연금원", Color(.8f, .65f, 1));
            const std::string seals =
                "봉인 해제 " +
                std::to_string(legacy.combat.SealActive(0) + legacy.combat.SealActive(1)) + " / 2";
            r.Text(36, 356, seals.c_str(), Color(.8f, .85f, .8f));
            r.Text(36, 382,
                   legacy.combat.bossDefeated      ? "기사대장 처치 완료! 포털로 귀환하세요."
                   : legacy.combat.FinalSealOpen() ? "남동쪽 기사대장 구역으로 이동하세요."
                                                   : "동쪽·중앙 수비대장 처치 후 E로 봉인 해제",
                   Color(.8f, .85f, .8f));
            r.Text(36, 408, "입구 (8, 11): E 귀환 / R: 마을 귀환", Color(.7f, .75f, .8f));
            return;
        }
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
        if (NearPortal())
        {
            r.Text(400, 48,
                   legacy.journey.StageTwo() ? "E: 마을로 귀환" : "E: 2단계 포털 (권장 Lv.6~10)",
                   Color(.8f, .7f, 1));
        }
        float panel = (std::min)(366.f, width - 40.f);
        r.Rect(20, 20, panel, 270, Color(.045f, .065f, .08f, .94f));
        r.Rect(20, 20, 3, 270, accent);
        const bool hunting = InHunting();
        const int village = VillageSociety::At(WorldX(), WorldY());
        std::string district = legacy.journey.StageTwo()
                                   ? (hunting ? "2단계 / 봉인된 연금원" : "2단계 / 안전 전실")
                               : hunting ? "사냥터 / 잿빛 숲"
                                         : "마을 밖 / 이동로";
        if (legacy.journey.Away())
        {
            const auto region = legacy.journey.ActiveRegion();
            district = "원정 사냥터 (" + std::to_string(region.first) + ", " +
                       std::to_string(region.second) + ")";
        }
        if (village >= 0)
        {
            district = VillageSociety::Name(village);
            district += LevelOneMap::IsMarket(WorldX(), WorldY())   ? " / 연금술 장터"
                        : LevelOneMap::IsGarden(WorldX(), WorldY()) ? " / 약초 정원"
                                                                    : " / 안전";
        }
        label(36, 43, district, ink, panel - 28);
        std::ostringstream line;
        line << "레벨 " << combat.level << " / 무기 +" << combat.weaponRank;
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
        if (combat.level == 50)
        {
            line << "명성 " << std::fixed << std::setprecision(0) << combat.renown;
        }
        else
        {
            line << "경험치 " << combat.experience << " / " << combat.ExperienceNeeded();
        }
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
        if (combat.bossAwakened)
        {
            line << "보스 처치 " << combat.BossesDefeated() << " / " << LevelOneMap::BossArenaCount;
        }
        else
        {
            line << "보스 해금 " << combat.kills << " / " << combat.BossKillsRequired();
        }
        if (legacy.journey.Away())
        {
            line << " / 원정 완료 " << legacy.journey.Completed();
        }
        label(36, 206,
              combat.bossDefeated ? (legacy.journey.StageTwo() ? "2단계 완료 / 입구 포털로 귀환"
                                                               : "1단계 완료 / 광장 동쪽 포털 E")
                                  : line.str(),
              accent, panel - 28);
        const int arenaIndex = LevelOneMap::BossArenaAt(CombatX(), CombatY());
        std::string objective =
            hunting ? combat.FarmingObjective() : "R 마을 광장 / 동문·남문 밖은 사냥터";
        if (arenaIndex >= 0)
        {
            objective = farmingMap.ArenaName(arenaIndex);
            objective += combat.BossArenaDefeated(arenaIndex) ? " / 완료"
                         : combat.bossAwakened                ? " / 보스 구역"
                                                              : " / 잠김";
        }
        label(36, 228, objective, ink, panel - 28);
        label(36, 252,
              std::string(RpgProgress::FocusName(legacy.rpg.Build().focus)) + " / K 스킬 / 마력 " +
                  std::to_string(static_cast<int>(legacy.skills.Mana())),
              muted, panel - 28);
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
            label(x + 16, y + 24, "주민 정보 / J 닫기", accent, w - 30);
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
                const int relation = legacy.relationships.Score(resident, legacy.rpg);
                label(x + 16, y + 172,
                      "플레이어와 관계 " + std::to_string(relation) + " / " +
                          NpcRelationships::Label(relation),
                      accent, w - 30);
            }
            else
            {
                label(x + 16, y + 55, "가까운 주민에게 E 키로 말을 걸어 보세요.", ink, w - 30);
            }
        }

        if (height >= 700 && width >= 800 && !rpgMenu.Open())
        {
            const float x = 20, y = height - 211.f, w = (std::min)(680.f, width - 40.f);
            r.Rect(x, y, w, 46, Color(.045f, .065f, .08f, .94f));
            std::string heading = "마력 " + std::to_string(static_cast<int>(legacy.skills.Mana())) +
                                  "/100 / K 스킬 성장 " +
                                  std::to_string(legacy.skills.FreePoints(legacy.combat.level)) +
                                  "점";
            if (legacy.skills.WardRemaining() > 0)
            {
                heading +=
                    " / 보호막 " +
                    std::to_string(static_cast<int>(std::ceil(legacy.skills.WardRemaining()))) +
                    "초";
            }
            label(x + 12, y + 19, heading, accent, w - 24);
            std::string skills;
            for (unsigned i = 0; i < 3; ++i)
            {
                const auto id = static_cast<PlayerSkills::Id>(i);
                if (i)
                {
                    skills += " / ";
                }
                skills += std::string(PlayerSkills::Key(id)) + " " + PlayerSkills::Name(id) + " ";
                skills += legacy.skills.StateLabel(id);
            }
            label(x + 12, y + 38, skills, ink, w - 24);
        }

        float bottom = static_cast<float>(height) - 111;
        r.Rect(20, bottom, width - 40.f, 91, Color(.045f, .065f, .08f, .95f));
        label(36, bottom + 20,
              "WASD 이동 / Shift 달리기 / 자동 공격·습득 / Z·X·V 스킬 / K 스킬 성장 / Q 사거리",
              ink, width - 70.f);
        label(36, bottom + 40,
              "E 교류·채집 / I 장비·성장 / L 의뢰 / C 제작 / B 상점 / J 주민 / N 미니맵 / M 마을 / "
              "R 광장 "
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

        std::string hint = noticeTimer > 0 ? notice : "";
        if (hint.empty())
        {
            if (ShopVillage() >= 0)
            {
                hint = "E / B 상점 · 우체국 L 지역 의뢰 · 장터 C 제작";
            }
            else if (NearAlchemyBench())
            {
                hint = "E / C 연금술 제작 · B로 상점 상품을 확인하세요.";
            }
            else if (NearQuestContact())
            {
                hint = "E / L 에린의 치료 의뢰 · I 소지품과 성장 선택";
            }
        }
        if (!hint.empty() && height > 400)
        {
            float w = (std::min)(710.f, width - 40.f), x = (width - w) * .5f;
            r.Rect(x, bottom - 44, w, 30, Color(.06f, .09f, .10f, .94f));
            label(x + 12, bottom - 24, hint, ink, w - 24);
        }
    }

    bool NearAlchemyBench() const
    {
        return std::hypot(WorldX() - 23, WorldY() - 7) <= 2.2 ||
               std::hypot(WorldX() - 30, WorldY() - 7) <= 2.2;
    }

    int ShopVillage() const
    {
        if (std::hypot(WorldX() - 30, WorldY() - 7) <= 2.2)
        {
            return 0;
        }
        for (int village = 0; village < VillageSociety::VillageCount; ++village)
        {
            const auto post = VillageSociety::PostOffice(village);
            if (std::hypot(WorldX() - post.x, WorldY() - post.y) <= 2.4)
            {
                return village;
            }
        }
        return -1;
    }

    bool NearQuestStation() const
    {
        const auto post = VillageSociety::PostOffice(0);
        return std::hypot(WorldX() - 10, WorldY() - 13) <= 2.2 ||
               std::hypot(WorldX() - post.x, WorldY() - post.y) <= 2.2;
    }

    bool NearQuestContact() const
    {
        if (NearQuestStation())
        {
            return true;
        }
        const auto* resident = legacy.society.FindResident(RpgProgress::GiverId);
        return resident &&
               std::hypot(WorldX() - resident->position.x, WorldY() - resident->position.y) <= 2.4;
    }

    int RegionalQuestVillage() const
    {
        if (NearQuestStation())
        {
            return 0;
        }
        for (int village = 0; village < VillageSociety::VillageCount; ++village)
        {
            const auto post = VillageSociety::PostOffice(village);
            if (std::hypot(WorldX() - post.x, WorldY() - post.y) <= 2.4)
            {
                return village;
            }
        }
        return -1;
    }

    RpgMenu::Context MenuContext() const
    {
        RpgMenu::Context context;
        context.questContact = NearQuestContact();
        context.questBoard = NearQuestStation();
        context.bench = NearAlchemyBench();
        const int shopVillage = ShopVillage();
        const int currentVillage = VillageSociety::At(WorldX(), WorldY());
        context.shop = shopVillage >= 0;
        context.marketVillage = shopVillage >= 0      ? shopVillage
                                : currentVillage >= 0 ? currentVillage
                                                      : 0;
        context.economy = &legacy.economy;
        context.relations = &legacy.relationships;
        context.skills = &legacy.skills;
        context.questDestination = QuestDirection(rpgMenu.SelectedQuest());
        context.society = &legacy.society;
        context.regionalVillage = RegionalQuestVillage();
        if (legacy.society.InPlayerDialogue(dialogueResident))
        {
            context.speaker = legacy.society.FindResident(dialogueResident);
        }
        context.nearSpeaker =
            context.speaker && std::hypot(WorldX() - context.speaker->position.x,
                                          WorldY() - context.speaker->position.y) <= 2.4;
        return context;
    }

    QuestDestination QuestTarget(const std::string& id) const
    {
        const auto& journal = legacy.rpg.Journal();
        if (journal.Phase(id) == Quests::Phase::Completed)
        {
            return {false, 0, 0, "의뢰 완료"};
        }
        const auto* definition = Quests::Find(id);
        const auto next = journal.NextObjective(id);
        if (definition && definition->region >= 0)
        {
            const auto& story = *WorldStories::At(definition->region);
            if (journal.Phase(id) != Quests::Phase::Active)
            {
                return {true, WorldStories::PostX(story.village), WorldStories::StreetY - 3.,
                        std::string(VillageSociety::Name(story.village)) +
                            " 우체국 / 당사자에게 수락·보고"};
            }
            if (next < definition->objectives.size())
            {
                const auto& objective = definition->objectives[next];
                if (objective.kind == Quests::Goal::NamedTalk ||
                    objective.kind == Quests::Goal::ReconcileBond)
                {
                    const auto* resident = legacy.society.FindResident(
                        objective.kind == Quests::Goal::NamedTalk ? objective.subject
                                                                  : story.giver);
                    if (resident)
                    {
                        return {true, resident->position.x, resident->position.y,
                                VillageSociety::ResidentName(*resident) +
                                    (objective.kind == Quests::Goal::ReconcileBond
                                         ? " / E 협력 중재"
                                         : " / E 대화")};
                    }
                }
                if (objective.kind == Quests::Goal::Visit)
                {
                    return {true, objective.x, objective.y, objective.text};
                }
                if (objective.hint == Quests::Hint::Hunt || objective.kind == Quests::Goal::Herb)
                {
                    if (legacy.journey.Away())
                    {
                        return {false, 0, 0, "현재 원정에서 목표 처치·재료 전리품 습득"};
                    }
                    // The north expedition's existing road reaches the southern edge at local x=40.
                    const int regionX =
                        static_cast<int>(WorldStories::CenterX(story.village)) / LevelOneMap::Size;
                    return {true, regionX * LevelOneMap::Size + 40., -81,
                            "마을 북쪽 원정 / 사냥·재료 전리품"};
                }
            }
        }
        if (definition && journal.Phase(id) == Quests::Phase::Active &&
            next < definition->objectives.size() &&
            definition->objectives[next].kind == Quests::Goal::NpcTalk)
        {
            return {false, 0, 0, "주민 근처 E로 대화"};
        }
        switch (journal.NextHint(id))
        {
        case Quests::Hint::Market:
            return {true, 30, 9, "연금술 장터"};
        case Quests::Hint::Garden:
            return {true, 31, 23, "약초 정원 / 초록 전리품"};
        case Quests::Hint::Bench:
            return {true, 23, 7, "연금술 제작대 / C"};
        case Quests::Hint::Skills:
            return {false, 0, 0, "K에서 스킬 한 종 습득"};
        case Quests::Hint::Boss:
            if (legacy.combat.bossAwakened)
            {
                for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
                {
                    if (!(journal.BossMask() & (1u << i)))
                    {
                        const auto arena = LevelOneMap::BossArena(i);
                        return {true, legacy.journey.OriginX() + arena.x,
                                legacy.journey.OriginY() + arena.y, arena.name};
                    }
                }
            }
            // Locked bosses use the existing twelve-kill unlock.
        case Quests::Hint::Hunt:
            if (legacy.journey.Away())
            {
                return {false, 0, 0, "현재 원정에서 사냥·스킬 사용"};
            }
            return {true, LevelOneMap::VillageEast + 4., LevelOneMap::EastGateY,
                    "동문 밖 사냥터 / 보스는 12마리 후 해금"};
        default:
            return {true, 10, 13,
                    id == QuestIds::Erin ? "광장 게시판 또는 에린에게 보고" : "잿빛 마을 게시판"};
        }
    }

    std::string QuestDirection(const std::string& id) const
    {
        const auto target = QuestTarget(id);
        if (!target.valid)
        {
            return target.name;
        }
        return target.name + " (" + std::to_string(static_cast<long long>(target.x)) + "," +
               std::to_string(static_cast<long long>(target.y)) + ") / " +
               std::to_string(
                   static_cast<long long>(std::hypot(WorldX() - target.x, WorldY() - target.y))) +
               "타일";
    }

    void ObserveQuests()
    {
        if (!legacy.CanSave())
        {
            return;
        }
        auto& journal = legacy.rpg.Journal();
        journal.Event(Quests::Goal::RegularKill, legacy.combat.TakeRegularDefeats());
        unsigned bosses = 0;
        for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
        {
            if (legacy.combat.BossArenaDefeated(i))
            {
                bosses |= 1u << i;
            }
        }
        journal.Observe(WorldX(), WorldY(), legacy.skills.SpentPoints() > 0 ? 1u : 0u, bosses);
        for (const auto& id : journal.TakeUpdates())
        {
            const auto& definition = *Quests::Find(id);
            const bool ready = journal.Phase(id) == Quests::Phase::Ready;
            monitoring.Record(ready ? "quest_ready" : "quest_updated",
                              std::string(definition.title) + ": " + journal.Status(id),
                              VillageId(chunkX, chunkY), id);
            if (ready)
            {
                Notice(std::string(definition.title) +
                       " 목표 달성! L에서 보고 장소와 보상을 확인하세요.");
            }
        }
    }

    void RecordRelationship(const VillageSociety::Resident& resident, int before,
                            const std::string& reason)
    {
        monitoring.Record("npc_relationship",
                          VillageSociety::ResidentName(resident) + ": " + reason + " / 관계 " +
                              std::to_string(before) + " → " +
                              std::to_string(legacy.relationships.Score(resident, legacy.rpg)),
                          VillageSociety::Id(resident.village),
                          VillageSociety::ResidentId(resident.id));
    }

    bool ObserveRelationship(const VillageSociety::Resident& resident)
    {
        const int before = legacy.relationships.Score(resident, legacy.rpg);
        if (!legacy.relationships.Observe(resident, legacy.rpg))
        {
            return false;
        }
        RecordRelationship(resident, before, "전해 들은 의뢰 결과를 기억했습니다.");
        return true;
    }

    void RecordNewLessons(unsigned before)
    {
        const unsigned learned = legacy.combat.LearnedLessons() & ~before;
        for (unsigned i = 0; i < static_cast<unsigned>(LevelOneCombat::Lesson::Count); ++i)
        {
            if (learned & (1u << i))
            {
                monitoring.Record(
                    "farming_lesson",
                    LevelOneCombat::LessonTitle(static_cast<LevelOneCombat::Lesson>(i)),
                    VillageId(chunkX, chunkY), "player");
            }
        }
    }

    struct CombatObservation
    {
        int level, weapon, kills;
        bool cleared, awakened;
        unsigned lessons;
    };

    CombatObservation ObserveCombat() const
    {
        const auto& combat = legacy.combat;
        return {combat.level,        combat.weaponRank,   combat.kills,
                combat.bossDefeated, combat.bossAwakened, combat.LearnedLessons()};
    }

    void RecordCombatChanges(const CombatObservation& before)
    {
        for (const auto& enemy : legacy.combat.TakeVisualDefeats())
        {
            auto* actor = scene.Find("enemy/" + std::to_string(enemy.id));
            auto model = actor && actor->model ? std::make_shared<Models::Component>(*actor->model)
                                               : std::make_shared<Models::Component>();
            if (model->meshId.empty() && modelAssets)
            {
                model->meshId = modelAssets->Role(
                    enemy.boss ? "stage2_boss" : "stage2_mob",
                    enemy.boss ? static_cast<unsigned>(enemy.bossArena) : enemy.id);
            }
            model->actionClip = "Death";
            model->actionLoop = false;
            model->manualHeading = false;
            model->animation.keepRootRotation = true;
            model->animation.keepBakedJumpHeight = true;
            if (fallen.size() >= 32)
            {
                fallen.erase(fallen.begin());
            }
            fallen.push_back({enemy.id, enemy.x, enemy.y, 0, model});
        }
        ObserveQuests();
        const auto& combat = legacy.combat;
        RecordNewLessons(before.lessons);
        if (combat.kills > before.kills)
        {
            monitoring.Record("mob_defeated",
                              std::to_string(combat.kills - before.kills) +
                                  "마리의 적을 처치했습니다.",
                              VillageId(chunkX, chunkY));
        }
        if (!before.awakened && combat.bossAwakened)
        {
            monitoring.Record("boss_awakened", "사냥터의 보스 구역 3곳이 열렸습니다.",
                              VillageId(3, 3));
            Notice("보스 구역 3곳이 열렸습니다. 미니맵의 붉은 표식을 확인하세요.");
        }
        if (!before.cleared && combat.bossDefeated)
        {
            monitoring.Record("boss_defeated", "보스 3종을 모두 처치했습니다.", VillageId(3, 3));
            Notice(legacy.journey.StageTwo()
                       ? "2단계 완료! 기사대장을 처치했습니다. 입구 포털로 귀환하세요."
                       : "구역 완료! 광장 동쪽 포털에서 2단계 연금원에 도전하세요.");
        }
        else if (combat.level > before.level)
        {
            Notice("레벨 상승! I 능력과 K 스킬 포인트를 확인하세요. 스킬 포인트는 5레벨마다 "
                   "늘어납니다.");
        }
        else if (combat.weaponRank > before.weapon)
        {
            Notice("무기 조각을 흡수해 발사체 공격력이 증가했습니다.");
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
            const bool character = appearance.player || appearance.resident >= 0;
            const std::string& identity = name;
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
                    actor.model->civilianWalk = appearance.resident >= 0;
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
                    const auto& enemy = legacy.combat.enemies[appearance.enemy];
                    role = legacy.journey.StageTwo() ? (enemy.boss ? "stage2_boss" : "stage2_mob")
                                                     : (enemy.boss ? "boss" : "mob");
                    variant = enemy.boss ? static_cast<unsigned>(enemy.bossArena) : enemy.id;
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
                    case Shop:
                        role = "shop";
                        break;
                    case Lantern:
                        role = "lantern";
                        break;
                    case Barrel:
                        role = "barrel";
                        break;
                    case Flowers:
                        role = "flowers";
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
                if (legacy.journey.StageTwo() &&
                    (appearance.kind == FenceX || appearance.kind == FenceY))
                {
                    role = variant % 5 == 0 ? "stage2_column" : "stage2_wall";
                }
                const auto meshId = modelAssets->Role(role, variant);
                if (!meshId.empty())
                {
                    actor.model = std::make_shared<Models::Component>();
                    actor.model->meshId = meshId;
                }
            }
        }
        if (actor.model && legacy.journey.StageTwo() &&
            (appearance.kind == FenceX || appearance.kind == FenceY))
        {
            const double mapX = x - CombatOffsetX();
            actor.model->heading =
                (mapX < 2 || mapX >= 78 || std::abs(mapX - 28) < .1 || std::abs(mapX - 44) < .1)
                    ? 1.570796327f
                    : 0;
        }
        if (actor.model && appearance.enemy >= 0 && legacy.journey.StageTwo())
        {
            const auto& enemy = legacy.combat.enemies[appearance.enemy];
            auto& model = *actor.model;
            model.combatant = true;
            model.actionLoop = false;
            model.manualHeading = false;
            model.actionClip.clear();
            const int role = enemy.boss ? enemy.bossArena : static_cast<int>(enemy.id % 3);
            const double windup = enemy.boss ? BossAttackTiming::Windup : .65;
            if (enemy.visualAttack >= 0 && enemy.visualAttack < windup + .45)
            {
                model.actionClip = role == 1    ? "Cast_Bolt"
                                   : role == 0  ? "Attack_Thrust"
                                   : enemy.boss ? "Attack_Cleave"
                                                : "Attack_Slash";
                const auto cue = modelAssets->Cue(model.meshId, model.actionClip);
                const double hit = cue.duration * cue.release;
                const double age = enemy.visualAttack;
                model.actionTime = age <= windup
                                       ? age / windup * hit
                                       : hit + (age - windup) / .45 * (cue.duration - hit);
                model.manualHeading = true;
                model.targetHeading =
                    static_cast<float>(std::atan2(enemy.aimX - enemy.x, enemy.aimY - enemy.y));
            }
            else if (enemy.visualHit > 0)
            {
                model.actionClip =
                    role == 2 && enemy.attackCooldown > .8f ? "Guard_Hit" : "Hit_Front";
                model.actionTime = (.4 - enemy.visualHit) / .4 *
                                   modelAssets->Cue(model.meshId, model.actionClip).duration;
            }
            else if (role == 2 && enemy.attackCooldown > .8f)
            {
                model.actionClip = "Guard_Loop";
                model.actionLoop = true;
                model.actionTime = std::fmod(
                    modelClock, modelAssets->Cue(model.meshId, model.actionClip).duration);
            }
        }
        else if (actor.model && appearance.enemy >= 0)
        {
            const auto& enemy = legacy.combat.enemies[appearance.enemy];
            const float attackTime = LevelOneCombat::BossAttackTime(enemy);
            const bool attacking =
                attackTime >= 0 && legacy.combat.bossAwakened &&
                LevelOneMap::BossArenaAt(CombatX(), CombatY()) == enemy.bossArena;
            actor.model->actionClip = attacking ? "Attack" : "";
            actor.model->actionTime = attacking ? attackTime : 0;
            actor.model->manualHeading = attacking;
            if (attacking)
            {
                actor.model->targetHeading =
                    static_cast<float>(std::atan2(enemy.aimX - enemy.x, enemy.aimY - enemy.y));
            }
        }
        actor.onDraw = [this, appearance](Renderer& r, const Actor& object)
        {
            DrawSprite(r, object, appearance);
        };
    }

    Color BossArenaColor(int index) const
    {
        if (legacy.journey.StageTwo() && index == 2 && !legacy.combat.FinalSealOpen())
        {
            return Color(.55f, .35f, .8f);
        }
        if (legacy.combat.BossArenaDefeated(index))
        {
            return Color(.58f, .74f, .55f);
        }
        return legacy.combat.bossAwakened ? Color(.95f, .36f, .28f) : Color(.67f, .53f, .78f);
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
        if (resetRegionScene)
        {
            for (const char* name :
                 {"terrain", "enemies", "drops", "projectiles", "effects", "player", "fallen"})
            {
                scene.Remove(name);
            }
            fallen.clear();
            resetRegionScene = false;
        }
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
        scene.Ensure("fallen", "world");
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
            chunkActor.onDraw = [this, tiles = it->second](Renderer& r, const Actor& actor)
            {
                DrawGroundChunk(r, actor, tiles);
            };

            for (int i = 0; i < 256; ++i)
            {
                int x = i % 16, y = i / 16;
                const Tile tile = ResolveHarvestedTile(key, i, it->second[i]);
                if (tile.kind != Ground)
                {
                    const auto name = chunkName + "/tile/" + std::to_string(i) + "/prop";
                    PlaceSprite(name, chunkName, x, y, {tile.kind, false});
                    Actor& prop = *scene.Find(name);
                    prop.inView = [this](const Actor& actor)
                    {
                        const auto& pose = actor.WorldTransform();
                        return OnScreen(pose.x, pose.y,
                                        400 * static_cast<float>(std::abs(pose.scale)));
                    };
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
                            {Ground, false, -1, static_cast<int>(i)});
            }
        }
        for (std::size_t i = 0; i < legacy.combat.enemies.size(); ++i)
        {
            const auto& enemy = legacy.combat.enemies[i];
            if (enemy.health <= 0 || (enemy.boss && !legacy.combat.bossAwakened) ||
                (legacy.journey.StageTwo() && enemy.bossArena == 2 &&
                 !legacy.combat.FinalSealOpen()))
            {
                continue;
            }
            double x = enemy.x + CombatOffsetX();
            double y = enemy.y + CombatOffsetY();
            std::string name = "enemy/" + std::to_string(enemy.id);
            PlaceSprite(name, "enemies", x, y, {Ground, false, static_cast<int>(i)});
            if (enemy.telegraph > 0)
            {
                PlaceRing(name + "/warning", "effects", enemy.aimX + CombatOffsetX(),
                          enemy.aimY + CombatOffsetY(), .85f, Color(1, .34f, .21f, .85f), false);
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
            double x = drop.x + CombatOffsetX();
            double y = drop.y + CombatOffsetY();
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
            double x = shot.x + CombatOffsetX();
            double y = shot.y + CombatOffsetY();
            Actor& actor = Place("projectile/" + std::to_string(shot.visualId), "projectiles", x, y,
                                 ActorLayer::Projectile);
            actor.onDraw = [this, shot](Renderer& r, const Actor& object)
            {
                DrawProjectile(r, object, shot);
            };
        }

        double originX = -CombatOffsetX(), originY = -CombatOffsetY();
        for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
        {
            const auto arena = LevelOneMap::BossArena(i);
            auto tint = BossArenaColor(i);
            tint.a = .65f;
            PlaceRing("boss/ring/" + std::to_string(i), "effects", arena.x - originX,
                      arena.y - originY, LevelOneMap::BossArenaRadius, tint, false);
        }
        for (const auto& corpse : fallen)
        {
            Actor& body =
                Place("fallen/" + std::to_string(corpse.id), "fallen", corpse.x + CombatOffsetX(),
                      corpse.y + CombatOffsetY(), ActorLayer::Object);
            body.model = corpse.model;
            body.onDraw = [this, corpse](Renderer& r, const Actor& object)
            {
                const auto& pose = object.WorldTransform();
                const auto p = Project(pose.x, pose.y);
                corpse.model->actionTime =
                    modelAssets
                        ? (std::min)(static_cast<double>(corpse.age),
                                     modelAssets->Cue(corpse.model->meshId, "Death").duration)
                        : corpse.age;
                r.ModelSystem().Queue(
                    *corpse.model,
                    {p.x, p.y, static_cast<float>((pose.x - localX + pose.y - localY) * .6123724),
                     static_cast<float>(pose.scale), zoom},
                    pose.x - CombatOffsetX(), pose.y - CombatOffsetY(), modelClock);
            };
        }
        if (legacy.journey.StageTwo() || !legacy.journey.Away())
        {
            const double x = (legacy.journey.StageTwo() ? 8 : 12) + CombatOffsetX(),
                         y = 11 + CombatOffsetY();
            Place("stage-portal", "effects", x, y, ActorLayer::Object);
            PlaceAsset("stage-portal/frame", "stage-portal", 0, 0, "stage2_portal_frame");
            auto& core =
                PlaceAsset("stage-portal/core", "stage-portal", 0, 0, "stage2_portal_core");
            if (core.model && modelAssets)
            {
                core.model->materialStyle =
                    modelAssets->Style(legacy.journey.StageTwo()    ? "portal_return"
                                       : legacy.combat.bossDefeated ? "portal_enter"
                                                                    : "portal_locked");
            }
        }
        if (legacy.journey.StageTwo())
        {
            for (int i = 0; i < 2; ++i)
            {
                const auto point = LevelOneMap::BossArena(i);
                auto& seal =
                    PlaceAsset("stage-seal/" + std::to_string(i), "effects",
                               point.x + CombatOffsetX(), point.y + CombatOffsetY(), "stage2_seal");
                if (seal.model && modelAssets)
                {
                    seal.model->materialStyle = modelAssets->Style(
                        legacy.combat.SealActive(i) ? "seal_active" : "seal_inactive");
                }
            }
        }
        if (showRange && InHunting())
        {
            PlaceRing("player/range", "player", 0, 0, legacy.combat.AttackRange(),
                      Color(.52f, .79f, .78f, .22f), true);
        }
        if (legacy.skills.WardRemaining() > 0)
        {
            PlaceRing("player/ward", "player", 0, 0, .85f, Color(.46f, .74f, 1, .8f, 1.2f), false);
        }
        if (legacy.skills.FlashRemaining() > 0)
        {
            const double x =
                static_cast<double>(skillEffectPosition.cx - chunkX) * 16 + skillEffectPosition.x;
            const double y =
                static_cast<double>(skillEffectPosition.cy - chunkY) * 16 + skillEffectPosition.y;
            if (OnScreen(x, y, 300))
            {
                const bool reclaim = legacy.skills.FlashSkill() == PlayerSkills::Id::Reclaim;
                const float alpha = legacy.skills.FlashRemaining() / .45f;
                PlaceRing("skill/cast", "effects", x, y,
                          reclaim ? PlayerSkills::ReclaimRadius() : .75f,
                          reclaim ? Color(.70f, .45f, .93f, alpha, 1.4f)
                                  : Color(.95f, .84f, .45f, alpha, 1.4f),
                          false);
            }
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
        if (showMinimap || showVillageMap)
        {
            Actor& minimap = Place("minimap", "ui", 0, 0, ActorLayer::Interface);
            minimap.onDraw = [this](Renderer& r, const Actor&)
            {
                DrawLevelMap(r);
            };
        }

        Actor& fps = Place("fps", "ui", (std::max)(0, width - 190), 20, ActorLayer::Interface);
        fps.onDraw = [this](Renderer& r, const Actor&)
        {
            r.Rect(0, 0, 170, 30, Color(.045f, .065f, .08f, .95f));
            r.Text(12, 20, fpsLabel.c_str(), Color(.55f, .85f, .72f));
        };
        if (!rpgMenu.Open() && !showJournal && !showVillageMap && width >= 900 && height >= 650)
        {
            Actor& quest = Place("quest-tracker", "ui", width - 350, 270, ActorLayer::Interface);
            quest.onDraw = [this](Renderer& r, const Actor&)
            {
                const auto& journal = legacy.rpg.Journal();
                const auto& id = journal.Tracked();
                const auto& definition = *Quests::Find(id);
                const float h = 82 + definition.objectives.size() * 20.f;
                r.Rect(0, 0, 330, h, Color(.045f, .065f, .08f, .94f));
                const auto text = [&](float y, const std::string& value, Color tint)
                {
                    const auto line = r.FitText(value, 306);
                    r.Text(12, y, line.c_str(), tint);
                };
                text(21, std::string(definition.title) + " / L", Color(.60f, .88f, .74f));
                text(41, journal.Status(id), Color(.90f, .90f, .80f));
                for (std::size_t i = 0; i < definition.objectives.size(); ++i)
                {
                    text(61 + i * 20.f, journal.ObjectiveText(id, i), Color(.90f, .90f, .80f));
                }
                text(h - 9, QuestDirection(id), Color(.70f, .61f, .85f));
            };
        }
        if (rpgMenu.Open())
        {
            Actor& menu = Place("rpg-menu", "ui", 0, 0, ActorLayer::Interface);
            menu.onDraw = [this](Renderer& r, const Actor&)
            {
                rpgMenu.Draw(r, width, height, legacy.rpg, legacy.combat.level, MenuContext());
            };
        }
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
        legacy.journey.Initialize(legacy.combat.seed);
        legacy.society.Initialize();
        legacy.economy.Initialize();
        const auto quest = legacy.rpg.QuestState();
        const unsigned choice = quest == RpgProgress::Quest::Helped ? 1u
                                : quest == RpgProgress::Quest::Kept ? 2u
                                                                    : 0u;
        savePending = legacy.society.RestorePlayerQuestMemory(choice) || savePending;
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
            preserve("player");
        }
        ObserveQuests(); // Capture the saved active region's boss records before returning home.
        legacy.journey.Select(legacy.combat, 0, 0);
        legacy.combat.ConfigureBuild(legacy.rpg.Build());
        legacy.combat.ConfigureSkills(legacy.skills);
        farmingMap.Generate(legacy.combat.seed);
        BuildMinimap();
        // Every session starts in the safe plaza, including after loading a hunting save.
        chunkX = chunkY = 0;
        localX = LevelOneMap::PlazaX;
        localY = LevelOneMap::PlazaY;
        ObserveQuests();
    }

    void Save()
    {
        legacy.player = PlayerPosition();
        savePending = !legacy.Save();
        saveTimer = 0;
    }

    bool FlushSave()
    {
        return legacy.FlushSave();
    }

    std::vector<Models::Appearance> ModelAppearances() const
    {
        std::vector<Models::Appearance> result;
        for (const auto& entry : legacy.appearances)
        {
            result.push_back(entry.second);
        }
        return result;
    }

    void ToggleVillageMap()
    {
        showVillageMap = !showVillageMap;
    }

    void ToggleMinimap()
    {
        showMinimap = !showMinimap;
    }

    void Mood(int value)
    {
        legacy.mood = value;
        monitoring.Record("mood_changed", LegacyState::MoodLabel(value), VillageId(chunkX, chunkY),
                          "player");
        Notice(std::string("캐릭터의 감정: ") + LegacyState::MoodLabel(value));
        Save();
    }

    void Journal()
    {
        showJournal = !showJournal;
    }

    bool RpgOpen() const
    {
        return rpgMenu.Open();
    }

    bool CloseRpg()
    {
        const bool handled = rpgMenu.Close();
        if (!rpgMenu.Open())
        {
            legacy.society.ReleaseDialogue();
        }
        return handled;
    }

    void ToggleRpg(RpgMenu::Page page)
    {
        legacy.society.ReleaseDialogue();
        showJournal = false;
        rpgMenu.Toggle(page);
        if (page == RpgMenu::Page::Journal && rpgMenu.Open())
        {
            const auto& journal = legacy.rpg.Journal();
            const auto* story = WorldStories::At(RegionalQuestVillage());
            const bool localQuest = story && (journal.CanAccept(story->id) ||
                                              journal.Phase(story->id) == Quests::Phase::Active ||
                                              journal.Phase(story->id) == Quests::Phase::Ready);
            rpgMenu.SelectQuest(localQuest ? story->id : journal.Tracked());
        }
    }

    void NavigateRpg(int direction)
    {
        const auto options = rpgMenu.Options(legacy.rpg, legacy.combat.level, MenuContext());
        rpgMenu.Navigate(direction, options.size());
    }

    void AdjustTradeQuantity(int direction)
    {
        rpgMenu.AdjustTradeQuantity(direction);
    }

    void UseSkill(PlayerSkills::Id id)
    {
        if (rpgMenu.Open() || !legacy.CanSave())
        {
            return;
        }
        const auto before = ObserveCombat();
        const auto result =
            legacy.combat.CastSkill(legacy.skills, id, CombatX(), CombatY(), farmingMap);
        if (result != PlayerSkills::Status::Ready)
        {
            Notice(PlayerSkills::Message(result));
            return;
        }
        skillEffectPosition = PlayerPosition();
        legacy.rpg.Journal().Event(Quests::Goal::SkillCast);
        Notice(std::string(PlayerSkills::Name(id)) + " 사용 / 마력 " +
               std::to_string(static_cast<int>(legacy.skills.Mana())));
        monitoring.Record("skill_cast",
                          std::string(PlayerSkills::Name(id)) + " 단계 " +
                              std::to_string(legacy.skills.Rank(id)) + " / 마력 " +
                              std::to_string(static_cast<int>(legacy.skills.Mana())),
                          VillageId(chunkX, chunkY), "player");
        RecordCombatChanges(before);
        Save();
    }

    void ActivateDialogue(const RpgMenu::Option& option, const RpgMenu::Context& context)
    {
        if (!context.speaker || !context.nearSpeaker)
        {
            rpgMenu.Notify("상대에게 다시 접근하세요.");
            return;
        }
        const auto& resident = *context.speaker;
        const int before = legacy.relationships.Score(resident, legacy.rpg);
        using Action = RpgMenu::Action;
        bool changed = false;
        std::string message;
        switch (option.action)
        {
        case Action::NpcGreet:
            changed = legacy.relationships.Greet(resident.id);
            message = changed ? "첫 인사를 나눴습니다. 관계 +2."
                              : "인사를 나눴습니다. 관계는 그대로입니다.";
            break;
        case Action::NpcWork:
            message = "일과 성향에 관한 이야기를 들었습니다.";
            break;
        case Action::NpcNews:
            message = "상대가 전해 들은 소식을 확인했습니다.";
            break;
        case Action::NpcSocial:
            message = NpcDialogue::Social(resident, legacy.society);
            break;
        case Action::NpcReconcile:
        {
            const auto* story = WorldStories::ForResident(resident.id);
            if (!story || !legacy.rpg.Journal().CanReconcile(story->village) ||
                !legacy.society.bonds.Reconcile(story->village))
            {
                rpgMenu.Notify("먼저 두 사람의 대화와 지역 의뢰 목표를 마치세요.");
                return;
            }
            legacy.rpg.Journal().Event(Quests::Goal::ReconcileBond, 1,
                                       static_cast<unsigned>(story->village));
            changed = true;
            message = std::string(story->resolution) + " L에서 보고하면 보상을 받습니다.";
            monitoring.Record("npc_bond_reconciled", message, VillageSociety::Id(story->village),
                              story->id);
            break;
        }
        case Action::NpcDuty:
        case Action::NpcPower:
        {
            const int belief = option.action == Action::NpcDuty ? 1 : 2;
            changed = legacy.relationships.ChooseBelief(resident.id, belief);
            message = NpcDialogue::BeliefReply(resident, belief);
            break;
        }
        case Action::NpcGift:
            changed = legacy.relationships.Give(resident, legacy.rpg);
            message = changed ? "고마워요. 보내 준 재료와 마음을 기억할게요. 관계 +4."
                              : "이미 선물을 받았거나 재료가 부족합니다.";
            break;
        case Action::NpcQuest:
        case Action::NpcRegionalQuest:
        {
            legacy.rpg.Journal().Event(Quests::Goal::NpcTalk);
            legacy.rpg.Journal().Event(Quests::Goal::NamedTalk, 1, resident.id);
            ObserveQuests();
            const bool questDirty = legacy.rpg.Journal().TakeDirty();
            savePending = savePending || questDirty;
            const auto* story = WorldStories::ForResident(resident.id);
            rpgMenu.Toggle(
                RpgMenu::Page::Journal); // Keep the speaker held until this journal closes.
            rpgMenu.SelectQuest(
                option.action == Action::NpcRegionalQuest && story ? story->id : QuestIds::Erin);
            return;
        }
        default:
            return;
        }
        const auto options = rpgMenu.Options(legacy.rpg, legacy.combat.level, MenuContext());
        rpgMenu.Navigate(0, options.size());
        rpgMenu.Notify(message);
        legacy.rpg.Journal().Event(Quests::Goal::NpcTalk);
        legacy.rpg.Journal().Event(Quests::Goal::NamedTalk, 1, resident.id);
        ObserveQuests();
        const bool questDirty = legacy.rpg.Journal().TakeDirty();
        savePending = savePending || questDirty;
        monitoring.Record(
            "npc_dialogue", VillageSociety::ResidentName(resident) + ": " + option.label,
            VillageSociety::Id(resident.village), VillageSociety::ResidentId(resident.id));
        if (changed)
        {
            if (before != legacy.relationships.Score(resident, legacy.rpg))
            {
                RecordRelationship(resident, before, option.label);
            }
            Save();
        }
    }

    void ActivateRpg()
    {
        if (!rpgMenu.Open() || width < 480 || height < 480)
        {
            return;
        }
        if (!legacy.CanSave())
        {
            rpgMenu.Notify("진행을 변경하기 전에 저장 오류를 해결해 주세요.");
            return;
        }
        const auto context = MenuContext();
        const auto options = rpgMenu.Options(legacy.rpg, legacy.combat.level, context);
        const auto& option = options[rpgMenu.Selected(options.size())];
        if (!option.enabled)
        {
            if (option.action == RpgMenu::Action::Trade)
            {
                rpgMenu.Notify(VillageTrade::Message(
                    context.shop ? option.tradeQuote.status : VillageTrade::Status::NotAtShop));
            }
            else
            {
                rpgMenu.Notify("현재 실행할 수 없습니다. 아래 조건을 확인하세요.");
            }
            Notice(option.detail);
            return;
        }
        if (option.irreversible && !rpgMenu.Confirming())
        {
            rpgMenu.Confirm();
            return;
        }
        if (rpgMenu.Current() == RpgMenu::Page::Dialogue)
        {
            ActivateDialogue(option, context);
            return;
        }
        using Action = RpgMenu::Action;
        bool changed = false;
        const unsigned lessons = legacy.combat.LearnedLessons();
        std::string message;
        switch (option.action)
        {
        case Action::Accept:
            changed = legacy.rpg.AcceptQuest(option.questId, context.QuestAccess());
            message = option.questId == QuestIds::Erin
                          ? "영혼핵을 맡았습니다. 약초 3·정수 1을 모아 장터에서 용도를 고르세요."
                          : std::string(Quests::Find(option.questId)->title) +
                                " 수락. L 수첩과 HUD에서 목표를 확인하세요.";
            if (changed)
            {
                if (context.nearSpeaker && context.speaker)
                {
                    legacy.rpg.Journal().Event(Quests::Goal::NamedTalk, 1, context.speaker->id);
                }
                ObserveQuests();
                monitoring.Record("quest_accepted", message, VillageId(chunkX, chunkY),
                                  option.questId);
            }
            break;
        case Action::Complete:
        {
            const auto* giver = legacy.society.FindResident(RpgProgress::GiverId);
            const int before = giver ? legacy.relationships.Score(*giver, legacy.rpg) : 0;
            Quests::Reward reward;
            changed = legacy.rpg.ClaimQuest(option.questId, context.QuestAccess(), reward);
            if (changed)
            {
                legacy.combat.GrantExperience(reward.experience);
                if (option.questId == QuestIds::Erin)
                {
                    const bool helped = legacy.rpg.QuestState() == RpgProgress::Quest::Helped;
                    legacy.society.PlayerQuestOutcome(helped);
                    message =
                        helped
                            ? "에린: 고마워요. 신뢰 +10, 경험치 80, 흡혼 부적 제작법을 배웠습니다."
                            : "에린: 선택은 기억할게요. 신뢰 -5, 경험치 40. 잿불 인장을 사용할 수 "
                              "있습니다.";
                    monitoring.Record("quest_completed", message, VillageSociety::Id(0),
                                      VillageSociety::ResidentId(RpgProgress::GiverId));
                    if (giver)
                    {
                        RecordRelationship(*giver, before, "치료 의뢰의 선택을 기억했습니다.");
                    }
                }
                else
                {
                    message = std::string(Quests::Find(option.questId)->title) + " 완료 / " +
                              legacy.rpg.Journal().RewardText(option.questId);
                    monitoring.Record("quest_completed", message,
                                      VillageSociety::Id(Quests::Find(option.questId)->region >= 0
                                                             ? Quests::Find(option.questId)->region
                                                             : 0),
                                      option.questId);
                }
                rpgMenu.SelectQuest(legacy.rpg.Journal().Tracked());
            }
            break;
        }
        case Action::Tonic:
            changed = legacy.combat.UseTonic(legacy.rpg);
            message = changed ? "회복 영약을 사용했습니다." : "체력이 가득 차 영약을 보존했습니다.";
            break;
        case Action::EquipSimple:
        case Action::EquipAsh:
        case Action::EquipSpirit:
            changed = legacy.rpg.Equip(static_cast<FocusKind>(
                static_cast<unsigned>(option.action) - static_cast<unsigned>(Action::EquipSimple)));
            message = std::string(RpgProgress::FocusName(legacy.rpg.Build().focus)) + " 장착";
            break;
        case Action::Power:
        case Action::Vitality:
        case Action::Spirit:
            changed = legacy.rpg.Train(static_cast<unsigned>(option.action) -
                                           static_cast<unsigned>(Action::Power),
                                       legacy.combat.level);
            message = "성장 포인트를 투자했습니다.";
            break;
        case Action::Elixir:
        case Action::AshFocus:
        case Action::CraftTonic:
        case Action::SpiritFocus:
            changed = legacy.rpg.Craft(static_cast<RpgProgress::Recipe>(
                static_cast<unsigned>(option.action) - static_cast<unsigned>(Action::Elixir)));
            message = option.label + " 완료. 의뢰 진행은 L, 장착과 사용은 I에서 확인하세요.";
            break;
        case Action::Trade:
        {
            const unsigned quantity = rpgMenu.TradeQuantity();
            const int village = ShopVillage();
            const auto displayed = rpgMenu.DisplayedTrade(option.tradeOffer, quantity, village);
            const auto status =
                legacy.economy.Trade(legacy.rpg, legacy.society, village, displayed);
            changed = status == VillageTrade::Status::Ready;
            if (changed)
            {
                const auto& offer = *VillageTrade::Find(option.tradeOffer);
                message = std::string(VillageTrade::Name(offer.item)) + " " +
                          std::to_string(quantity) + "개 " + (offer.buying ? "구매 -" : "판매 +") +
                          std::to_string(displayed.total) + "동전 / 잔액 " +
                          std::to_string(legacy.rpg.Coins()) + " / 마을 재고 " +
                          std::to_string(
                              legacy.economy.At(village)->stock[static_cast<unsigned>(offer.item)]);
            }
            else
            {
                message = VillageTrade::Message(status);
            }
            break;
        }
        case Action::LearnBolt:
        case Action::LearnWard:
        case Action::LearnReclaim:
        {
            const auto id = static_cast<PlayerSkills::Id>(static_cast<unsigned>(option.action) -
                                                          static_cast<unsigned>(Action::LearnBolt));
            changed = legacy.skills.Learn(id, legacy.combat.level);
            message = std::string(PlayerSkills::Name(id)) + " 단계 " +
                      std::to_string(legacy.skills.Rank(id)) + " / Z·X·V로 사냥터에서 사용하세요.";
            if (changed)
            {
                monitoring.Record("skill_learned", message, VillageId(chunkX, chunkY), "player");
            }
            break;
        }
        case Action::TrackQuest:
            changed = legacy.rpg.Journal().Track(option.questId);
            message = std::string(Quests::Find(option.questId)->title) + " 추적 중 / " +
                      QuestDirection(option.questId);
            break;
        default:
            return;
        }
        rpgMenu.Navigate(0, options.size());
        if (changed)
        {
            legacy.combat.ConfigureBuild(legacy.rpg.Build());
            RecordNewLessons(lessons);
            const bool trade = option.action == Action::Trade;
            monitoring.Record(trade ? "shop_trade" : "rpg_action", message,
                              trade ? VillageSociety::Id(ShopVillage()) : VillageId(chunkX, chunkY),
                              "player");
            Save();
        }
        rpgMenu.Notify(message);
        Notice(message);
    }

    bool NearPortal() const
    {
        const bool stage = legacy.journey.StageTwo();
        return (stage || !legacy.journey.Away()) &&
               std::hypot(CombatX() - (stage ? 8 : 12), CombatY() - 11) < 2.2;
    }

    void UsePortal()
    {
        if (!legacy.CanSave() || legacy.combat.PlayerDead())
        {
            Notice("저장 상태와 생존 상태를 확인한 뒤 포털을 사용하세요.");
            return;
        }
        if (legacy.journey.StageTwo())
        {
            Home();
            return;
        }
        if (!legacy.journey.EnterStageTwo(legacy.combat))
        {
            Notice("1단계 보스 3종을 모두 처치하면 연금원 포털이 열립니다. 권장 레벨 6~10.");
            return;
        }
        const auto region = HuntingJourney::StageTwoRegion();
        chunkX = region.first * 5;
        chunkY = region.second * 5;
        localX = 8;
        localY = 11;
        farmingMap.Generate(legacy.combat.seed, true);
        legacy.combat.Update(0, CombatX(), CombatY(), farmingMap, &legacy.rpg, &legacy.skills);
        BuildMinimap();
        chunks.clear();
        resetRegionScene = true;
        legacy.skills.CancelEffects();
        monitoring.Record("stage_entered", "포털로 봉인된 연금원에 진입했습니다.");
        Notice("2단계: 봉인된 연금원. 수비대장 두 명을 처치하고 봉인석에 접근해 E를 누르세요.");
        Save();
    }

    void Interact()
    {
        if (NearPortal())
        {
            UsePortal();
            return;
        }
        if (legacy.journey.StageTwo())
        {
            for (int i = 0; i < 2; ++i)
            {
                const auto seal = LevelOneMap::BossArena(i);
                if (std::hypot(CombatX() - seal.x, CombatY() - seal.y) < 2.5)
                {
                    if (legacy.combat.ActivateSeal(i))
                    {
                        monitoring.Record("stage_seal_activated", farmingMap.ArenaName(i));
                        Notice(legacy.combat.FinalSealOpen()
                                   ? "봉인 해제! 남동쪽 기사대장 구역이 열렸습니다."
                                   : "첫 봉인을 해제했습니다. 남은 수비대장을 찾으세요.");
                        Save();
                    }
                    else
                    {
                        Notice(legacy.combat.SealActive(i)
                                   ? "이미 해제된 봉인입니다."
                                   : "이 구역의 수비대장을 먼저 처치하세요.");
                    }
                    return;
                }
            }
            Notice("E: 입구 포털에서 귀환 / 수비대장 자리에서 봉인 해제. R: 마을 귀환.");
            return;
        }
        if (ShopVillage() >= 0)
        {
            ToggleRpg(RpgMenu::Page::Shop);
            return;
        }
        if (NearAlchemyBench())
        {
            ToggleRpg(RpgMenu::Page::Crafting);
            return;
        }
        if (NearQuestStation())
        {
            ToggleRpg(RpgMenu::Page::Journal);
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
            const auto& resident = legacy.society.residents[citizen];
            ToggleRpg(RpgMenu::Page::Dialogue);
            dialogueResident = resident.id;
            legacy.society.HoldDialogue(resident.id);
            if (legacy.CanSave() && ObserveRelationship(resident))
            {
                Save();
            }
            return;
        }
        const int village = VillageSociety::At(WorldX(), WorldY());
        if (village >= 0)
        {
            const auto post = VillageSociety::PostOffice(village);
            if (std::hypot(WorldX() - post.x, WorldY() - post.y) <= 2.4 ||
                (village == 0 && std::hypot(WorldX() - 10, WorldY() - 13) <= 2.4))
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
            for (int lot = 0; lot < VillageSociety::LotCount(village); ++lot)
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
                const Kind kind = At(x, y).kind;
                if ((kind != Crystal && kind != Flowers) ||
                    (x - localX) * (x - localX) + (y - localY) * (y - localY) > 2.25)
                {
                    continue;
                }

                if (legacy.harvested.size() >= 1000000)
                {
                    Notice("시제품의 채집 기록 한도에 도달했습니다.");

                    return;
                }

                const bool herb = kind == Flowers;
                if (legacy.rpg.StoreMaterial(herb ? 0 : 1, 1) != 1)
                {
                    Notice("해당 재료가 가득 찼습니다. 제작으로 공간을 확보하세요.");
                    return;
                }

                int cx = FloorDiv(x), cy = FloorDiv(y), index = (y - cy * 16) * 16 + (x - cx * 16);
                legacy.harvested.emplace(chunkX + cx, chunkY + cy, index);
                scene.Remove("chunk/" + std::to_string(chunkX + cx) + "/" +
                             std::to_string(chunkY + cy));
                monitoring.Record(herb ? "herb_gathered" : "crystal_gathered",
                                  herb ? "약초 1개를 채집했습니다."
                                       : "수정에서 정수 1개를 얻었습니다.",
                                  VillageId(chunkX + cx, chunkY + cy), "player");
                Notice(herb ? "약초 +1 / I 소지품, C 제작" : "정수 +1 / I 소지품, C 제작");
                Save();

                return;
            }
        }

        Notice("주민·게시판·장터·꽃·수정에 다가가 E 키를 누르세요. L 의뢰 / C 제작 / B 상점");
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
        RefreshCombatRegion();
        scene.Remove("terrain");
        chunks.clear();
        legacy.skills.CancelEffects();
        monitoring.Record("stage_returned", "마을 광장으로 귀환했습니다.");
        Save();
        Notice("잿빛 마을 광장으로 돌아왔습니다. 체력과 성장 기록은 유지됩니다.");
    }

    void Update(float dt, float horizontal, float vertical, bool fast, float societyDelta = -1)
    {
        gameplayMs = societyMs = monitorMs = 0;
        legacy.PollSave();
        const float elapsed = societyDelta >= 0 ? societyDelta : dt;
        modelClock += (std::max)(0.f, elapsed);
        Actor& simulation = scene.Ensure("simulation");
        simulation.onUpdate = [this, horizontal, vertical, fast](Actor&, float step)
        {
            const auto start = FrameClock::now();
            UpdateGameplay(step, horizontal, vertical, fast);
            gameplayMs = FrameMilliseconds(start, FrameClock::now());
        };
        Actor& societySimulation = scene.Ensure("society-simulation");
        societySimulation.onUpdate = [this, elapsed](Actor&, float)
        {
            if (legacy.CanSave())
            {
                const auto start = FrameClock::now();
                UpdateSociety(elapsed);
                societyMs = FrameMilliseconds(start, FrameClock::now());
            }
        };
        scene.Update(dt);
        if (legacy.CanSave())
        {
            if (dt <= 0)
            {
                saveTimer += elapsed;
                if (saveTimer >= (savePending ? 2.f : 10.f))
                {
                    Save();
                }
            }
        }
        const auto monitorStart = FrameClock::now();
        PublishMonitoring();
        monitorMs = FrameMilliseconds(monitorStart, FrameClock::now());
    }

    void UpdateSociety(float dt)
    {
        legacy.society.Update(dt);
        if (legacy.economy.Update(dt, legacy.society))
        {
            savePending = true;
            for (int village = 0; village < VillageSociety::VillageCount; ++village)
            {
                const auto& market = *legacy.economy.At(village);
                const std::string message =
                    std::string(VillageSociety::Name(village)) + " 생산·소비 갱신 / 약초 " +
                    std::to_string(market.stock[0]) + " / 정수 " + std::to_string(market.stock[1]) +
                    " / 영약 " + std::to_string(market.stock[2]);
                monitoring.Record("market_cycle", message, VillageSociety::Id(village));
                if (VillageSociety::At(WorldX(), WorldY()) == village && noticeTimer <= 0 &&
                    !rpgMenu.Open())
                {
                    Notice(message);
                }
            }
        }
        relationshipTimer += dt;
        if (relationshipTimer >= 1)
        {
            relationshipTimer = 0;
            for (const auto& resident : legacy.society.residents)
            {
                ObserveRelationship(resident);
            }
        }
        const bool relationshipsDirty = legacy.relationships.TakeDirty();
        savePending = savePending || relationshipsDirty;
        const int playerVillage = VillageSociety::At(WorldX(), WorldY());
        std::ostringstream audit;
        for (const auto& event : legacy.society.TakeEvents())
        {
            savePending = true;
            if (event.village >= 0 && event.village == playerVillage && noticeTimer <= 0 &&
                !rpgMenu.Open())
            {
                Notice(event.message);
            }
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

    void UpdateGameplay(float dt, float horizontal, float vertical, bool fast)
    {
        for (auto& corpse : fallen)
        {
            corpse.age += dt;
        }
        fallen.erase(std::remove_if(fallen.begin(), fallen.end(),
                                    [](const FallenVisual& body)
                                    {
                                        return body.age > 3.2f;
                                    }),
                     fallen.end());
        time += dt;
        noticeTimer = (std::max)(0.f, noticeTimer - dt);

        const bool wasHunting = InHunting();
        float length = std::sqrt(horizontal * horizontal + vertical * vertical);

        if (length > 0 && !legacy.combat.PlayerDead())
        {
            horizontal /= length;
            vertical /= length;
            // Inverse isometric projection: WASD follows the screen axes.
            double dx = (horizontal + vertical) * .70710678,
                   dy = (vertical - horizontal) * .70710678;
            double speed = fast ? static_cast<double>(VillageSociety::RunSpeed)
                                : static_cast<double>(VillageSociety::WalkSpeed);

            if (!Blocked(localX + dx * speed * dt, localY))
            {
                localX += dx * speed * dt;
            }

            if (!Blocked(localX, localY + dy * speed * dt))
            {
                localY += dy * speed * dt;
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

        RefreshCombatRegion();
        const bool hunting = InHunting();
        if (hunting != wasHunting)
        {
            Notice(hunting
                       ? (legacy.journey.StageTwo()
                              ? "연금원 전투 구역입니다. 공격 예고를 확인하세요."
                              : "잿빛 숲 사냥터에 들어왔습니다. 가까운 적을 자동으로 공격합니다.")
                       : "사냥터를 벗어났습니다. 적의 추격과 공격이 멈춥니다.");
        }

        saveTimer += dt;

        if (legacy.CanSave())
        {
            const auto before = ObserveCombat();
            legacy.skills.Update(dt);
            legacy.combat.Update(dt, CombatX(), CombatY(), farmingMap, &legacy.rpg, &legacy.skills);
            legacy.journey.CollectProgress(legacy.combat, farmingMap, CombatX(), CombatY());
            RecordCombatChanges(before);

            if (legacy.combat.PlayerDead())
            {
                RespawnAtPlaza();
            }

            const bool combatDirty = legacy.combat.TakeDirty();
            const bool journeyDirty = legacy.journey.TakeDirty();
            const bool rpgDirty = legacy.rpg.TakeDirty();
            const bool skillsDirty = legacy.skills.TakeDirty();
            savePending = savePending || combatDirty || journeyDirty || rpgDirty || skillsDirty;
        }

        if (saveTimer >= (savePending ? 2.f : 10.f))
        {
            Save();
        }
    }

    void Draw(Renderer& r)
    {
        RecordFrame();
        const auto start = FrameClock::now();
        const auto createdBefore = scene.CreatedCount();
        const auto removedBefore = scene.RemovedCount();
        SyncScene();
        const auto synced = FrameClock::now();
        scene.PrepareDraw();
        const auto prepared = FrameClock::now();
        r.Begin();
        r.SetUpdateProfile(gameplayMs, societyMs, monitorMs);
        r.SetSceneCounts(scene.CreatedCount() - createdBefore, scene.RemovedCount() - removedBefore,
                         scene.VisibleCount());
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
        r.SetSceneProfile(scene.Size(), FrameMilliseconds(start, synced),
                          FrameMilliseconds(synced, prepared),
                          FrameMilliseconds(prepared, worldEnd),
                          FrameMilliseconds(worldEnd, postEnd), FrameMilliseconds(postEnd, uiEnd));
    }
};
