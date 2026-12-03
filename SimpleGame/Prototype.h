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
    bool showHelp = false, showDiagnostics = false;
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
            legacy.journey.ApplyMemory(legacy.combat);
            BuildMinimap();
            chunks.clear();
            resetRegionScene = true;
            savePending = true;
            const auto* record = legacy.journey.Memories().Find(legacy.journey.ActiveRegion());
            const std::string message =
                record ? "외부 지역 방문 " + std::to_string(record->visits) + "회 / " +
                             RegionMemories::PhaseName(record->phase) + " / O 탐험 기록"
                       : "마을 지대로 돌아왔습니다. 미회수 원정 보상은 보관됩니다.";
            Notice(message);
            monitoring.Record("region_entered", message, "",
                              RegionMemories::Id(legacy.journey.ActiveRegion()));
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
        const auto& memories = legacy.journey.Memories();
        snapshot.activeRegionX = legacy.journey.ActiveRegion().first;
        snapshot.activeRegionY = legacy.journey.ActiveRegion().second;
        snapshot.trackedRegion = memories.TrackedIndex();
        snapshot.regions.reserve(memories.Count());
        for (std::size_t index = 0; index < memories.Count(); ++index)
        {
            const auto& record = *memories.At(index);
            snapshot.regions.push_back({record.region.first, record.region.second, record.visits,
                                        record.bosses, static_cast<unsigned>(record.phase),
                                        memories.Kind(record.region),
                                        memories.Destination(record.region), record.counted});
        }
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
        if (!legacy.journey.CanEnter(region))
        {
            Notice("외부 지역 기록 4096개를 보존 중입니다. 새 경계 진입은 제한됩니다. O에서 기존 "
                   "지역을 탐험하세요.");
            return true;
        }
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
        if (rpgMenu.Open() || showHelp)
        {
            return;
        }
        if (showVillageMap || !LevelOneMap::Contains(CombatX(), CombatY()))
        {
            DrawVillageGuide(r);
            return;
        }
        if (!showMinimap || width < 580 || height < 400 || showJournal)
        {
            return;
        }

        float x = static_cast<float>(width) - 176;
        float y = 20;
        GameUi::Panel(r, x - 24, y, 180, 206);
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
        if (RegionMemories::External(legacy.journey.ActiveRegion()))
        {
            marker(40, 40, 5, Color(.3f, .85f, .9f));
        }
        const auto target = QuestTarget(legacy.rpg.Journal().Tracked());
        const double tx = target.x - legacy.journey.OriginX(),
                     ty = target.y - legacy.journey.OriginY();
        if (target.valid && LevelOneMap::Contains(tx, ty))
        {
            marker(tx, ty, 5, Color(.78f, .53f, 1));
        }

        const auto legend = r.FitText("보라 의뢰 / 청록 신호대", 148);
        r.Text(x - 10, y + 181, legend.c_str(), GameUi::Muted());
        GameUi::Text(r, x - 10, y + 199, "N 접기  ·  M 마을 경로", GameUi::Gold(), 158, .8f);
    }

    void DrawVillageGuide(Renderer& r)
    {
        using namespace GameUi;
        if (rpgMenu.Open() || showHelp || width < 580 || showJournal || height < 480)
        {
            return;
        }
        const bool expanded = showVillageMap && width >= 850;
        const float w = expanded ? 298.f : 180.f, x = width - w - 20.f, y = 20;
        Panel(r, x, y, w, expanded ? 298.f : 206.f);
        Icon(r, Glyph::Compass, x + 20, y + 22, 12, Gold());
        Text(r, x + 40, y + 28, expanded ? "일곱 마을의 길" : "여행자의 나침반", Paper(), w - 52);
        const int current = VillageSociety::At(WorldX(), WorldY());
        const auto target = QuestTarget(legacy.rpg.Journal().Tracked());
        const int destination = target.valid ? VillageSociety::At(target.x, target.y) : -1;
        if (!expanded)
        {
            Ring(r, x + 90, y + 92, 39, Gold(), 24);
            Text(r, x + 84, y + 47, "N", Muted(), 20, .8f);
            Icon(r, Glyph::Compass, x + 90, y + 92, 30, Sage());
            for (int i = 0; i < VillageSociety::VillageCount; ++i)
            {
                Diamond(r, x + 24 + i * 22, y + 151, i == current ? 4.f : 2.f,
                        i == destination ? Violet()
                        : i == current   ? Sage()
                                         : Gold());
            }
            Text(r, x + 12, y + 178, VillageSociety::Name(current), Paper(), w - 24);
            Text(r, x + 12, y + 197, "M  마을 경로 펼치기", Muted(), w - 24, .85f);
            return;
        }
        std::array<unsigned, VillageSociety::VillageCount> populations{};
        unsigned letters = 0;
        for (const auto& resident : legacy.society.residents)
        {
            ++populations[resident.village];
            letters += resident.state == VillageSociety::State::CourierOut;
        }
        r.Line({x + 24, y + 57}, {x + 24, y + 237}, 2, Gold());
        for (int i = 0; i < VillageSociety::VillageCount; ++i)
        {
            const float row = y + 60 + i * 30.f;
            const auto center = VillageSociety::Center(i);
            const auto distance =
                static_cast<std::int64_t>(std::hypot(WorldX() - center.x, WorldY() - center.y));
            const Color tint = i == current ? Sage() : i == destination ? Violet() : Paper();
            Diamond(r, x + 24, row, i == current ? 6.f : 3.f, tint);
            Text(r, x + 42, row + 5, VillageSociety::Name(i), tint, 126);
            Text(r, x + 172, row + 5,
                 i == current ? "머무는 곳" : std::to_string(distance) + " 타일", Muted(), 112,
                 .85f);
            Text(r, x + 42, row + 18, std::to_string(populations[i]) + "명의 주민", Muted(), 130,
                 .7f);
        }
        Text(r, x + 16, y + 271,
             "배달 " + std::to_string(letters) + "  ·  이주 " +
                 std::to_string(legacy.society.migrations),
             Muted(), w - 32, .85f);
        Text(r, x + 16, y + 290, "M 접기  /  보라 표식: 의뢰 목적지", Gold(), w - 32, .8f);
    }

    void DrawFarmingGuide(Renderer& r)
    {
        using namespace GameUi;
        if (rpgMenu.Open() || showHelp || showDiagnostics || (showJournal && width < 850) ||
            height < 620 || width < 580)
        {
            return;
        }
        const float x = 20, y = 194, w = 304;
        const auto& combat = legacy.combat;
        const auto& memories = legacy.journey.Memories();
        std::string heading, objective, direction;
        int completed = 0, total = 0;
        Glyph glyph = Glyph::Compass;
        if (legacy.journey.StageTwo())
        {
            heading = "봉인된 연금원";
            completed = combat.SealActive(0) + combat.SealActive(1);
            total = 2;
            glyph = Glyph::Lock;
            objective = combat.bossDefeated      ? "기사대장 격파 · 입구 포털로 귀환"
                        : combat.FinalSealOpen() ? "남동쪽 기사대장 구역으로 이동"
                                                 : "수비대장 격파 후 E로 봉인 해제";
            direction = "입구 (8, 11)  /  E 귀환  ·  R 마을";
            const auto& journal = legacy.rpg.Journal();
            if (journal.Phase(QuestIds::RuinsRestoration) != Quests::Phase::Dormant)
            {
                heading = "연금원에 다시 켜는 불씨";
                completed =
                    journal.RuinsAttuned(0) + journal.RuinsAttuned(1) + journal.RuinsAttuned(2);
                total = 3;
                glyph = Glyph::Crystal;
                const auto next = journal.NextObjective(QuestIds::RuinsRestoration);
                objective = next < Quests::Find(QuestIds::RuinsRestoration)->objectives.size()
                                ? journal.ObjectiveText(QuestIds::RuinsRestoration, next)
                                : "세 불빛이 남았습니다. 에린·로웬의 후일담을 들어보세요.";
            }
            else if (combat.bossDefeated)
            {
                objective = "잿빛 게시판에서 연금원 조사 수락·보고";
            }
        }
        else if (const auto* record = memories.Tracked())
        {
            heading = memories.EventName(record->region);
            completed = static_cast<int>(record->phase) + 1;
            total = 5;
            objective = memories.Objective(*record);
            direction = RegionDirection(memories.TrackedIndex());
        }
        else
        {
            heading = "숲의 생존술";
            total = static_cast<int>(LevelOneCombat::Lesson::Count);
            for (int i = 0; i < total; ++i)
            {
                const auto lesson = static_cast<LevelOneCombat::Lesson>(i);
                if (combat.HasLearned(lesson))
                {
                    ++completed;
                }
                else if (objective.empty())
                {
                    objective = LevelOneCombat::LessonTitle(lesson);
                }
            }
            if (completed == total)
            {
                heading = "숲의 수호자";
                objective = combat.FarmingObjective();
                completed = combat.BossesDefeated();
                total = LevelOneMap::BossArenaCount;
            }
            direction = combat.bossAwakened
                            ? "수호자 " + std::to_string(combat.BossesDefeated()) + " / " +
                                  std::to_string(LevelOneMap::BossArenaCount)
                            : "각성까지 " + std::to_string(combat.kills) + " / " +
                                  std::to_string(combat.BossKillsRequired());
        }
        Panel(r, x, y, w, 124, Sage());
        Icon(r, glyph, x + 21, y + 24, 12, Sage());
        Text(r, x + 44, y + 29, heading, Paper(), w - 60);
        Pips(r, x + 22, y + 48, completed, total, Sage());
        Text(r, x + 18, y + 77, objective, Paper(), w - 36);
        Text(r, x + 18, y + 101, direction, Muted(), w - 36, .85f);
        Text(r, x + w - 80, y + 118, "O 탐험", Gold(), 70, .75f);
    }

    void DrawQuestTracker(Renderer& r)
    {
        using namespace GameUi;
        if (rpgMenu.Open() || showHelp || showJournal || showVillageMap || width < 900 ||
            height < 620)
        {
            return;
        }
        const auto& journal = legacy.rpg.Journal();
        const std::string id = journal.Tracked();
        const auto* definition = Quests::Find(id);
        if (!definition)
        {
            return;
        }
        const float x = width - 314.f, y = 246, w = 294;
        Panel(r, x, y, w, 138, Violet());
        Icon(r, Glyph::Book, x + 22, y + 26, 12, Violet());
        Text(r, x + 44, y + 31, definition->title, Paper(), w - 62);
        const auto next = journal.NextObjective(id);
        const bool active = journal.Phase(id) == Quests::Phase::Active;
        Text(r, x + 18, y + 61,
             active && next < definition->objectives.size() ? journal.ObjectiveText(id, next)
                                                            : journal.Status(id),
             Sage(), w - 36);
        const float fraction = active && next < definition->objectives.size()
                                   ? static_cast<float>(journal.Count(id, next)) /
                                         (std::max)(1u, definition->objectives[next].target)
                               : journal.Phase(id) == Quests::Phase::Ready ||
                                       journal.Phase(id) == Quests::Phase::Completed
                                   ? 1.f
                                   : 0.f;
        Bar(r, x + 20, y + 73, w - 40, 4, fraction, Violet());
        Text(r, x + 18, y + 101, QuestDirection(id), Muted(), w - 36, .85f);
        Text(r, x + 18, y + 126, "L  의뢰와 보상 확인", Gold(), w - 36, .85f);
    }

    void DrawInterface(Renderer& r)
    {
        using namespace GameUi;
        if (rpgMenu.Open())
        {
            return;
        }
        if (width < 480 || height < 480)
        {
            Text(r, 12, 28, "창을 480 × 480 이상으로 늘려 주세요.", Paper(), width - 24.f);
            return;
        }
        const auto& combat = legacy.combat;
        const float x = 20, y = 20, w = 304;
        Panel(r, x, y, w, 130);
        Ring(r, x + 32, y + 35, 21, Gold(), 12);
        Icon(r, Glyph::Crystal, x + 32, y + 32, 14, Violet());
        Text(r, x + 20, y + 65, std::to_string(combat.level), Paper(), 37, 1.1f);
        std::string district = legacy.journey.StageTwo() ? "봉인된 연금원"
                               : InHunting()             ? "잿빛 숲"
                                                         : "마을 사이의 길";
        const int village = VillageSociety::At(WorldX(), WorldY());
        if (legacy.journey.Away())
        {
            const auto region = legacy.journey.ActiveRegion();
            district =
                "먼 땅  " + std::to_string(region.first) + " : " + std::to_string(region.second);
        }
        if (village >= 0)
        {
            district = VillageSociety::Name(village);
        }
        Text(r, x + 66, y + 26, district, Gold(), w - 82);
        const std::string health = std::to_string(static_cast<int>(combat.health)) + " / " +
                                   std::to_string(static_cast<int>(combat.MaxHealth()));
        Text(r, x + 66, y + 49, "체력  " + health, Paper(), w - 82, .85f);
        Bar(r, x + 68, y + 56, w - 86, 11, combat.health / combat.MaxHealth(),
            Color(.66f, .24f, .29f));
        Text(r, x + 66, y + 86,
             "마력  " + std::to_string(static_cast<int>(legacy.skills.Mana())) + " / 100", Muted(),
             w - 82, .85f);
        Bar(r, x + 68, y + 92, w - 86, 5, legacy.skills.Mana() / 100, Color(.41f, .57f, .77f));
        const float xp = combat.level == 50
                             ? 1.f
                             : static_cast<float>(combat.experience) / combat.ExperienceNeeded();
        Bar(r, x + 18, y + 115, w - 36, 3, xp, Gold());
        Text(r, x + 18, y + 103, "Lv", Muted(), 30, .75f);
        Panel(r, x, y + 140, w, 33);
        Chip(r, Glyph::Coin, x + 9, y + 143, 104, std::to_string(legacy.rpg.Coins()));
        Chip(r, Glyph::Herb, x + 112, y + 143, 88, std::to_string(legacy.rpg.Herbs()), Sage());
        Chip(r, Glyph::Flask, x + 208, y + 143, 84, std::to_string(legacy.rpg.Tonics()), Violet());

        const float slotW = width >= 700 ? 92.f : 78.f, gap = 10;
        const float hotW = slotW * 3 + gap * 2, hotX = (width - hotW) / 2, hotY = height - 112.f;
        for (unsigned i = 0; i < 3; ++i)
        {
            const auto id = static_cast<PlayerSkills::Id>(i);
            const int rank = legacy.skills.Rank(id);
            const float cooldown = legacy.skills.Remaining(id), sx = hotX + i * (slotW + gap);
            const bool enough = legacy.skills.Mana() >= PlayerSkills::Cost(id);
            const bool available = rank > 0 && cooldown <= 0 && enough && InHunting() &&
                                   !combat.PlayerDead() && legacy.CanSave();
            const Color tint = rank == 0 ? Muted() : i == 0 ? Gold() : i == 1 ? Sage() : Violet();
            Panel(r, sx, hotY, slotW, 86, available ? tint : Color(.32f, .29f, .31f));
            Icon(r,
                 i == 0   ? Glyph::Bolt
                 : i == 1 ? Glyph::Shield
                          : Glyph::Reclaim,
                 sx + slotW / 2, hotY + 28, 19, tint);
            if (cooldown > 0)
            {
                const float fraction = (std::min)(1.f, cooldown / PlayerSkills::Cooldown(id));
                r.Rect(sx + 5, hotY + 5, slotW - 10, 45 * fraction, Color(.04f, .03f, .06f, .8f));
                Text(r, sx + slotW / 2 - 10, hotY + 35,
                     std::to_string(static_cast<int>(std::ceil(cooldown))), Paper(), 42, 1.15f);
            }
            Key(r, sx + 5, hotY + 6, PlayerSkills::Key(id), tint);
            Pips(r, sx + slotW / 2 - 13, hotY + 53, rank, 3, tint);
            const std::string state = rank == 0             ? "미습득"
                                      : !legacy.CanSave()   ? "잠김"
                                      : combat.PlayerDead() ? "행동 불가"
                                      : cooldown > 0        ? "재충전"
                                      : !enough             ? "마력 부족"
                                      : !InHunting()        ? "안전 지역"
                                                            : "준비";
            Text(r, sx + 9, hotY + 77, state, available ? Paper() : Muted(), slotW - 18, .85f);
        }
        if (legacy.skills.WardRemaining() > 0)
        {
            Text(r, hotX, hotY - 10,
                 "보호막  " +
                     std::to_string(static_cast<int>(std::ceil(legacy.skills.WardRemaining()))) +
                     "초",
                 Sage(), hotW);
        }
        if (width >= 1100)
        {
            const char* keys[] = {"I", "K", "L", "O", "C", "B"};
            const Glyph icons[] = {Glyph::Crystal, Glyph::Bolt,  Glyph::Book,
                                   Glyph::Compass, Glyph::Flask, Glyph::Coin};
            for (int i = 0; i < 6; ++i)
            {
                const float sx = 20 + i * 44.f;
                Icon(r, icons[i], sx + 14, height - 67.f, 12, Gold());
                Key(r, sx + 2, height - 49.f, keys[i]);
            }
        }
        Text(r, width - 148.f, height - 17.f, "H 조작  ·  F9 정보", Muted(), 140, .8f);
        std::string hint = noticeTimer > 0 ? notice : "";
        if (hint.empty())
        {
            const int rune = NearRuinsRune();
            hint = rune >= 0 ? (legacy.rpg.Journal().RuinsAttuned(static_cast<unsigned>(rune))
                                    ? "이 문양에는 복원의 불씨가 남아 있습니다."
                                    : "E  연금원의 문양 확인·안정화  /  L 복원 의뢰")
                   : NearPortal()
                       ? (legacy.journey.StageTwo() ? "E  마을로 귀환"
                                                    : "E  봉인된 연금원으로 · 권장 Lv.6~10")
                   : NearCamp()         ? "E  신호대와 방문객"
                   : ShopVillage() >= 0 ? "E / B  교역소  ·  L 의뢰  ·  C 연금술"
                   : NearAlchemyBench() ? "E / C  연금술 작업대"
                   : NearQuestContact() ? "E  에린과 대화  ·  L 치료 의뢰"
                                        : "";
        }
        if (!hint.empty())
        {
            const float toastW = (std::min)(660.f, width - 40.f);
            const auto lines = Wrap(r, hint, toastW - 48);
            const auto count = (std::min)(std::size_t(2), lines.size());
            const float toastH = 20.f + count * 20.f, tx = (width - toastW) / 2,
                        ty = hotY - toastH - 26;
            Panel(r, tx, ty, toastW, toastH, Sage());
            Icon(r, Glyph::Talk, tx + 18, ty + 20, 10, Sage());
            for (std::size_t i = 0; i < count; ++i)
            {
                Text(r, tx + 36, ty + 24 + i * 20, lines[i], Paper(), toastW - 48);
            }
        }
        if (showJournal)
        {
            const float dw = 308;
            const float dx = width >= 850 ? width - 328.f : (width - dw) / 2;
            const float dy = width >= 850 ? (height >= 700 ? 244.f : 20.f) : (height - 234.f) / 2;
            Panel(r, dx, dy, dw, 234, Sage());
            if (selectedResident >= 0 &&
                selectedResident < static_cast<int>(legacy.society.residents.size()))
            {
                const auto& resident = legacy.society.residents[selectedResident];
                Ring(r, dx + 38, dy + 43, 25, Gold(), 12);
                r.Ellipse(dx + 38, dy + 35, 8, 10, Muted());
                r.Triangle({dx + 22, dy + 59}, {dx + 38, dy + 43}, {dx + 54, dy + 59}, Muted());
                Text(r, dx + 78, dy + 35, VillageSociety::ResidentName(resident), Paper(), dw - 96,
                     1.1f);
                Text(r, dx + 78, dy + 58,
                     resident.courier ? "우편 배달부"
                                      : VillageSociety::Personality(resident.personality),
                     Gold(), dw - 96);
                const int relation = legacy.relationships.Score(resident, legacy.rpg);
                Text(r, dx + 18, dy + 92,
                     std::string(NpcRelationships::Label(relation)) + "  " +
                         std::to_string(relation),
                     Sage(), dw - 36);
                Text(r, dx + 18, dy + 118, VillageSociety::StateLabel(resident.state), Paper(),
                     dw - 36);
                Text(r, dx + 18, dy + 144,
                     std::string(VillageSociety::Name(resident.village)) + "  " +
                         std::to_string(resident.lot + 1) + "번 집",
                     Muted(), dw - 36);
                Text(r, dx + 18, dy + 168,
                     "소식을 아는 마을  " +
                         std::to_string(VillageSociety::KnownVillages(resident)) + " / 7",
                     Muted(), dw - 36);
                Text(r, dx + 18, dy + 192,
                     resident.destination >= 0
                         ? std::string("가는 곳  ") + VillageSociety::Name(resident.destination)
                         : "이웃과 소식을 나누는 중",
                     Muted(), dw - 36);
                Text(r, dx + 18, dy + 221, "J 접기  ·  가까이 다가가 E 대화", Gold(), dw - 36,
                     .85f);
            }
            else
            {
                Icon(r, Glyph::Talk, dx + dw / 2, dy + 64, 30, Sage());
                Text(r, dx + 24, dy + 122, "아직 만난 주민이 없습니다.", Paper(), dw - 48);
                Text(r, dx + 24, dy + 154, "가까운 주민에게 E로 말을 걸어 보세요.", Muted(),
                     dw - 48);
                Text(r, dx + 24, dy + 216, "J  접기", Gold(), dw - 48);
            }
        }
        if (showDiagnostics && !showHelp && !(showJournal && width < 850))
        {
            const float dx = 20, dy = height >= 760 ? 334.f : 194.f, dw = 304;
            Panel(r, dx, dy, dw, 164, Muted());
            Text(r, dx + 16, dy + 25, fpsLabel + "  /  F9 닫기", Sage(), dw - 32);
            Text(r, dx + 16, dy + 48,
                 "청크 " + std::to_string(chunkX) + "," + std::to_string(chunkY) + "  /  로딩 " +
                     std::to_string(chunks.size()),
                 Muted(), dw - 32);
            Text(r, dx + 16, dy + 71,
                 "공격 " + std::to_string(static_cast<int>(combat.Damage())) + "  /  무기 +" +
                     std::to_string(combat.weaponRank),
                 Paper(), dw - 32);
            Text(r, dx + 16, dy + 94,
                 "사거리 " + std::to_string(combat.AttackRange()).substr(0, 4) + "  /  습득 " +
                     std::to_string(combat.MagnetRadius()).substr(0, 4),
                 Muted(), dw - 32);
            const auto& fx = r.Effects().settings;
            Text(r, dx + 16, dy + 117,
                 std::string("후처리 ") +
                     (r.Effects().IsReady() ? (fx.enabled ? "켜짐" : "꺼짐") : "사용 불가") +
                     "  /  F1~8 효과",
                 Muted(), dw - 32);
            Text(r, dx + 16, dy + 141, legacy.saveStatus, Sage(), dw - 32, .85f);
        }
        if (showHelp)
        {
            r.Rect(0, 0, static_cast<float>(width), static_cast<float>(height),
                   Color(.025f, .02f, .04f, .85f));
            const float hw = (std::min)(720.f, width - 40.f), hh = 408, hx = (width - hw) / 2,
                        hy = (height - hh) / 2;
            Panel(r, hx, hy, hw, hh, Gold());
            Icon(r, Glyph::Compass, hx + 32, hy + 34, 18, Gold());
            Text(r, hx + 66, hy + 40, "여행자의 길잡이", Paper(), hw - 90, 1.3f);
            const char* instructions[] = {"W A S D  이동   /   Shift 달리기   /   + - 확대·축소",
                                          "자동 공격·습득   /   Z 공명탄   X 보호막   V 생명 환원",
                                          "E  주민·사물과 상호작용, 채집, 신호대, 포털",
                                          "I 소지품·장비·성장   /   K 주술 습득·강화",
                                          "L 의뢰와 보상   /   O 외부 지역의 기록",
                                          "C 연금술 제작   /   B 마을 교역소",
                                          "J 주민 정보   /   M 마을 경로   /   N 미니맵",
                                          "R 마을 귀환   /   Q 사거리   /   1·2·3 감정",
                                          "메뉴: ↑↓ 선택 / ←→ 항목·수량 / Enter 실행",
                                          "PgUp·PgDn 상세 설명   /   Esc 메뉴 닫기·저장 종료",
                                          "F9 진단 정보   /   F1~8 효과 설정   /   G 격자"};
            for (int i = 0; i < 11; ++i)
            {
                Text(r, hx + 24, hy + 86 + i * 26, instructions[i], i % 2 ? Muted() : Paper(),
                     hw - 48, hw < 600 ? .85f : 1.f);
            }
            Text(r, hx + 24, hy + 390, "H 또는 Esc  길잡이 접기", Gold(), hw - 48);
        }
    }

    void DrawSaveWarning(Renderer& r)
    {
        if (legacy.CanSave() && legacy.saveStatus.find("오류") == std::string::npos &&
            legacy.saveStatus.find("실패") == std::string::npos)
        {
            return;
        }
        const float w = (std::min)(720.f, width - 24.f), x = (width - w) / 2;
        GameUi::Panel(r, x, 8, w, 42, GameUi::Danger());
        GameUi::Icon(r, GameUi::Glyph::Lock, x + 18, 29, 10, GameUi::Danger());
        GameUi::Text(r, x + 38, 35, legacy.saveStatus, GameUi::Danger(), w - 50);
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
        context.regions = &legacy.journey.Memories();
        context.activeRegion = legacy.journey.ActiveRegion();
        context.campSafe = CampSafe();
        if (rpgMenu.Current() == RpgMenu::Page::Exploration)
        {
            context.regionDestination =
                RegionDirection(rpgMenu.SelectedRegion(context.regions->Count()));
        }
        context.relations = &legacy.relationships;
        context.skills = &legacy.skills;
        const auto& combat = legacy.combat;
        std::ostringstream stats;
        stats << "레벨 " << combat.level << " / 무기 +" << combat.weaponRank << " / 공격력 "
              << static_cast<int>(combat.Damage()) << "\n공격 간격 " << std::fixed
              << std::setprecision(2) << combat.FireCooldown() << "초 / 사거리 "
              << combat.AttackRange() << " / 습득 반경 " << combat.MagnetRadius();
        if (combat.level == 50)
        {
            stats << "\n명성 " << std::setprecision(0) << combat.renown;
        }
        else
        {
            stats << "\n경험치 " << combat.experience << " / " << combat.ExperienceNeeded();
        }
        context.playerStats = stats.str();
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

    QuestDestination RegionTarget(std::size_t index) const
    {
        const auto& memories = legacy.journey.Memories();
        const auto* record = memories.At(index);
        if (!record)
        {
            return {};
        }
        if (record->phase == RegionMemories::Phase::Delivery)
        {
            const int village = memories.Destination(record->region);
            const auto post = VillageSociety::PostOffice(village);
            return {true, post.x, post.y,
                    std::string(VillageSociety::Name(village)) + " 우체국 / O 결과 전달"};
        }
        return {true, static_cast<double>(record->region.first * LevelOneMap::Size) + 40,
                static_cast<double>(record->region.second * LevelOneMap::Size) + 40,
                std::string(memories.EventName(record->region)) + " 신호대 / " +
                    RegionMemories::PhaseName(record->phase)};
    }

    std::string RegionDirection(std::size_t index) const
    {
        const auto target = RegionTarget(index);
        if (!target.valid)
        {
            return "아직 탐험한 외부 지역이 없습니다.";
        }
        return target.name + " (" + std::to_string(static_cast<long long>(target.x)) + "," +
               std::to_string(static_cast<long long>(target.y)) + ") / " +
               std::to_string(
                   static_cast<long long>(std::hypot(WorldX() - target.x, WorldY() - target.y))) +
               "타일";
    }

    QuestDestination RuinsQuestTarget(const std::string& id) const
    {
        const auto& journal = legacy.rpg.Journal();
        const auto* definition = Quests::Find(id);
        const auto next = journal.NextObjective(id);
        const bool active = journal.Phase(id) == Quests::Phase::Active;
        const auto* objective = active && definition && next < definition->objectives.size()
                                    ? &definition->objectives[next]
                                    : nullptr;
        const bool stage = legacy.journey.StageTwo();
        const auto entry = [&]() -> QuestDestination
        {
            return {true, legacy.journey.OriginX() + 8, legacy.journey.OriginY() + 11,
                    "연금원 입구 포털 / E 마을 귀환"};
        };
        if (objective && objective->hint == Quests::Hint::Ruins)
        {
            if (!stage)
            {
                return legacy.journey.Away()
                           ? QuestDestination{false, 0, 0, "R로 잿빛 마을 귀환 후 동쪽 포털 E"}
                           : QuestDestination{true, 12, 11, "광장 동쪽 연금원 포털 / E 진입"};
            }
            if (objective->kind == Quests::Goal::RuinsEntered)
            {
                return {false, 0, 0, "연금원 방문 기록 확인 중"};
            }
            unsigned index = objective->kind == Quests::Goal::RuinsAttune    ? objective->subject
                             : objective->kind == Quests::Goal::RuinsCaptain ? 2u
                             : legacy.combat.SealActive(0)                   ? 1u
                                                                             : 0u;
            const auto arena = LevelOneMap::BossArena(static_cast<int>(index));
            return {true, legacy.journey.OriginX() + arena.x, legacy.journey.OriginY() + arena.y,
                    std::string(farmingMap.ArenaName(static_cast<int>(index))) +
                        (objective->kind == Quests::Goal::RuinsAttune  ? " / E 문양 안정화"
                         : objective->kind == Quests::Goal::RuinsSeals ? " / 처치 후 E 봉인 해제"
                                                                       : " / 기사대장 격파")};
        }
        if (stage)
        {
            return entry();
        }
        if (legacy.journey.Away())
        {
            return {false, 0, 0, "R로 잿빛 마을 귀환 후 의뢰 상담·보고"};
        }
        if (objective && objective->kind == Quests::Goal::NamedTalk)
        {
            const auto* resident = legacy.society.FindResident(objective->subject);
            if (resident)
            {
                return {true, resident->position.x, resident->position.y,
                        VillageSociety::ResidentName(*resident) + " / E 연금원 복원 상담"};
            }
        }
        return {true, 10, 13, "잿빛 마을 게시판 / L 수락·보고"};
    }

    QuestDestination QuestTarget(const std::string& id) const
    {
        const auto& journal = legacy.rpg.Journal();
        if (journal.Phase(id) == Quests::Phase::Completed)
        {
            return {false, 0, 0, "의뢰 완료"};
        }
        if (Quests::RuinsQuest(id))
        {
            return RuinsQuestTarget(id);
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
        journal.ObserveRuins(legacy.journey.RuinsEvidence(legacy.combat));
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
        legacy.journey.RememberCombat(legacy.combat);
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

    void PlaceRuinsRunes()
    {
        if (!legacy.journey.StageTwo() || !legacy.combat.bossDefeated)
        {
            return;
        }
        for (unsigned i = 0; i < 3; ++i)
        {
            const auto arena = LevelOneMap::BossArena(static_cast<int>(i));
            const double x = arena.x + CombatOffsetX(), y = arena.y + CombatOffsetY();
            if (!OnScreen(x, y, 300))
            {
                continue;
            }
            const auto& journal = legacy.rpg.Journal();
            const bool done = journal.RuinsAttuned(i), ready = journal.CanAttuneRuins(i);
            const Color tint = done ? GameUi::Sage() : ready ? GameUi::Gold() : GameUi::Muted();
            const std::string id = "ruins/rune/" + std::to_string(i);
            PlaceRing(id + "/ring", "effects", x, y, 1.65f, tint, !done);
            if (done)
            {
                PlaceSprite(id + "/lantern", "effects", x + .9, y - .6, {Lantern, false});
            }
            Actor& mark = Place(id, "effects", x, y, ActorLayer::Object);
            mark.onDraw = [done, ready, tint, this](Renderer& r, const Actor& actor)
            {
                const auto& pose = actor.WorldTransform();
                const auto p = Project(pose.x, pose.y);
                GameUi::Ring(r, p.x, p.y - 36 * zoom, 18 * zoom, tint, 6);
                GameUi::Icon(r, done ? GameUi::Glyph::Check : GameUi::Glyph::Crystal, p.x,
                             p.y - 36 * zoom, 10 * zoom, tint);
                if (std::hypot(pose.x - localX, pose.y - localY) <= 5)
                {
                    GameUi::Text(r, p.x - 64, p.y - 64 * zoom,
                                 done    ? "불씨 보존"
                                 : ready ? "E  문양 안정화"
                                         : "봉인의 잔향",
                                 tint, 170);
                }
            };
        }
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
        if (RegionMemories::External(legacy.journey.ActiveRegion()))
        {
            const auto* record = legacy.journey.Memories().Find(legacy.journey.ActiveRegion());
            const double x = 40 + CombatOffsetX(), y = 40 + CombatOffsetY();
            if (record && OnScreen(x, y, 400))
            {
                const auto phase = record->phase;
                const Color color =
                    phase == RegionMemories::Phase::Settled      ? Color(.4f, .9f, .5f, .8f)
                    : phase == RegionMemories::Phase::Unrestored ? Color(.6f, .6f, .5f, .8f)
                                                                 : Color(.3f, .85f, .9f, .8f);
                PlaceRing("expedition/camp-ring", "effects", x, y, 2.3f, color,
                          phase == RegionMemories::Phase::Unrestored);
                if (phase != RegionMemories::Phase::Unrestored)
                {
                    PlaceSprite("expedition/camp-lantern", "effects", x - .8, y - .5,
                                {Lantern, false});
                    PlaceSprite("expedition/camp-cargo", "effects", x + .9, y + .6,
                                {Barrel, false});
                }
                if (phase >= RegionMemories::Phase::Request)
                {
                    Actor& guest =
                        Place("expedition/guest", "residents", x + 1.1, y - .6, ActorLayer::Object);
                    const std::string identity = RegionMemories::Id(record->region) + "/visitor";
                    if (modelAssets && modelAssets->Ready() &&
                        (!guest.model || guest.model->meshId != identity))
                    {
                        guest.model = std::make_shared<Models::Component>();
                        guest.model->meshId = identity;
                        guest.model->npc = true;
                        guest.model->civilianWalk = true;
                        guest.model->appearance = modelAssets->DefaultAppearance(identity);
                    }
                    guest.onDraw = [this](Renderer& r, const Actor& object)
                    {
                        const auto& pose = object.WorldTransform();
                        const auto p = Project(pose.x, pose.y);
                        if (object.model &&
                            r.ModelSystem().Queue(
                                *object.model,
                                {p.x, p.y,
                                 static_cast<float>((pose.x - localX + pose.y - localY) * .6123724),
                                 static_cast<float>(pose.scale), zoom},
                                41.1, 39.4, modelClock))
                        {
                            return;
                        }
                        r.Rect(p.x - 6 * zoom, p.y - 20 * zoom, 12 * zoom, 20 * zoom,
                               Color(.25f, .65f, .75f));
                        r.Ellipse(p.x, p.y - 26 * zoom, 6 * zoom, 6 * zoom,
                                  Color(.83f, .72f, .58f));
                    };
                }
            }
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
            PlaceRuinsRunes();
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

        // Keep overlays in one ordered UI pass, including actors first opened after loading.
        Actor& hud = Place("hud", "ui", 0, 0, ActorLayer::Interface);
        hud.onDraw = [this](Renderer& r, const Actor&)
        {
            if (rpgMenu.Open())
            {
                rpgMenu.Draw(r, width, height, legacy.rpg, legacy.combat.level, MenuContext());
            }
            else
            {
                DrawInterface(r);
                DrawFarmingGuide(r);
                if (showMinimap || showVillageMap)
                {
                    DrawLevelMap(r);
                }
                DrawQuestTracker(r);
            }
            DrawSaveWarning(r);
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
        legacy.journey.RememberCombat(legacy.combat);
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
        return rpgMenu.Open() || showHelp;
    }

    bool CloseRpg()
    {
        if (showHelp)
        {
            showHelp = false;
            return true;
        }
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
        showHelp = false;
        rpgMenu.Toggle(page);
        if (page == RpgMenu::Page::Journal && rpgMenu.Open())
        {
            const auto& journal = legacy.rpg.Journal();
            const auto* story = WorldStories::At(RegionalQuestVillage());
            const bool localQuest = story && (journal.CanAccept(story->id) ||
                                              journal.Phase(story->id) == Quests::Phase::Active ||
                                              journal.Phase(story->id) == Quests::Phase::Ready);
            rpgMenu.SelectQuest(localQuest ? story->id : journal.Tracked());
            // At the starting board, surface the new continuation without changing HUD tracking.
            if (RegionalQuestVillage() == 0)
            {
                if (journal.Phase(QuestIds::RuinsSurvey) == Quests::Phase::Active ||
                    journal.Phase(QuestIds::RuinsSurvey) == Quests::Phase::Ready ||
                    journal.CanAccept(QuestIds::RuinsSurvey))
                {
                    rpgMenu.SelectQuest(QuestIds::RuinsSurvey);
                }
                else if (journal.Phase(QuestIds::RuinsRestoration) == Quests::Phase::Active ||
                         journal.Phase(QuestIds::RuinsRestoration) == Quests::Phase::Ready)
                {
                    rpgMenu.SelectQuest(QuestIds::RuinsRestoration);
                }
            }
        }
        if (page == RpgMenu::Page::Exploration && rpgMenu.Open())
        {
            rpgMenu.SelectRegion(legacy.journey.Memories().TrackedIndex());
        }
    }

    bool HelpOpen() const
    {
        return showHelp;
    }

    void ToggleHelp()
    {
        if (!rpgMenu.Open())
        {
            showHelp = !showHelp;
        }
    }

    void ToggleDiagnostics()
    {
        showDiagnostics = !showDiagnostics;
    }

    void ScrollRpgDetails(int direction)
    {
        rpgMenu.ScrollDetails(direction);
    }

    void NavigateRpg(int direction)
    {
        const auto options = rpgMenu.Options(legacy.rpg, legacy.combat.level, MenuContext());
        rpgMenu.Navigate(direction, options.size());
    }

    void AdjustTradeQuantity(int direction)
    {
        if (rpgMenu.Current() == RpgMenu::Page::Exploration)
        {
            rpgMenu.AdjustRegion(direction, legacy.journey.Memories().Count());
            return;
        }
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
        case Action::NpcRuinsQuest:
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
                option.action == Action::NpcRuinsQuest
                    ? (legacy.rpg.Journal().Phase(QuestIds::RuinsSurvey) == Quests::Phase::Completed
                           ? QuestIds::RuinsRestoration
                           : QuestIds::RuinsSurvey)
                : option.action == Action::NpcRegionalQuest && story ? story->id
                                                                     : QuestIds::Erin);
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
        if (option.action == RpgMenu::Action::CampInteract)
        {
            InteractCamp();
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
        case Action::TrackRegion:
        {
            auto& memories = legacy.journey.Memories();
            changed = memories.Track(rpgMenu.SelectedRegion(memories.Count()));
            message = "탐험 흔적 추적 / " + RegionDirection(memories.TrackedIndex());
            break;
        }
        case Action::ReportRegion:
        {
            auto& memories = legacy.journey.Memories();
            const auto index = rpgMenu.SelectedRegion(memories.Count());
            unsigned experience = 0;
            changed = memories.Report(index, RegionalQuestVillage(), legacy.rpg, experience);
            if (changed)
            {
                legacy.combat.GrantExperience(experience);
                const auto& record = *memories.At(index);
                message = std::string(memories.EventName(record.region)) +
                          " 결과 전달 / 공동 야영지 정착 / XP " + std::to_string(experience) +
                          " / 동전 " + std::to_string(memories.Coins(record.region));
                monitoring.Record("region_event_completed", message,
                                  VillageSociety::Id(memories.Destination(record.region)),
                                  RegionMemories::Id(record.region));
            }
            break;
        }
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
        Notice(
            legacy.combat.bossDefeated
                ? "연금원의 처치 기록이 남아 있습니다. 복원 의뢰는 L, 세 문양 가까이에서는 E로 "
                  "확인하세요."
                : "2단계: 봉인된 연금원. 수비대장 두 명을 처치하고 봉인석에 접근해 E를 누르세요.");
        ObserveQuests();
        Save();
    }

    int NearRuinsRune() const
    {
        if (!legacy.journey.StageTwo() || !legacy.combat.bossDefeated)
        {
            return -1;
        }
        for (int i = 0; i < 3; ++i)
        {
            const auto arena = LevelOneMap::BossArena(i);
            if (std::hypot(CombatX() - arena.x, CombatY() - arena.y) < 2.5)
            {
                return i;
            }
        }
        return -1;
    }

    void InteractRuinsRune(unsigned index)
    {
        if (index >= 3 || NearRuinsRune() != static_cast<int>(index) || !legacy.CanSave() ||
            legacy.combat.PlayerDead() || RpgOpen())
        {
            return;
        }
        auto& journal = legacy.rpg.Journal();
        if (journal.RuinsAttuned(index))
        {
            Notice("이미 안정된 문양입니다. L에서 다음 복원 목표를 확인하세요.");
            return;
        }
        if (!journal.CanAttuneRuins(index))
        {
            Notice(journal.Phase(QuestIds::RuinsRestoration) == Quests::Phase::Dormant
                       ? "잿빛 게시판에서 연금원 조사를 보고한 뒤 에린·로웬과 상담하세요."
                       : "복원 순서가 아직 아닙니다. " +
                             QuestDirection(QuestIds::RuinsRestoration));
            return;
        }
        for (const auto& enemy : legacy.combat.enemies)
        {
            if (enemy.health > 0 && (!enemy.boss || legacy.combat.bossAwakened) &&
                std::hypot(enemy.x - CombatX(), enemy.y - CombatY()) <= 6)
            {
                Notice("문양을 안정화하려면 주변 6타일의 적을 먼저 정리하세요.");
                return;
            }
        }
        if (journal.AttuneRuins(index))
        {
            journal.Track(QuestIds::RuinsRestoration);
            ObserveQuests();
            const std::string message =
                index == 2
                    ? "세 문양에 불씨를 이었습니다. 잿빛 게시판에 돌아가 L로 복원을 보고하세요."
                    : "문양을 안정화했습니다. " + QuestDirection(QuestIds::RuinsRestoration);
            monitoring.Record("ruins_rune_attuned", message, "", QuestIds::RuinsRestoration);
            Notice(message);
            Save();
        }
    }

    bool NearCamp() const
    {
        return RegionMemories::External(legacy.journey.ActiveRegion()) &&
               std::hypot(CombatX() - 40, CombatY() - 40) <= 2.6;
    }

    bool CampSafe() const
    {
        if (!NearCamp() || !legacy.CanSave() || legacy.combat.PlayerDead())
        {
            return false;
        }
        for (const auto& enemy : legacy.combat.enemies)
        {
            if (enemy.health > 0 && (!enemy.boss || legacy.combat.bossAwakened) &&
                std::hypot(enemy.x - CombatX(), enemy.y - CombatY()) <= 6)
            {
                return false;
            }
        }
        return true;
    }

    void InteractCamp()
    {
        rpgMenu.Navigate(0, 0);
        if (!NearCamp())
        {
            rpgMenu.Notify("해당 신호대에 다시 접근하세요.");
            return;
        }
        if (!legacy.CanSave() || legacy.combat.PlayerDead())
        {
            rpgMenu.Notify("저장 상태와 생존 상태를 확인한 뒤 신호대를 이용하세요.");
            return;
        }
        if (!CampSafe())
        {
            rpgMenu.Notify("주변 적과 6타일 이상 거리를 확보한 뒤 신호대에 접근하세요.");
            return;
        }
        legacy.journey.RememberCombat(legacy.combat);
        auto& memories = legacy.journey.Memories();
        const auto region = legacy.journey.ActiveRegion();
        const auto result = memories.Interact(region, legacy.rpg);
        using Result = RegionMemories::Result;
        if (result == Result::Restored || result == Result::Helped)
        {
            const std::string message =
                result == Result::Restored
                    ? "신호대를 복구했습니다. 이 지역을 떠났다가 다시 방문하면 신호를 본 방문객이 "
                      "찾아옵니다."
                    : std::string(memories.EventName(region)) + " 요청을 도왔습니다. " +
                          VillageSociety::Name(memories.Destination(region)) +
                          " 우체국에서 O로 결과를 전달하세요.";
            Notice(message);
            rpgMenu.Notify(message);
            monitoring.Record(result == Result::Restored ? "region_beacon_restored"
                                                         : "region_request_helped",
                              message, "", RegionMemories::Id(region));
            Save();
            return;
        }
        const auto* record = memories.Find(region);
        std::string message =
            record ? memories.Objective(*record) : "외부 지역 기록을 찾을 수 없습니다.";
        if (result == Result::NeedMaterials)
        {
            message = "필요한 재료가 부족합니다. " + message;
        }
        if (result == Result::NeedBoss)
        {
            message = "요청 구역의 보스 처치 기록이 먼저 필요합니다. " + message;
        }
        if (result == Result::Delivery)
        {
            message = std::string(VillageSociety::Name(memories.Destination(region))) +
                      " 우체국/게시판에서 O 결과 전달";
        }
        Notice(message);
        rpgMenu.Notify(message);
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
            if (!legacy.CanSave() || legacy.combat.PlayerDead())
            {
                Notice("저장 상태와 생존 상태를 확인한 뒤 봉인·문양을 조작하세요.");
                return;
            }
            const int rune = NearRuinsRune();
            if (rune >= 0)
            {
                InteractRuinsRune(static_cast<unsigned>(rune));
                return;
            }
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
                        ObserveQuests();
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
            Notice(
                legacy.combat.bossDefeated
                    ? "L 연금원 복원 의뢰 / 수비대장·기사대장의 세 터에서 E 문양 확인 / R 마을 귀환"
                    : "E: 입구 포털에서 귀환 / 수비대장 자리에서 봉인 해제. R: 마을 귀환.");
            return;
        }
        if (NearCamp())
        {
            ToggleRpg(RpgMenu::Page::Exploration);
            rpgMenu.SelectRegion(legacy.journey.Memories().IndexOf(legacy.journey.ActiveRegion()));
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
