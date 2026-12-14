#pragma once
#include "Renderer.h"
#include "LegacyState.h"
#include "LevelOneMap.h"
#include "SceneGraph.h"
#include "WorldMonitoring.h"
#include "RpgMenu.h"
#include "WorldServices.h"
#include "WorldHud.h"
#include "CombatPresentation.h"
#include "WorldAtmosphere.h"
#include "CampTravel.h"
#include "CampRest.h"
#include "ExpeditionReport.h"
#include "WorldHudControls.h"
#include "SupplyGuide.h"
#include "NpcGuide.h"
#include "WorldScenery.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <cstdint>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>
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
        Kind growing = Ground;
        float tint = 0;
        bool road = false;
        int village = -1;
        bool bossClearing = false;
        bool plaza = false, market = false, garden = false, gate = false;
    };

    using Key = std::pair<std::int64_t, std::int64_t>;
    using Chunk = std::array<Tile, 256>;
    std::map<Key, Chunk> chunks;
    std::set<LegacyState::Harvest> dirtyResourceTiles;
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
        int hunter = -1;
        bool roadEnemy = false;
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
    std::shared_ptr<const Monitoring::Labels> monitoringLabels;
    bool showVillageMap = false, showMinimap = true;
    bool showHelp = false, showDiagnostics = false;
    bool showLivingWorld = false;
    WorldAtmosphere::View frameEnvironment;
    unsigned sceneryBudget = 0;
    LevelOneMap farmingMap;
    LevelOneMap convoyMap;

    using MinimapSpan = WorldMinimapSpan;

    std::vector<MinimapSpan> minimapSpans;
    float saveTimer = 0, noticeTimer = 10;
    float tonicFeedback = 0;
    float restRemaining = 0, restHealth = 0;
    int restVillage = -1;
    int restKills = 0;
    WorldPosition restOrigin;
    ExpeditionReport expeditionReport;
    WorldHudControls hudControls;
    WorldNearbyResident nearbyResident;
    WorldNearbyResource nearbyResource;
    bool savePending = false, resetRegionScene = false;
    bool showJournal = false;
    RpgMenu rpgMenu;
    unsigned dialogueResident = 0;
    float relationshipTimer = 0;
    WorldPosition skillEffectPosition;
    WorldPosition skillEffectOrigin;
    double lastMoveX = 0, lastMoveY = 1;
    int trackedBoss = -1, victoryBoss = -1;
    unsigned victoryCount = 0;
    float victoryRemaining = 0;
    RegionMemories::Key trackedBossRegion{0, 0}, victoryRegion{0, 0};
    bool detailedAtmosphere = true;
    SupplyGuide::Goal supplyGoal;
    SupplyGuide::View supplyView;
    int trackedResident = -1;
    NpcGuide::View npcView;
    PatrolContracts::Guide patrolView;
    bool patrolPlaying = false;
    SupplyGuide::Node supplyNode;
    Key supplyScanCursor{0, 0};
    bool supplyScanStarted = false;
    Kind supplySearchKind = Ground;

    using QuestDestination = WorldServices::QuestDestination;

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
        return Services().InHunting();
    }

    WorldServices Services() const
    {
        return {legacy, farmingMap, WorldX(), WorldY(), CombatX(), CombatY()};
    }

    WorldAtmosphere::View Atmosphere() const
    {
        return WorldAtmosphere::Evaluate(legacy.regrowth.Elapsed(), WorldX(), WorldY(),
                                         legacy.journey.StageTwo());
    }

    WorldHud Hud() const
    {
        WorldHudFrame frame{notice, fpsLabel, minimapSpans, supplyView, npcView, patrolView};
        frame.width = width;
        frame.height = height;
        frame.chunkX = chunkX;
        frame.chunkY = chunkY;
        frame.loadedChunks = chunks.size();
        frame.showVillageMap = showVillageMap;
        frame.showMinimap = showMinimap;
        frame.showHelp = showHelp;
        frame.showDiagnostics = showDiagnostics;
        frame.showJournal = showJournal;
        frame.showLivingWorld = showLivingWorld;
        frame.convoyBattle = legacy.convoyAmbush.Active() && !legacy.journey.StageTwo();
        frame.cargoRecovery = legacy.cargoRecovery.Active() && !legacy.journey.StageTwo();
        frame.roadAlert =
            (legacy.roadEvents.Active() || frame.convoyBattle || frame.cargoRecovery) &&
            !legacy.journey.StageTwo();
        frame.menuOpen = rpgMenu.Open();
        frame.selectedResident = selectedResident;
        frame.noticeTimer = noticeTimer;
        frame.tonicFeedback = tonicFeedback;
        frame.restRemaining = restRemaining;
        frame.restVillage = restVillage;
        frame.expeditionSummary = expeditionReport.Visible();
        frame.hudControls = &hudControls;
        frame.nearbyResident = &nearbyResident;
        frame.nearbyResource = &nearbyResource;
        frame.hasExpeditionSummary = expeditionReport.HasSummary();
        const bool roadBattle =
            legacy.convoyAmbush.Contains(WorldX(), WorldY(), legacy.journey.StageTwo(), convoyMap);
        frame.skillCombat = roadBattle ? legacy.convoyAmbush.warning <= 0 : InHunting();
        frame.trackedBoss = trackedBossRegion == legacy.journey.ActiveRegion() ? trackedBoss : -1;
        frame.victoryBoss = victoryBoss;
        frame.victoryCount = victoryCount;
        frame.victoryRemaining =
            victoryRegion == legacy.journey.ActiveRegion() ? victoryRemaining : 0;
        frame.atmosphere = frameEnvironment;
        frame.detailedAtmosphere = detailedAtmosphere;
        return {Services(), frame};
    }

    PatrolContracts::Location PatrolPosition(int village) const
    {
        auto position = legacy.patrolContracts.Locate(
            village, legacy.livingWorld, legacy.journey.ActiveRegion(), legacy.journey.StageTwo());
        if (legacy.convoyAmbush.Active() && legacy.patrolContracts.Reserved() == village)
        {
            position.health *= legacy.convoyAmbush.guardFraction;
            position.cooldown = legacy.convoyAmbush.guardCooldown;
        }
        if (position.valid && legacy.cargoRecovery.CrewForVillage(village))
        {
            position.x = legacy.cargoRecovery.crewX;
            position.y = legacy.cargoRecovery.crewY;
            position.recovering = true;
            position.returning = legacy.cargoRecovery.CrewReturning();
        }
        return position;
    }

    int HeldPatrol() const
    {
        if (rpgMenu.Current() != RpgMenu::Page::Patrol)
        {
            return -1;
        }
        const int village = rpgMenu.SelectedPatrol();
        const auto position = PatrolPosition(village);
        return position.valid && std::hypot(position.x - WorldX(), position.y - WorldY()) < 2.4
                   ? village
                   : -1;
    }

    int NearPatrol() const
    {
        if (legacy.journey.StageTwo() || legacy.combat.PlayerDead())
        {
            return -1;
        }
        int found = -1;
        double distance = 2.4;
        for (int village = 0; village < 7; ++village)
        {
            const auto position = PatrolPosition(village);
            const double candidate = std::hypot(position.x - WorldX(), position.y - WorldY());
            if (position.valid && candidate < distance)
            {
                found = village;
                distance = candidate;
            }
        }
        return found;
    }

    int HeldConvoyCourier() const
    {
        return legacy.cargoRecovery.Active()  ? legacy.cargoRecovery.HeldCourier()
               : legacy.convoyAmbush.Active() ? legacy.convoyAmbush.HeldCourier()
                                              : legacy.roadEvents.HeldCourier();
    }

    void CaptureCargoImpact()
    {
        const auto impact = legacy.convoyAmbush.TakeCargoImpact();
        if (legacy.cargoRecovery.Start(impact, legacy.patrolContracts, legacy.economy,
                                       legacy.society))
        {
            savePending = true;
            monitoring.Record("cargo_scattered",
                              "실제 피격으로 운송 화물 일부의 현장 회수가 필요합니다.");
        }
    }

    void CaptureWorld()
    {
        legacy.livingWorld.Capture(legacy.combat, legacy.journey.ActiveRegion(),
                                   legacy.regrowth.Elapsed(), CombatX(), CombatY());
        legacy.patrolContracts.ObserveHunts(legacy.livingWorld.TakeJointHunts());
    }

    void RefreshCombatRegion()
    {
        CaptureWorld();
        if (legacy.journey.Select(legacy.combat, chunkX, chunkY))
        {
            UpdateBossGuide();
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

    void BuildMonitoringLabels()
    {
        auto labels = std::make_shared<Monitoring::Labels>();
        for (int village = 0; village < VillageSociety::VillageCount; ++village)
        {
            labels->villages[village] = VillageSociety::Id(village);
            for (int lot = 0; lot < VillageSociety::LotCount(village); ++lot)
            {
                labels->houses.push_back(
                    {VillageSociety::HomeId(village, lot), labels->villages[village]});
            }
        }
        for (const auto& resident : legacy.society.residents)
        {
            labels->residents.emplace(
                resident.id, Monitoring::Labels::Resident{VillageSociety::ResidentId(resident.id),
                                                          VillageSociety::ResidentName(resident)});
        }
        for (int i = 0; i < 7; ++i)
        {
            labels->states[i] = VillageSociety::StateCode(static_cast<VillageSociety::State>(i));
        }
        for (int i = 0; i < 3; ++i)
        {
            labels->traits[i] = VillageSociety::Personality(i);
        }
        labels->standings = {
            {NpcRelationships::Label(-5), NpcRelationships::Label(0), NpcRelationships::Label(8)}};
        monitoringLabels = std::move(labels);
    }

    void CaptureMonitoringWorld(Monitoring::Snapshot& snapshot) const
    {
        auto& world = snapshot.world;
        const auto& living = legacy.livingWorld;
        world.elapsedSeconds = legacy.regrowth.Elapsed();
        world.stageTwo = legacy.journey.StageTwo();
        world.saveWritable = legacy.CanSave();
        world.saveStatus = legacy.saveStatus;
        world.generation = living.Generation();
        world.deaths = living.deaths;
        world.toughness = living.Toughness();
        world.strength = living.Strength();
        for (std::size_t i = 0; i < world.raids.size(); ++i)
        {
            const auto& raid = i == 0 ? living.champion : living.calamity;
            auto& observed = world.raids[i];
            observed.active = raid.active;
            observed.regionX = raid.region.first;
            observed.regionY = raid.region.second;
            observed.cycle = raid.cycle;
            observed.nextInSeconds =
                raid.active ? 0 : (std::max)(0.0, raid.due - world.elapsedSeconds);
            observed.remainingSeconds =
                raid.active ? (std::max)(0.0, raid.until - world.elapsedSeconds) : 0;
            observed.healthFraction = raid.fraction;
        }
        for (unsigned i = 0; i < world.patrols.size(); ++i)
        {
            const auto& hunter = living.hunters[i];
            const auto location = PatrolPosition(i);
            auto& observed = world.patrols[i];
            observed.village = i;
            observed.level = hunter.Level();
            observed.kills = hunter.kills;
            observed.weapon = hunter.weapon;
            observed.active = location.valid;
            observed.escorting = location.escorting;
            observed.returning = location.returning;
            observed.recovering = location.recovering;
            observed.x = location.x;
            observed.y = location.y;
            observed.health = location.health;
            observed.maxHealth = hunter.MaxHealth();
        }
        const auto& ambush = legacy.convoyAmbush;
        const auto& recovery = legacy.cargoRecovery;
        auto& logistics = world.logistics;
        logistics.escortVillage = legacy.patrolContracts.Reserved();
        logistics.escortDuty = static_cast<int>(legacy.patrolContracts.escort.duty);
        logistics.repairing = legacy.roadEvents.Active();
        logistics.ambushSlot = ambush.slot;
        logistics.enemies = static_cast<unsigned>(ambush.battle.enemies.size());
        logistics.ambushRemaining = ambush.remaining;
        logistics.recoverySlot = recovery.slot;
        logistics.separated = recovery.Outstanding();
        logistics.carried = recovery.Carried();
        logistics.crewCarried = recovery.CrewCarried();
        logistics.recoveryRemaining = recovery.remaining;
        logistics.supportRequested = recovery.supportRequested;
        logistics.crewWorking = recovery.crewWorking;
    }

    void PublishMonitoring()
    {
        if (!monitoring.Due())
        {
            return;
        }
        Monitoring::Snapshot snapshot;
        CaptureMonitoringWorld(snapshot);
        if (!monitoringLabels)
        {
            BuildMonitoringLabels();
        }
        snapshot.labels = monitoringLabels;
        snapshot.playerX = WorldX();
        snapshot.resourceElapsed = legacy.regrowth.Elapsed();
        snapshot.regrowingNodes = legacy.regrowth.CoolingCount();
        snapshot.playerY = WorldY();
        snapshot.playerHealth = legacy.combat.health;
        snapshot.playerLevel = legacy.combat.level;
        snapshot.kills = legacy.combat.kills;
        snapshot.farmingLessons = legacy.combat.LearnedLessons();
        snapshot.bossAwakened = legacy.combat.bossAwakened;
        snapshot.bossDefeated = legacy.combat.bossDefeated;
        snapshot.playerMana = legacy.skills.Mana();
        snapshot.wardRemaining = legacy.skills.WardRemaining();
        snapshot.dashCooldown = legacy.skills.Remaining(PlayerSkills::Id::Dash);
        snapshot.surgeCooldown = legacy.skills.Remaining(PlayerSkills::Id::Surge);
        snapshot.evasionRemaining = legacy.skills.EvasionRemaining();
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
        for (std::size_t slot = 0; slot < legacy.economy.Shipments().size(); ++slot)
        {
            const auto& cargo = legacy.economy.Shipments()[slot];
            if (!cargo.quantity)
            {
                continue;
            }
            snapshot.shipments.push_back(
                {VillageSociety::ResidentId(VillageEconomy::CourierId(slot)),
                 VillageSociety::Id(VillageEconomy::CargoSource(slot)),
                 VillageSociety::Id(VillageEconomy::CargoDestination(slot)),
                 VillageTrade::Name(cargo.item), cargo.quantity,
                 cargo.state == VillageEconomy::CargoState::Returning, cargo.separated});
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
                home.sourceHome = snapshot.homes.size();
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
            npc.sourceId = resident.id;
            npc.sourceVillage = resident.village;
            npc.sourceHome = VillageSociety::HomeOffset(resident.village) + resident.lot;
            npc.sourceDestination = resident.destination;
            npc.sourceLocation = VillageSociety::At(resident.position.x, resident.position.y);
            npc.sourceTrait = resident.personality;
            npc.sourceState = static_cast<int>(resident.state);
            npc.sourceCourier = resident.courier;
            // Fill all ownership/count information in the same resident pass.
            // Searching the full population once per house made each capture quadratic.
            snapshot.homes[VillageSociety::HomeOffset(resident.village) + resident.lot]
                .sourceOwner = static_cast<int>(resident.id);
            auto& village = snapshot.villages[resident.village];
            ++village.residents;
            ++village.npcCount;
            npc.x = resident.position.x;
            npc.y = resident.position.y;
            npc.chunkX = static_cast<std::int64_t>(std::floor(npc.x / 16));
            npc.chunkY = static_cast<std::int64_t>(std::floor(npc.y / 16));
            npc.homeX = home.x;
            npc.homeY = home.y;
            npc.knownVillages = VillageSociety::KnownVillages(resident);
            npc.waypoint = resident.waypoint;
            npc.playerRelation = legacy.relationships.Score(resident, legacy.rpg);
            npc.talkingToPlayer = society.InPlayerDialogue(resident.id);
            snapshot.npcs.push_back(std::move(npc));
            if (resident.state == VillageSociety::State::Migrating)
            {
                ++village.departing;
                ++snapshot.villages[resident.destination].incoming;
                snapshot
                    .homes[VillageSociety::HomeOffset(resident.destination) + resident.reservedLot]
                    .sourceReservation = static_cast<int>(resident.id);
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
            if (enemy.health <= 0 ||
                (enemy.boss && !enemy.worldBoss && !legacy.combat.bossAwakened) ||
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
            mob.worldBoss = enemy.worldBoss;
            mob.state = enemy.telegraph > 0 ? "telegraph" : "active";
            snapshot.mobs.push_back(std::move(mob));
        }
        if (legacy.convoyAmbush.Active())
        {
            const auto origin = legacy.convoyAmbush.Origin();
            for (const auto& enemy : legacy.convoyAmbush.battle.enemies)
            {
                if (enemy.health <= 0)
                {
                    continue;
                }
                Monitoring::Mob mob;
                mob.id = enemy.id;
                mob.x = origin.x + enemy.x;
                mob.y = origin.y + enemy.y;
                mob.health = enemy.health;
                mob.maxHealth = enemy.maxHealth;
                mob.source = "convoy";
                mob.state = legacy.convoyAmbush.warning > 0 ? "warning"
                            : enemy.telegraph > 0           ? "telegraph"
                                                            : "active";
                snapshot.mobs.push_back(std::move(mob));
            }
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

    void CancelRest(const std::string& message = {})
    {
        if (restRemaining <= 0)
        {
            return;
        }
        restRemaining = 0;
        if (!message.empty())
        {
            Notice(message);
        }
    }

    CampRest::Place RestPlace() const
    {
        auto place = CampRest::Evaluate(Services());
        if (place.ready &&
            legacy.convoyAmbush.Contains(WorldX(), WorldY(), legacy.journey.StageTwo(), convoyMap))
        {
            place.ready = false;
            place.reason = "호송 교전 중에는 휴식할 수 없습니다. 안전한 마을로 이동하세요.";
        }
        return place;
    }

    void UpdateRest(float dt, float horizontal, float vertical)
    {
        if (restRemaining <= 0)
        {
            return;
        }
        if (horizontal != 0 || vertical != 0 || chunkX != restOrigin.cx ||
            chunkY != restOrigin.cy ||
            std::hypot(localX - restOrigin.x, localY - restOrigin.y) > .02)
        {
            CancelRest("움직여서 휴식을 중단했습니다. 회복은 완료할 때만 적용됩니다.");
            return;
        }
        const auto place = RestPlace();
        if (legacy.combat.health < restHealth || legacy.combat.kills != restKills || !place.ready)
        {
            CancelRest(place.ready ? "전투가 발생해 휴식을 중단했습니다." : place.reason);
            return;
        }
        if (dt <= 0)
        {
            return;
        }
        restRemaining = (std::max)(0.f, restRemaining - (std::min)(dt, .05f));
        if (restRemaining <= 0)
        {
            const bool healed = legacy.combat.Heal(legacy.combat.MaxHealth()) > 0;
            if (healed && legacy.convoyAmbush.Active())
            {
                legacy.convoyAmbush.SyncPlayer(legacy.combat, legacy.skills);
            }
            const std::string message =
                healed ? "휴식을 마쳤습니다. 체력을 회복했습니다. · 4 영약 · 5 휴식"
                       : "휴식을 마쳤습니다. 이미 체력이 충분합니다.";
            Notice(message);
            if (healed)
            {
                monitoring.Record("camp_rest_completed", message, VillageId(chunkX, chunkY),
                                  "player");
                Save();
            }
        }
    }

    bool ConsumeTonic(std::string& message)
    {
        if (!legacy.CanSave())
        {
            message = "저장할 수 없는 상태에서는 영약을 사용할 수 없습니다.";
            return false;
        }
        if (legacy.combat.PlayerDead())
        {
            message = "쓰러진 동안에는 영약을 사용할 수 없습니다.";
            return false;
        }
        if (legacy.combat.health >= legacy.combat.MaxHealth())
        {
            message = "체력이 가득 차 영약을 보존했습니다.";
            return false;
        }
        if (!legacy.rpg.Tonics())
        {
            message = "회복 영약이 없습니다. C 제작 · B 교역소에서 준비하세요.";
            return false;
        }
        if (!legacy.combat.UseTonic(legacy.rpg))
        {
            message = "지금은 영약을 사용할 수 없습니다.";
            return false;
        }
        // The next road update must start with the same healed player and learned lesson.
        if (legacy.convoyAmbush.Active())
        {
            legacy.convoyAmbush.SyncPlayer(legacy.combat, legacy.skills);
        }
        tonicFeedback = 1.5f;
        message = "회복 영약 사용 · 남은 " + std::to_string(legacy.rpg.Tonics()) + "개";
        return true;
    }

    void RespawnAtPlaza()
    {
        expeditionReport.Finish(Services(), ExpeditionReport::Reason::Defeat);
        CancelRest();
        tonicFeedback = 0;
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

    static ResourceRegrowth::Kind ResourceKind(Kind kind)
    {
        return kind == Flowers ? ResourceRegrowth::Kind::Herb : ResourceRegrowth::Kind::Essence;
    }

    Tile ResolveHarvestedTile(const Key& key, int index, Tile tile) const
    {
        if ((tile.kind == Crystal || tile.kind == Flowers) &&
            legacy.harvested.count(LegacyState::Harvest(key.first, key.second, index)) &&
            !legacy.regrowth.Ready(LegacyState::Harvest(key.first, key.second, index),
                                   ResourceKind(tile.kind)))
        {
            tile.growing = tile.kind;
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

                if (k == Ground || k == Crystal || k == Flowers)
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
            if (detailedAtmosphere && !legacy.journey.StageTwo() && !tile.road && !tile.plaza &&
                !tile.market && !tile.bossClearing && tile.kind == Ground)
            {
                const auto wx = chunkX * 16 + static_cast<std::int64_t>(pose.x) + i % 16;
                const auto wy = chunkY * 16 + static_cast<std::int64_t>(pose.y) + i / 16;
                const auto hash = Mix(static_cast<std::uint64_t>(wx) * 0x9e3779b97f4a7c15ULL ^
                                      static_cast<std::uint64_t>(wy) * 0xbf58476d1ce4e5b9ULL);
                WorldScenery::Ground(r, p, scale, hash, frameEnvironment, sceneryBudget);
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
            if (detailedAtmosphere)
            {
                const float tall = o.kind == Tree                      ? 85.f
                                   : o.kind == House || o.kind == Shop ? 70.f
                                                                       : 42.f;
                WorldScenery::Shadow(r, p, s, tall, frameEnvironment);
            }
            else
            {
                r.Ellipse(x + 4 * s, y + 3 * s, shadow * s, 8 * s, Color(.025f, .04f, .05f, .38f));
            }
        }

        if (actor.model && o.kind == Tree)
        {
            const auto seed = Mix(
                static_cast<std::uint64_t>(chunkX * 16 + static_cast<std::int64_t>(transform.x)) ^
                static_cast<std::uint64_t>(chunkY * 16 + static_cast<std::int64_t>(transform.y)) *
                    0x9e3779b97f4a7c15ULL);
            actor.model->autoLocomotion = false;
            actor.model->heading =
                static_cast<float>(seed % 628) * .01f +
                (detailedAtmosphere
                     ? static_cast<float>(std::sin(
                           std::fmod(frameEnvironment.elapsed, 2048.0) * 1.7 + seed % 317)) *
                           .012f
                     : 0);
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
                const auto& enemy = o.roadEnemy ? legacy.convoyAmbush.battle.enemies[o.enemy]
                                                : legacy.combat.enemies[o.enemy];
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
            const auto& enemy = o.roadEnemy ? legacy.convoyAmbush.battle.enemies[o.enemy]
                                            : legacy.combat.enemies[o.enemy];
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
        else if (o.player || o.resident >= 0 || o.hunter >= 0)
        {
            const bool citizen = o.resident >= 0;
            int mood = citizen         ? legacy.society.residents[o.resident].personality
                       : o.hunter >= 0 ? o.hunter % 3
                                       : legacy.mood;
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
            const auto windSeed = Mix(
                static_cast<std::uint64_t>(chunkX * 16 + static_cast<std::int64_t>(transform.x)) ^
                static_cast<std::uint64_t>(chunkY * 16 + static_cast<std::int64_t>(transform.y)) *
                    0x9e3779b97f4a7c15ULL);
            const float sway =
                detailedAtmosphere
                    ? static_cast<float>(std::sin(
                          std::fmod(frameEnvironment.elapsed, 2048.0) * 1.7 + windSeed % 317)) *
                          1.8f * s
                    : 0;

            for (int k = 0; k < 3; ++k)
            {
                float base = y - (15 + k * 19) * s, half = (28 - k * 6) * s;
                r.Triangle({x + sway, base - 43 * s}, {x - half, base}, {x + half, base},
                           Color(.12f + k * .016f, .24f + k * .02f, .22f + k * .02f));
                r.Triangle({x + sway, base - 43 * s}, {x, base}, {x + half, base},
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

    bool NearAlchemyBench() const
    {
        return Services().NearAlchemyBench();
    }

    int ShopVillage() const
    {
        return Services().ShopVillage();
    }

    bool NearQuestStation() const
    {
        return Services().NearQuestStation();
    }

    bool NearQuestContact() const
    {
        return Services().NearQuestContact();
    }

    int RegionalQuestVillage() const
    {
        return Services().RegionalQuestVillage();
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
        context.combat = &legacy.combat;
        context.trackedBoss = trackedBossRegion == legacy.journey.ActiveRegion() ? trackedBoss : -1;
        if (rpgMenu.Current() == RpgMenu::Page::Dialogue)
        {
            context.atmosphereAdvice = WorldAtmosphere::Advice(Atmosphere());
        }
        context.regions = &legacy.journey.Memories();
        context.activeRegion = legacy.journey.ActiveRegion();
        context.campSafe = CampSafe();
        context.supplyGoal = supplyGoal;
        context.patrolContracts = &legacy.patrolContracts;
        context.roadEvents = &legacy.roadEvents;
        context.convoyAmbush = &legacy.convoyAmbush;
        context.cargoRecovery = &legacy.cargoRecovery;
        context.roadElapsed = legacy.regrowth.Elapsed();
        context.livingWorld = &legacy.livingWorld;
        context.patrolLocation = PatrolPosition(rpgMenu.SelectedPatrol());
        context.nearPatrol = context.patrolLocation.valid && !legacy.combat.PlayerDead() &&
                             std::hypot(context.patrolLocation.x - WorldX(),
                                        context.patrolLocation.y - WorldY()) < 2.4;
        context.patrolSafe = legacy.CanSave() && !legacy.combat.PlayerDead() &&
                             CampTravel::Clear(legacy.combat, CombatX(), CombatY(), 8);
        context.trackedResident = trackedResident;
        if (rpgMenu.Current() == RpgMenu::Page::Exploration)
        {
            context.worldX = WorldX();
            context.worldY = WorldY();
            context.stageTwo = legacy.journey.StageTwo();
            if (!rpgMenu.AtlasOpen())
            {
                const auto index = rpgMenu.SelectedRegion(context.regions->Count());
                context.regionDestination = RegionDirection(index);
                context.campTravel = CampTravel::Evaluate(Services(), index, false);
                context.villageTravel = CampTravel::Evaluate(Services(), index, true);
                const auto* record = context.regions->At(index);
                if (record)
                {
                    context.campSupply = CampSupply::Current(Services(), record->region);
                }
            }
        }
        context.relations = &legacy.relationships;
        context.skills = &legacy.skills;
        context.resourceStatus =
            "약초는 3분, 정수는 6분 뒤 다시 자랍니다. 개별 재생 중 " +
            std::to_string(legacy.regrowth.CoolingCount()) +
            "곳. 전에 채집한 곳도 첫 재생 주기를 기다린 뒤 다시 찾을 수 있습니다.";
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
        return Services().RegionTarget(index);
    }

    std::string RegionDirection(std::size_t index) const
    {
        return Services().RegionDirection(index);
    }

    QuestDestination RuinsQuestTarget(const std::string& id) const
    {
        return Services().RuinsQuestTarget(id);
    }

    QuestDestination QuestTarget(const std::string& id) const
    {
        return Services().QuestTarget(id);
    }

    std::string QuestDirection(const std::string& id) const
    {
        return Services().QuestDirection(id);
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
        unsigned bosses;
        RegionMemories::Key region;
    };

    CombatObservation ObserveCombat() const
    {
        const auto& combat = legacy.combat;
        return {combat.level,
                combat.weaponRank,
                combat.kills,
                combat.bossDefeated,
                combat.bossAwakened,
                combat.LearnedLessons(),
                BossJournal::DefeatedMask(combat),
                legacy.journey.ActiveRegion()};
    }

    void UpdateBossGuide()
    {
        if (victoryRegion != legacy.journey.ActiveRegion())
        {
            victoryRemaining = 0;
        }
        if (trackedBossRegion != legacy.journey.ActiveRegion())
        {
            trackedBoss = -1;
        }
        if (trackedBoss >= 0 && !BossJournal::Goal(legacy.combat, trackedBoss).valid)
        {
            trackedBoss = BossJournal::Next(legacy.combat);
        }
    }

    void RecordCombatChanges(const CombatObservation& before)
    {
        CaptureWorld();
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
        const unsigned victories = before.region == legacy.journey.ActiveRegion()
                                       ? BossJournal::DefeatedMask(combat) & ~before.bosses
                                       : 0;
        for (int i = 0; i < LevelOneMap::BossArenaCount; ++i)
        {
            if (!(victories & (1u << i)))
            {
                continue;
            }
            victoryBoss = i;
            victoryCount = static_cast<unsigned>(combat.BossesDefeated());
            victoryRemaining = 3.5f;
            victoryRegion = legacy.journey.ActiveRegion();
            monitoring.Record("boss_victory", BossJournal::Name(combat.StageTwo(), i), "",
                              RegionMemories::Id(victoryRegion) + "/boss/" + std::to_string(i));
            if (trackedBoss < 0 || trackedBossRegion != victoryRegion)
            {
                trackedBoss = BossJournal::Next(combat);
                trackedBossRegion = victoryRegion;
            }
        }
        UpdateBossGuide();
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
                   : legacy.journey.Away()
                       ? "원정 토벌 완료! 전리품을 회수하고 신호대와 O 기록을 확인하세요."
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
        if (appearance.kind == Tree)
        {
            std::uint64_t seed = 2166136261u;
            for (const unsigned char byte : name)
            {
                seed = (seed ^ byte) * 16777619u;
            }
            actor.transform.scale = .9 + (seed % 24) * .01;
        }
        if (modelAssets && modelAssets->Ready())
        {
            const bool character =
                appearance.player || appearance.resident >= 0 || appearance.hunter >= 0;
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
                    const auto& enemy = appearance.roadEnemy
                                            ? legacy.convoyAmbush.battle.enemies[appearance.enemy]
                                            : legacy.combat.enemies[appearance.enemy];
                    role = (appearance.roadEnemy || legacy.journey.StageTwo())
                               ? (enemy.boss ? "stage2_boss" : "stage2_mob")
                               : (enemy.boss ? "boss" : "mob");
                    variant = enemy.worldBoss ? static_cast<unsigned>(enemy.worldBoss)
                              : enemy.boss    ? static_cast<unsigned>(enemy.bossArena)
                                              : enemy.id;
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
        if (actor.model && appearance.enemy >= 0 &&
            (legacy.journey.StageTwo() || appearance.roadEnemy))
        {
            const auto& enemy = appearance.roadEnemy
                                    ? legacy.convoyAmbush.battle.enemies[appearance.enemy]
                                    : legacy.combat.enemies[appearance.enemy];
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
                if (enemy.boss)
                {
                    using Pattern = BossTactics::Pattern;
                    model.actionClip =
                        role == 1   ? (enemy.pattern == Pattern::Ring ? "Cast_Area" : "Cast_Bolt")
                        : role == 0 ? (enemy.pattern == Pattern::Sweep ? "Attack_Overhead"
                                                                       : "Attack_Thrust")
                        : (enemy.pattern == Pattern::Volley || enemy.pattern == Pattern::Ring)
                            ? "Command"
                        : enemy.pattern == Pattern::Charge ? "Attack_Thrust"
                                                           : "Attack_Cleave";
                }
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
                    role == 2 && LevelOneCombat::Guarding(enemy) ? "Guard_Hit" : "Hit_Front";
                model.actionTime = (.4 - enemy.visualHit) / .4 *
                                   modelAssets->Cue(model.meshId, model.actionClip).duration;
            }
            else if (role == 2 && LevelOneCombat::Guarding(enemy))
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
        return WorldHud::BossArenaColor(legacy, index);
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

    void PlaceCargoRecovery()
    {
        const auto& recovery = legacy.cargoRecovery;
        if (!recovery.Active() || legacy.journey.StageTwo())
        {
            return;
        }
        const auto glyph = recovery.item == 0   ? GameUi::Glyph::Herb
                           : recovery.item == 1 ? GameUi::Glyph::Crystal
                                                : GameUi::Glyph::Flask;
        for (unsigned i = 0; i < recovery.count; ++i)
        {
            if (recovery.picked & (1u << i))
            {
                continue;
            }
            const auto point = recovery.Point(i);
            const double x = point.x - static_cast<double>(chunkX) * 16,
                         y = point.y - static_cast<double>(chunkY) * 16;
            if (!OnScreen(x, y, 150))
            {
                continue;
            }
            const std::string id = "cargo-recovery/pile/" + std::to_string(i);
            PlaceRing(id + "/ring", "effects", x, y, .65f, GameUi::Gold(), true);
            auto& actor = Place(id, "effects", x, y, ActorLayer::Object);
            actor.onDraw = [this, glyph](Renderer& r, const Actor& object)
            {
                const auto& pose = object.WorldTransform();
                const auto p = Project(pose.x, pose.y);
                const float s = zoom;
                r.Quad({p.x - 13 * s, p.y - 11 * s}, {p.x, p.y - 4 * s}, {p.x, p.y - 21 * s},
                       {p.x - 13 * s, p.y - 28 * s}, Color(.46f, .31f, .17f));
                r.Quad({p.x, p.y - 4 * s}, {p.x + 13 * s, p.y - 11 * s},
                       {p.x + 13 * s, p.y - 28 * s}, {p.x, p.y - 21 * s}, Color(.32f, .23f, .14f));
                r.Line({p.x - 10 * s, p.y - 17 * s}, {p.x, p.y - 11 * s}, 3 * s, GameUi::Gold());
                r.WorldOverlay(
                    [p, s, glyph](Renderer& overlay)
                    {
                        GameUi::Icon(overlay, glyph, p.x, p.y - 42 * s, 10 * s, GameUi::Gold());
                        GameUi::Text(overlay, p.x - 52 * s, p.y - 61 * s, "E 화물 1개 회수",
                                     GameUi::Gold(), 160 * s, .8f);
                    });
            };
        }
        if (recovery.crewWorking && recovery.CrewCarried())
        {
            const double x = recovery.crewX - static_cast<double>(chunkX) * 16,
                         y = recovery.crewY - static_cast<double>(chunkY) * 16;
            if (OnScreen(x, y, 150))
            {
                const auto carried = recovery.CrewCarried();
                auto& actor =
                    Place("cargo-recovery/crew-load", "effects", x, y, ActorLayer::Projectile);
                actor.onDraw = [this, carried, glyph](Renderer& r, const Actor& object)
                {
                    const auto& pose = object.WorldTransform();
                    const auto p = Project(pose.x, pose.y);
                    const float s = zoom;
                    r.WorldOverlay(
                        [p, s, carried, glyph](Renderer& overlay)
                        {
                            GameUi::Icon(overlay, glyph, p.x + 24 * s, p.y - 25 * s, 8 * s,
                                         GameUi::Sage());
                            GameUi::Text(overlay, p.x + 32 * s, p.y - 22 * s,
                                         "수습 " + std::to_string(carried), GameUi::Sage(), 100 * s,
                                         .75f);
                        });
                };
            }
        }
        if (recovery.Carried())
        {
            const auto carried = recovery.Carried();
            auto& actor =
                Place("cargo-recovery/carried", "effects", localX, localY, ActorLayer::Projectile);
            actor.onDraw = [this, carried, glyph](Renderer& r, const Actor& object)
            {
                const auto& pose = object.WorldTransform();
                const auto p = Project(pose.x, pose.y);
                const float s = zoom;
                r.WorldOverlay(
                    [p, s, carried, glyph](Renderer& overlay)
                    {
                        GameUi::Icon(overlay, glyph, p.x + 24 * s, p.y - 25 * s, 8 * s,
                                     GameUi::Gold());
                        GameUi::Text(overlay, p.x + 32 * s, p.y - 22 * s,
                                     "운반 " + std::to_string(carried), GameUi::Gold(), 100 * s,
                                     .75f);
                    });
            };
            const auto* carrier =
                legacy.society.FindResident(VillageEconomy::CourierId(recovery.slot));
            if (carrier)
            {
                const double x = carrier->position.x - static_cast<double>(chunkX) * 16,
                             y = carrier->position.y - static_cast<double>(chunkY) * 16;
                if (OnScreen(x, y, 150))
                {
                    PlaceRing("cargo-recovery/handoff", "effects", x, y, .8f, GameUi::Sage(), true);
                    auto& mark = Place("cargo-recovery/handoff-label", "effects", x, y,
                                       ActorLayer::Projectile);
                    mark.onDraw = [this](Renderer& r, const Actor& object)
                    {
                        const auto& pose = object.WorldTransform();
                        const auto p = Project(pose.x, pose.y);
                        r.WorldOverlay(
                            [p](Renderer& overlay)
                            {
                                GameUi::Text(overlay, p.x - 55, p.y - 98, "E 회수 화물 인계",
                                             GameUi::Sage(), 190, .8f);
                            });
                    };
                }
            }
        }
    }

    void PlaceConvoyAmbush()
    {
        const auto& ambush = legacy.convoyAmbush;
        if (legacy.journey.StageTwo())
        {
            return;
        }
        for (unsigned road = 0; road < ambush.routes.size(); ++road)
        {
            const auto memory = ambush.routes[road];
            if (!memory.outcome)
            {
                continue;
            }
            const auto site = ConvoyRoadEvents::Site(static_cast<int>(road * 2));
            const double x = site.x - static_cast<double>(chunkX) * 16,
                         y = VillageSociety::StreetY - .7 - static_cast<double>(chunkY) * 16;
            if (!OnScreen(x, y, 120))
            {
                continue;
            }
            auto& flag = Place("convoy/defense/" + std::to_string(road), "effects", x, y,
                               ActorLayer::Object);
            flag.onDraw = [this, memory](Renderer& r, const Actor& actor)
            {
                const auto& pose = actor.WorldTransform();
                const auto p = Project(pose.x, pose.y);
                const auto tint = memory.outcome == 2 ? GameUi::Gold() : GameUi::Sage();
                r.Line(p, {p.x, p.y - 38 * zoom}, 3 * zoom, Color(.38f, .27f, .17f));
                r.Triangle({p.x, p.y - 38 * zoom}, {p.x + 22 * zoom, p.y - 32 * zoom},
                           {p.x, p.y - 23 * zoom}, tint);
                if (std::hypot(pose.x - localX, pose.y - localY) < 8)
                {
                    GameUi::Text(r, p.x - 65 * zoom, p.y - 55 * zoom,
                                 "이 길에서 함께 방어 " + std::to_string(memory.defended) + "회",
                                 tint, 210 * zoom, .8f);
                }
            };
        }
        if (!ambush.Active())
        {
            return;
        }
        const auto origin = ambush.Origin();
        const double ox = origin.x - static_cast<double>(chunkX) * 16,
                     oy = origin.y - static_cast<double>(chunkY) * 16;
        for (std::size_t i = 0; i < ambush.battle.enemies.size(); ++i)
        {
            const auto& enemy = ambush.battle.enemies[i];
            const double x = enemy.x + ox, y = enemy.y + oy;
            if (!OnScreen(x, y, 160))
            {
                continue;
            }
            const std::string id = "convoy/ambusher/" + std::to_string(enemy.id);
            PlaceSprite(id, "residents", x, y, {Ground, false, static_cast<int>(i), -1, -1, true});
            if (ambush.warning > 0 || enemy.telegraph > 0)
            {
                PlaceRing(id + "/intent", "effects", enemy.aimX + ox, enemy.aimY + oy, .85f,
                          GameUi::Danger(), true);
                auto& aim = Place(id + "/aim", "effects", x, y, ActorLayer::Decal);
                aim.onDraw = [this, enemy](Renderer& r, const Actor& object)
                {
                    const auto& pose = object.WorldTransform();
                    r.Line(Project(pose.x, pose.y),
                           Project(pose.x + enemy.aimX - enemy.x, pose.y + enemy.aimY - enemy.y),
                           2 * zoom, GameUi::Danger());
                };
            }
        }
        for (std::size_t i = 0; i < ambush.battle.projectiles.size(); ++i)
        {
            const auto shot = ambush.battle.projectiles[i];
            auto& actor = Place("convoy/shot/" + std::to_string(i), "effects", shot.x + ox,
                                shot.y + oy, ActorLayer::Projectile);
            actor.onDraw = [this, shot](Renderer& r, const Actor& object)
            {
                DrawProjectile(r, object, shot);
            };
        }
        for (const auto& hit : ambush.battle.Hits())
        {
            auto& actor = Place("convoy/hit/" + std::to_string(hit.id), "effects", hit.x + ox,
                                hit.y + oy, ActorLayer::Projectile);
            actor.onDraw = [this, hit](Renderer& r, const Actor& object)
            {
                const auto& pose = object.WorldTransform();
                const auto p = Project(pose.x, pose.y);
                const float age = .75f - hit.remaining;
                r.WorldOverlay(
                    [p, hit, age](Renderer& overlay)
                    {
                        GameUi::Text(overlay, p.x - 10, p.y - 42 - age * 35,
                                     std::to_string(static_cast<int>(std::ceil(hit.damage))),
                                     hit.player ? GameUi::Danger() : GameUi::Gold(), 80, 1);
                    });
            };
        }
    }

    void PlaceRoadEvents()
    {
        if (legacy.journey.StageTwo())
        {
            return;
        }
        for (unsigned road = 0; road < legacy.roadEvents.roads.size(); ++road)
        {
            const auto view = legacy.roadEvents.RoadView(road);
            const double x = view.x - static_cast<double>(chunkX) * 16,
                         y = view.y - static_cast<double>(chunkY) * 16;
            if (!view.active || !OnScreen(x, y, 160))
            {
                continue;
            }
            const std::string id = "convoy/road/" + std::to_string(road);
            const auto tint = view.repaired ? GameUi::Sage() : GameUi::Gold();
            if (view.repaired)
            {
                PlaceSprite(id + "/lantern", "effects", x, y + 1.2, {Lantern, false});
            }
            for (unsigned point = 0; point < 2; ++point)
            {
                const double wx = x + (point == 0 ? -2.1 : 2.1);
                const bool done = (view.cleared & (1u << point)) != 0;
                if (!view.repaired)
                {
                    PlaceRing(id + "/work/" + std::to_string(point), "effects", wx, y, .65f,
                              done ? GameUi::Sage() : GameUi::Gold(), !done);
                }
            }
            auto& actor = Place(id, "effects", x, y, ActorLayer::Object);
            actor.onDraw = [this, view, tint](Renderer& r, const Actor& object)
            {
                const auto& pose = object.WorldTransform();
                const auto p = Project(pose.x, pose.y);
                const float s = zoom;
                if (!view.repaired)
                {
                    for (unsigned i = 0; i < 2; ++i)
                    {
                        const auto work = Project(pose.x + (i == 0 ? -2.1 : 2.1), pose.y);
                        const bool cleared = (view.cleared & (1u << i)) != 0;
                        if (cleared)
                        {
                            GameUi::Icon(r, GameUi::Glyph::Check, work.x, work.y - 12 * s, 9 * s,
                                         GameUi::Sage());
                        }
                        else if (view.kind == 1)
                        {
                            r.Line({work.x - 17 * s, work.y - 6 * s},
                                   {work.x + 18 * s, work.y - 14 * s}, 12 * s,
                                   Color(.29f, .19f, .12f));
                            r.Line({work.x - 12 * s, work.y - 9 * s},
                                   {work.x + 15 * s, work.y - 16 * s}, 3 * s,
                                   Color(.59f, .39f, .22f));
                            r.Line({work.x + 2 * s, work.y - 12 * s},
                                   {work.x - 2 * s, work.y - 25 * s}, 4 * s,
                                   Color(.35f, .24f, .15f));
                        }
                        else
                        {
                            r.Ellipse(work.x - 8 * s, work.y - 6 * s, 12 * s, 8 * s,
                                      Color(.31f, .35f, .37f));
                            r.Ellipse(work.x + 8 * s, work.y - 10 * s, 13 * s, 11 * s,
                                      Color(.48f, .51f, .50f));
                            r.Line({work.x + 3 * s, work.y - 19 * s},
                                   {work.x + 12 * s, work.y - 14 * s}, 2 * s,
                                   Color(.68f, .69f, .63f));
                        }
                        if (!cleared && std::hypot(pose.x + (i == 0 ? -2.1 : 2.1) - localX,
                                                   pose.y - localY) < 3)
                        {
                            GameUi::Text(r, work.x - 42 * s, work.y - 38 * s, "E 길 정비", tint,
                                         120 * s, .8f);
                        }
                    }
                }
                if (std::hypot(pose.x - localX, pose.y - localY) < 10)
                {
                    GameUi::Text(r, p.x - 85 * s, p.y - 62 * s,
                                 view.repaired ? "정비한 물자길 · 표식이 남아 있다"
                                               : "보급 운송 대기 · 두 지점 정비",
                                 tint, 240 * s, .8f);
                }
            };
        }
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

    void PlaceRegrowingResource(const std::string& name, const std::string& parent, int x, int y,
                                const LegacyState::Harvest& key, Kind kind)
    {
        Actor& sprout = Place(name, parent, x, y, ActorLayer::Decal);
        sprout.inView = [this](const Actor& actor)
        {
            const auto& pose = actor.WorldTransform();
            return OnScreen(pose.x, pose.y, 80);
        };
        const auto type = ResourceKind(kind);
        sprout.onDraw = [this, key, type](Renderer& r, const Actor& actor)
        {
            const auto& pose = actor.WorldTransform();
            const auto p = Project(pose.x, pose.y);
            const Color tint =
                type == ResourceRegrowth::Kind::Herb ? GameUi::Sage() : GameUi::Violet();
            r.Ellipse(p.x, p.y, 5 * zoom, 2 * zoom, Color(tint.r, tint.g, tint.b, .45f));
            if (std::hypot(pose.x - localX, pose.y - localY) <= 2.4)
            {
                GameUi::Icon(r,
                             type == ResourceRegrowth::Kind::Herb ? GameUi::Glyph::Herb
                                                                  : GameUi::Glyph::Crystal,
                             p.x, p.y - 12 * zoom, 6 * zoom, tint);
                const int remaining =
                    static_cast<int>(std::ceil(legacy.regrowth.Remaining(key, type)));
                GameUi::Text(r, p.x - 40, p.y - 27 * zoom,
                             "재생 " + std::to_string(remaining) + "초", tint, 110, .8f);
            }
        };
    }

    void RefreshResourceVisuals()
    {
        // Gameplay deadlines advance immediately; only presentation work is spread over frames.
        std::size_t refreshed = 0;
        while (!dirtyResourceTiles.empty() && refreshed < 64)
        {
            const auto key = *dirtyResourceTiles.begin();
            dirtyResourceTiles.erase(dirtyResourceTiles.begin());
            const Key chunk{std::get<0>(key), std::get<1>(key)};
            const auto found = chunks.find(chunk);
            if (found == chunks.end())
            {
                continue;
            }
            const std::string parent =
                "chunk/" + std::to_string(chunk.first) + "/" + std::to_string(chunk.second);
            if (!scene.Find(parent))
            {
                continue;
            }
            const int index = std::get<2>(key);
            if (index < 0 || index >= 256)
            {
                continue;
            }
            const std::string base = parent + "/tile/" + std::to_string(index);
            scene.Remove(base + "/prop");
            scene.Remove(base + "/sprout");
            const auto tile = ResolveHarvestedTile(chunk, index, found->second[index]);
            if (tile.growing != Ground)
            {
                PlaceRegrowingResource(base + "/sprout", parent, index % 16, index / 16, key,
                                       tile.growing);
                scene.RetainSubtree(base + "/sprout");
            }
            if (tile.kind != Ground)
            {
                PlaceSprite(base + "/prop", parent, index % 16, index / 16, {tile.kind, false});
                scene.Find(base + "/prop")->inView = [this](const Actor& actor)
                {
                    const auto& pose = actor.WorldTransform();
                    return OnScreen(pose.x, pose.y, 400 * static_cast<float>(std::abs(pose.scale)));
                };
                scene.RetainSubtree(base + "/prop");
            }
            ++refreshed;
        }
    }

    void RefreshSupplyGuide()
    {
        auto view = SupplyGuide::Evaluate(Services(), supplyGoal);
        if (!view.Gathering())
        {
            supplyNode = {};
            supplyScanStarted = false;
            supplyView = std::move(view);
            return;
        }
        const Kind wanted = view.step == SupplyGuide::Step::Herb ? Flowers : Crystal;
        if (wanted != supplySearchKind)
        {
            supplySearchKind = wanted;
            supplyNode = {};
            supplyScanStarted = false;
        }
        const auto readNode = [this, wanted](const Key& key, int index, const Tile& tile)
        {
            SupplyGuide::Node node;
            if (tile.kind != wanted)
            {
                return node;
            }
            const LegacyState::Harvest harvested{key.first, key.second, index};
            const bool collected = legacy.harvested.count(harvested) != 0;
            if (!collected && legacy.harvested.size() >= 1000000)
            {
                return node;
            }
            node.remaining =
                collected ? legacy.regrowth.Remaining(harvested, ResourceKind(wanted)) : 0;
            node.ready = node.remaining <= 0;
            if (node.ready && !legacy.regrowth.CanSchedule(harvested, ResourceKind(wanted)))
            {
                return node;
            }
            node.valid = true;
            node.cx = key.first;
            node.cy = key.second;
            node.index = index;
            node.x = static_cast<double>(key.first) * 16 + index % 16;
            node.y = static_cast<double>(key.second) * 16 + index / 16;
            const double dx = static_cast<double>(key.first - chunkX) * 16 + index % 16 - localX;
            const double dy = static_cast<double>(key.second - chunkY) * 16 + index / 16 - localY;
            node.distance = dx * dx + dy * dy;
            return node;
        };
        if (supplyNode.valid)
        {
            const Key key{supplyNode.cx, supplyNode.cy};
            const auto found = chunks.find(key);
            supplyNode = found == chunks.end()
                             ? SupplyGuide::Node{}
                             : readNode(key, supplyNode.index, found->second[supplyNode.index]);
        }
        // One already-loaded chunk per draw: at most 256 tiles, with no terrain generation.
        auto found = supplyScanStarted ? chunks.upper_bound(supplyScanCursor) : chunks.begin();
        if (found == chunks.end())
        {
            found = chunks.begin();
        }
        if (found != chunks.end())
        {
            supplyScanCursor = found->first;
            supplyScanStarted = true;
            for (int index = 0; index < 256; ++index)
            {
                SupplyGuide::Consider(supplyNode,
                                      readNode(found->first, index, found->second[index]));
            }
        }
        SupplyGuide::AttachResource(view, supplyNode, Services());
        supplyView = std::move(view);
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
                if (tile.growing != Ground)
                {
                    PlaceRegrowingResource(chunkName + "/tile/" + std::to_string(i) + "/sprout",
                                           chunkName, x, y, {key.first, key.second, i},
                                           tile.growing);
                }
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

        RefreshResourceVisuals();
        RefreshSupplyGuide();
        npcView = NpcGuide::Evaluate(Services(), trackedResident);
        patrolView =
            legacy.patrolContracts.MakeGuide(legacy.livingWorld, legacy.journey.ActiveRegion(),
                                             legacy.journey.StageTwo(), WorldX(), WorldY());
        if (legacy.roadEvents.Active())
        {
            patrolView = legacy.roadEvents.MakeGuide(WorldX(), WorldY(), legacy.journey.StageTwo());
        }
        if (legacy.cargoRecovery.Active())
        {
            patrolView = legacy.cargoRecovery.MakeGuide(WorldX(), WorldY(),
                                                        legacy.journey.StageTwo(), legacy.society);
        }
        if (legacy.convoyAmbush.Active())
        {
            patrolView =
                legacy.convoyAmbush.MakeGuide(WorldX(), WorldY(), legacy.journey.StageTwo());
        }
        PlaceRoadEvents();
        PlaceConvoyAmbush();
        PlaceCargoRecovery();
        if (patrolView.active)
        {
            const double x = patrolView.x - static_cast<double>(chunkX) * 16;
            const double y = patrolView.y - static_cast<double>(chunkY) * 16;
            if (OnScreen(x, y, 80))
            {
                PlaceRing("patrol/goal", "effects", x, y, .75f, GameUi::Sage(), true);
            }
        }
        if (npcView.target)
        {
            const double x = npcView.x - static_cast<double>(chunkX) * 16;
            const double y = npcView.y - static_cast<double>(chunkY) * 16;
            if (OnScreen(x, y, 80))
            {
                PlaceRing("npc/goal", "effects", x, y, .7f, GameUi::Sage(), true);
            }
        }
        if (supplyView.target && !npcView.active)
        {
            const double x = supplyView.x - static_cast<double>(chunkX) * 16;
            const double y = supplyView.y - static_cast<double>(chunkY) * 16;
            if (OnScreen(x, y, 80))
            {
                const bool ready = !supplyView.Gathering() || supplyNode.ready;
                PlaceRing("supply/goal", "effects", x, y, .65f,
                          ready ? GameUi::Gold() : GameUi::Muted(), ready);
            }
        }
        PlaceSprite("player", "characters", localX, localY, {Ground, true});
        for (unsigned i = 0; i < 7; ++i)
        {
            const auto patrol = PatrolPosition(static_cast<int>(i));
            if (!patrol.valid || patrol.health <= 0)

            {
                continue;
            }
            const double x = patrol.x - static_cast<double>(chunkX) * 16,
                         y = patrol.y - static_cast<double>(chunkY) * 16;
            if (!OnScreen(x, y, 160))
            {
                continue;
            }
            const std::string name = "world/patrol/" + std::to_string(patrol.village);
            PlaceSprite(name, "residents", x, y,
                        {Ground, false, -1, -1, static_cast<int>(patrol.village)});
            if (auto* actor = scene.Find(name))
            {
                if (actor->model)
                {
                    actor->model->combatant = true;
                    actor->model->actionClip = patrol.cooldown > .65f ? "Attack_Slash" : "";
                    actor->model->actionLoop = false;
                    actor->model->actionTime = (std::max)(0.f, 1.2f - patrol.cooldown);
                }
            }
            const auto hunter = legacy.livingWorld.hunters[patrol.village];
            auto& badge = Place(name + "/badge", "residents", x, y, ActorLayer::Object);
            badge.onDraw = [this, patrol, hunter](Renderer& r, const Actor& object)
            {
                const auto& pose = object.WorldTransform();
                const auto p = Project(pose.x, pose.y);
                const float scale = zoom;
                r.WorldOverlay(
                    [p, scale, patrol, hunter](Renderer& overlay)
                    {
                        const auto color = patrol.returning ? GameUi::Gold() : GameUi::Sage();
                        GameUi::Text(overlay, p.x - 50 * scale, p.y - 89 * scale,
                                     std::string(PatrolContracts::Name(patrol.village)) +
                                         " · T 대화",
                                     color, 160 * scale, .75f);
                        GameUi::Bar(overlay, p.x - 22 * scale, p.y - 62 * scale, 44 * scale,
                                    3 * scale, patrol.health / hunter.MaxHealth(), color);
                        GameUi::Text(overlay, p.x - 50 * scale, p.y - 72 * scale,
                                     std::string(patrol.recovering  ? "수습 "
                                                 : patrol.returning ? "복귀 "
                                                 : patrol.escorting ? "호위 "
                                                                    : "순찰 ") +
                                         "Lv." + std::to_string(hunter.Level()) + " / 무기 +" +
                                         std::to_string(hunter.weapon),
                                     color, 130 * scale, .7f);
                        const float swing =
                            patrol.cooldown > .65f
                                ? static_cast<float>(
                                      std::sin((1.2f - patrol.cooldown) / .55f * 3.141592654))
                                : 0;
                        overlay.Line(
                            {p.x + 17 * scale, p.y - 16 * scale},
                            {p.x + (23 + swing * 18) * scale, p.y - (49 - swing * 30) * scale},
                            (hunter.weapon > 0 ? 3.f : 2.f) * scale,
                            hunter.weapon > 0 ? GameUi::Gold() : GameUi::Paper());
                        overlay.Line({p.x + 12 * scale, p.y - 24 * scale},
                                     {p.x + 24 * scale, p.y - 22 * scale}, 2 * scale, color);
                    });
            };
        }
        nearbyResident.valid = false;
        const VillageSociety::Resident* nearby = nullptr;
        double nearbyDistance = 2.4 * 2.4;
        bool nearbyTracked = false;
        const bool showNearby = HudInteractive() && !legacy.journey.StageTwo();
        const double talkWorldX = WorldX(), talkWorldY = WorldY();
        for (std::size_t i = 0; i < legacy.society.residents.size(); ++i)
        {
            const auto& resident = legacy.society.residents[i];
            const double x = resident.position.x - static_cast<double>(chunkX) * 16;
            const double y = resident.position.y - static_cast<double>(chunkY) * 16;
            if (OnScreen(x, y, 160))
            {
                if (showNearby)
                {
                    const double dx = resident.position.x - talkWorldX,
                                 dy = resident.position.y - talkWorldY;
                    const double distance = dx * dx + dy * dy;
                    const bool tracked = trackedResident >= 0 &&
                                         resident.id == static_cast<unsigned>(trackedResident);
                    if (distance < 2.4 * 2.4 &&
                        (!nearby || (tracked && !nearbyTracked) ||
                         (tracked == nearbyTracked && distance < nearbyDistance)))
                    {
                        nearby = &resident;
                        nearbyDistance = distance;
                        nearbyTracked = tracked;
                    }
                }
                PlaceSprite(VillageSociety::ResidentId(resident.id), "residents", x, y,
                            {Ground, false, -1, static_cast<int>(i)});
                const auto* cargo =
                    resident.courier ? legacy.economy.CargoFor(resident.id) : nullptr;
                if (cargo)
                {
                    Actor& badge = Place("cargo/" + std::to_string(resident.id), "residents", x, y,
                                         ActorLayer::Object);
                    const auto item = cargo->item;
                    const auto quantity = cargo->quantity;
                    const bool returning = cargo->state == VillageEconomy::CargoState::Returning;
                    badge.onDraw =
                        [this, item, quantity, returning](Renderer& r, const Actor& actor)
                    {
                        const auto& pose = actor.WorldTransform();
                        const auto p = Project(pose.x, pose.y);
                        const Color tint = returning ? GameUi::Violet() : GameUi::Gold();
                        GameUi::Icon(r,
                                     item == VillageTrade::Item::Herb      ? GameUi::Glyph::Herb
                                     : item == VillageTrade::Item::Essence ? GameUi::Glyph::Crystal
                                                                           : GameUi::Glyph::Flask,
                                     p.x + 16 * zoom, p.y - 48 * zoom, 9 * zoom, tint);
                        if (zoom >= .7f)
                        {
                            GameUi::Text(r, p.x + 28 * zoom, p.y - 43 * zoom,
                                         std::to_string(quantity), tint, 36, .8f);
                        }
                    };
                }
            }
        }
        if (nearby)
        {
            if (nearbyResident.id != nearby->id || nearbyResident.name.empty())
            {
                nearbyResident.name = VillageSociety::ResidentName(*nearby);
            }
            nearbyResident.valid = true;
            nearbyResident.id = nearby->id;
            const auto screen = ProjectWorld(nearby->position.x, nearby->position.y);
            nearbyResident.screenX = screen.x;
            nearbyResident.screenY = screen.y;
            nearbyResident.scale = zoom;
            nearbyResident.activity = legacy.society.ActivityLabel(*nearby);
            nearbyResident.activity += " · ";
            nearbyResident.activity += VillageSociety::Name(nearby->village);
        }
        nearbyResource.valid = false;
        if (showNearby && !nearbyResident.valid)
        {
            const int resourceX = static_cast<int>(std::floor(localX + .5)),
                      resourceY = static_cast<int>(std::floor(localY + .5));
            double closest = 2.25;
            for (int y = resourceY - 1; y <= resourceY + 1; ++y)
            {
                for (int x = resourceX - 1; x <= resourceX + 1; ++x)
                {
                    const double dx = x - localX, dy = y - localY;
                    const double distance = dx * dx + dy * dy;
                    if (distance > 2.25 || !OnScreen(x, y, 40))
                    {
                        continue;
                    }
                    const auto tile = At(x, y);
                    const bool mature = tile.kind == Flowers || tile.kind == Crystal;
                    const bool growing = !mature;
                    const Kind kind = mature ? tile.kind : tile.growing;
                    if ((kind != Flowers && kind != Crystal) ||
                        (nearbyResource.valid &&
                         ((!mature && !nearbyResource.growing) ||
                          (growing == nearbyResource.growing && distance >= closest))))
                    {
                        continue;
                    }
                    const int cx = FloorDiv(x), cy = FloorDiv(y),
                              index = (y - cy * 16) * 16 + (x - cx * 16);
                    nearbyResource.valid = true;
                    nearbyResource.herb = kind == Flowers;
                    nearbyResource.growing = growing;
                    nearbyResource.key = {chunkX + cx, chunkY + cy, index};
                    nearbyResource.remaining =
                        mature ? 0
                               : static_cast<int>(std::ceil(legacy.regrowth.Remaining(
                                     nearbyResource.key, ResourceKind(kind))));
                    const auto screen = Project(x, y);
                    nearbyResource.screenX = screen.x;
                    nearbyResource.screenY = screen.y;
                    nearbyResource.scale = zoom;
                    closest = distance;
                }
            }
        }
        for (std::size_t i = 0; i < legacy.combat.enemies.size(); ++i)
        {
            const auto& enemy = legacy.combat.enemies[i];
            if (enemy.health <= 0 ||
                (enemy.boss && !enemy.worldBoss && !legacy.combat.bossAwakened) ||
                (legacy.journey.StageTwo() && enemy.bossArena == 2 &&
                 !legacy.combat.FinalSealOpen()))
            {
                continue;
            }
            double x = enemy.x + CombatOffsetX();
            double y = enemy.y + CombatOffsetY();
            std::string name = "enemy/" + std::to_string(enemy.id);
            PlaceSprite(name, "enemies", x, y, {Ground, false, static_cast<int>(i)});
            scene.Find(name)->transform.scale = enemy.worldBoss == 2 ? 1.65 : 1;
            if (enemy.worldBoss)
            {
                PlaceRing(name + "/dominion", "effects", x, y, enemy.worldBoss == 2 ? 1.8f : 1.1f,
                          enemy.worldBoss == 2 ? GameUi::Danger() : GameUi::Gold(), true);
            }
            if (enemy.telegraph > 0)
            {
                if (enemy.boss)
                {
                    Actor& warning =
                        Place(name + "/boss-intent", "effects", 0, 0, ActorLayer::Decal);
                    warning.onDraw = [this, enemy](Renderer& r, const Actor&)
                    {
                        CombatPresentation::Telegraph(r, enemy, farmingMap,
                                                      [this](double x, double y)
                                                      {
                                                          return Project(x + CombatOffsetX(),
                                                                         y + CombatOffsetY());
                                                      });
                    };
                    continue;
                }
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
                    if (phase == RegionMemories::Phase::Settled)
                    {
                        const auto request = VillageSupply::Current(
                            legacy.economy, legacy.rpg, legacy.society,
                            legacy.journey.Memories().Destination(record->region));
                        const bool unlocked = request.unlocked, available = request.Available();
                        const auto glyph = !unlocked           ? GameUi::Glyph::Lock
                                           : !available        ? GameUi::Glyph::Check
                                           : request.item == 0 ? GameUi::Glyph::Herb
                                           : request.item == 1 ? GameUi::Glyph::Crystal
                                                               : GameUi::Glyph::Flask;
                        Actor& badge = Place("expedition/supply-badge", "effects", x + 1.1, y - .6,
                                             ActorLayer::Object);
                        const unsigned quantity = request.quantity;
                        badge.onDraw = [this, glyph, unlocked, available,
                                        quantity](Renderer& r, const Actor& actor)
                        {
                            const auto& pose = actor.WorldTransform();
                            const auto point = Project(pose.x, pose.y);
                            const float scale = zoom;
                            r.WorldOverlay(
                                [point, scale, glyph, unlocked, available,
                                 quantity](Renderer& overlay)
                                {
                                    const auto tint = !unlocked   ? GameUi::Muted()
                                                      : available ? GameUi::Gold()
                                                                  : GameUi::Sage();
                                    GameUi::Icon(overlay, glyph, point.x + 12 * scale,
                                                 point.y - 48 * scale, 8 * scale, tint);
                                    if (scale >= .7f)
                                    {
                                        GameUi::Text(
                                            overlay, point.x + 24 * scale, point.y - 43 * scale,
                                            !unlocked   ? "협력 필요"
                                            : available ? std::to_string(quantity) + "개 보급"
                                                        : "보급 확보",
                                            tint, 110 * scale, .8f * scale);
                                    }
                                });
                        };
                    }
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
                if (PlayerSkills::Basic(legacy.skills.FlashSkill()))
                {
                    const double fromX = static_cast<double>(skillEffectOrigin.cx - chunkX) * 16 +
                                         skillEffectOrigin.x;
                    const double fromY = static_cast<double>(skillEffectOrigin.cy - chunkY) * 16 +
                                         skillEffectOrigin.y;
                    Actor& effect = Place("skill/echo", "effects", x, y, ActorLayer::Object);
                    effect.onDraw = [this, x, y, fromX, fromY](Renderer& r, const Actor&)
                    {
                        r.WorldOverlay(
                            [this, x, y, fromX, fromY](Renderer& overlay)
                            {
                                CombatPresentation::Skill(
                                    overlay, legacy.skills.FlashSkill(),
                                    [this](double a, double b)
                                    {
                                        return Project(a, b);
                                    },
                                    x, y, fromX, fromY, legacy.skills.FlashRemaining());
                            });
                    };
                }
            }
        }

        if (!legacy.combat.Hits().empty())
        {
            Actor& feedback = Place("combat/feedback", "effects", 0, 0, ActorLayer::Object);
            feedback.onDraw = [this](Renderer& r, const Actor&)
            {
                r.WorldOverlay(
                    [this](Renderer& overlay)
                    {
                        for (const auto& hit : legacy.combat.Hits())
                        {
                            const auto p =
                                Project(hit.x + CombatOffsetX(), hit.y + CombatOffsetY());
                            const float age = .75f - hit.remaining;
                            const Color tint = hit.player
                                                   ? Color(1, .4f, .3f, hit.remaining / .75f)
                                                   : Color(1, .86f, .5f, hit.remaining / .75f);
                            GameUi::Text(overlay, p.x - 15 + (hit.id % 3) * 8, p.y - 34 - age * 40,
                                         std::to_string(static_cast<int>(std::ceil(hit.damage))),
                                         tint, 80, 1.1f);
                            if (age < .16f)
                            {
                                GameUi::Ring(overlay, p.x, p.y - 20, 5 + age * 70, tint, 8);
                            }
                        }
                    });
            };
        }
        // Keep overlays in one ordered UI pass, including actors first opened after loading.
        Actor& hud = Place("hud", "ui", 0, 0, ActorLayer::Interface);
        hud.onDraw = [this](Renderer& r, const Actor&)
        {
            const auto view = Hud();
            if (rpgMenu.Open())
            {
                rpgMenu.Draw(r, width, height, legacy.rpg, legacy.combat.level, MenuContext());
            }
            else
            {
                view.DrawWorld(r);
                hudControls.MarkDrawn();
            }
            view.DrawLivingWorldStatus(r);
            view.DrawSaveWarning(r);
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
        BuildMonitoringLabels();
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
        convoyMap.GenerateRoadEncounter();
        BuildMinimap();
        // Every session starts in the safe plaza, including after loading a hunting save.
        chunkX = chunkY = 0;
        localX = LevelOneMap::PlazaX;
        localY = LevelOneMap::PlazaY;
        ObserveQuests();
    }

    void Save()
    {
        CaptureCargoImpact();
        legacy.roadEvents.Reconcile(legacy.patrolContracts, legacy.economy, legacy.society);
        legacy.convoyAmbush.Reconcile(legacy.regrowth.Elapsed(), legacy.patrolContracts,
                                      legacy.economy, legacy.society);
        legacy.cargoRecovery.Reconcile(legacy.patrolContracts, legacy.economy, legacy.society,
                                       legacy.convoyAmbush);
        legacy.society.HoldRoadCourier(HeldConvoyCourier());
        CaptureWorld();
        legacy.journey.RememberCombat(legacy.combat);
        legacy.player = PlayerPosition();
        savePending = !legacy.Save();
        saveTimer = 0;
    }

    bool SaveCheckpoint()
    {
        Save();
        // A rejected snapshot must not report success from an older completed write.
        return !savePending && legacy.WaitForSave();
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
        hudControls.Invalidate();
        showJournal = !showJournal;
    }

    bool RpgOpen() const
    {
        return rpgMenu.Open() || showHelp || showLivingWorld;
    }

    void ToggleLivingWorld()
    {
        hudControls.Invalidate();
        showLivingWorld = !showLivingWorld;
        showJournal = false;
        rpgMenu.InvalidatePointer();
    }

    bool LivingWorldOpen() const
    {
        return showLivingWorld;
    }

    void InvalidateRpgPointer()
    {
        rpgMenu.InvalidatePointer();
        hudControls.Invalidate();
    }

    bool HudInteractive() const
    {
        return !RpgOpen() && !showJournal && !showDiagnostics && width >= 480 && height >= 480;
    }

    void HoverHudPointer(float x, float y)
    {
        if (HudInteractive())
        {
            hudControls.Hover(x, y, width, height);
        }
        else
        {
            hudControls.Leave();
        }
    }

    void LeaveHudPointer()
    {
        hudControls.Leave();
    }

    void ClickHudPointer(float x, float y)
    {
        if (!HudInteractive())
        {
            return;
        }
        const int action = hudControls.Hit(x, y, width, height);
        if (action >= 0 && action < WorldHudControls::SkillCount)
        {
            UseSkill(static_cast<PlayerSkills::Id>(action));
        }
        else if (action == WorldHudControls::Tonic)
        {
            UseQuickTonic();
        }
        else if (action == WorldHudControls::Rest)
        {
            ToggleRest();
        }
        else if (action == WorldHudControls::Report)
        {
            ToggleExpeditionReport();
        }
        else if (action == WorldHudControls::Talk)
        {
            TalkToNearbyResident();
        }
        else if (action == WorldHudControls::Harvest)
        {
            GatherNearbyResource();
        }
    }

    void ClickRpgPointer(float x, float y, bool back)
    {
        if (!RpgOpen())
        {
            return;
        }
        if (back)
        {
            CloseRpg();
            return;
        }
        if (showHelp || showLivingWorld)
        {
            return;
        }
        RpgMenu::PointerHit hit;
        if (!rpgMenu.HitPointer(x, y, width, height, hit))
        {
            return;
        }
        if (hit.kind == RpgMenu::PointerKind::Tab)
        {
            if (hit.page != rpgMenu.Current())
            {
                ToggleRpg(hit.page);
            }
            return;
        }
        const auto context = MenuContext();
        if (hit.kind == RpgMenu::PointerKind::Atlas)
        {
            rpgMenu.PickAtlas(hit.region, context);
            return;
        }
        const auto options = rpgMenu.Options(legacy.rpg, legacy.combat.level, context);
        if (!rpgMenu.MatchesPointerOption(hit, options))
        {
            rpgMenu.InvalidatePointer();
            return;
        }
        const auto selected = rpgMenu.Selected(options.size());
        if (hit.index != selected)
        {
            // Render the selected description/price before it can be activated by another click.
            rpgMenu.Navigate(static_cast<int>(hit.index) - static_cast<int>(selected),
                             options.size());
            return;
        }
        rpgMenu.InvalidatePointer();
        ActivateRpg(); // Same displayed quote, validation and confirmation as keyboard Enter.
    }

    void ScrollRpgPointer(float x, float y, int direction)
    {
        if (showHelp || showLivingWorld || !rpgMenu.Open())
        {
            return;
        }
        const auto area = rpgMenu.ScrollArea(x, y, width, height);
        if (area == RpgMenu::PointerArea::Atlas)
        {
            rpgMenu.ScrollDetails(direction);
        }
        else if (area == RpgMenu::PointerArea::Details)
        {
            rpgMenu.ScrollPointerDetails(direction);
        }
        else if (area == RpgMenu::PointerArea::Context)
        {
            AdjustTradeQuantity(direction);
        }
        else if (area == RpgMenu::PointerArea::Options)
        {
            const auto options = rpgMenu.Options(legacy.rpg, legacy.combat.level, MenuContext());
            if (options.empty())
            {
                return;
            }
            const int selected = static_cast<int>(rpgMenu.Selected(options.size()));
            const int next = (std::max)(
                0, (std::min)(static_cast<int>(options.size()) - 1, selected + direction));
            if (next != selected)
            {
                rpgMenu.Navigate(next - selected, options.size());
            }
        }
    }

    bool CloseRpg()
    {
        hudControls.Invalidate();
        if (showLivingWorld && !showHelp)
        {
            showLivingWorld = false;
            rpgMenu.InvalidatePointer();
            return true;
        }
        if (showHelp)
        {
            rpgMenu.InvalidatePointer();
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
        hudControls.Invalidate();
        showLivingWorld = false;
        legacy.society.ReleaseDialogue();
        showJournal = false;
        showHelp = false;
        rpgMenu.Toggle(page);
        if (page == RpgMenu::Page::Patrol && rpgMenu.Open())
        {
            const int nearbyPatrol = NearPatrol(), local = VillageSociety::At(WorldX(), WorldY());
            rpgMenu.SelectPatrol(
                nearbyPatrol >= 0                       ? nearbyPatrol
                : legacy.patrolContracts.Busy()         ? legacy.patrolContracts.escort.village
                : local >= 0                            ? local
                : legacy.patrolContracts.preferred >= 0 ? legacy.patrolContracts.preferred
                                                        : 0);
        }
        if (page == RpgMenu::Page::Journal && rpgMenu.Open())
        {
            const auto& journal = legacy.rpg.Journal();
            const auto* story = WorldStories::At(
                RegionalQuestVillage() >= 0 ? RegionalQuestVillage() : ShopVillage());
            const bool localQuest = story && (journal.CanAccept(story->id) ||
                                              journal.Phase(story->id) == Quests::Phase::Active ||
                                              journal.Phase(story->id) == Quests::Phase::Ready ||
                                              journal.Phase(story->id) == Quests::Phase::Completed);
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
        if (page == RpgMenu::Page::Bosses && rpgMenu.Open())
        {
            UpdateBossGuide();
            const int next = trackedBoss >= 0 ? trackedBoss : BossJournal::Next(legacy.combat);
            const auto count =
                rpgMenu.Options(legacy.rpg, legacy.combat.level, MenuContext()).size();
            if (next >= 0)
            {
                rpgMenu.Navigate(next, count);
            }
        }
    }

    bool HelpOpen() const
    {
        return showHelp;
    }

    void ToggleHelp()
    {
        hudControls.Invalidate();
        if (!rpgMenu.Open())
        {
            showHelp = !showHelp;
        }
    }

    void ToggleAtmosphere()
    {
        detailedAtmosphere = !detailedAtmosphere;
        Notice(detailedAtmosphere ? "환경 연출을 켰습니다. 세계 시간과 날씨가 이어집니다."
                                  : "환경 연출을 간소화했습니다. 세계 시간은 계속 흐릅니다.");
    }

    void ToggleDiagnostics()
    {
        hudControls.Invalidate();
        showDiagnostics = !showDiagnostics;
    }

    void ScrollRpgDetails(int direction)
    {
        rpgMenu.ScrollDetails(direction);
    }

    void ToggleAtlas()
    {
        rpgMenu.ToggleAtlas(MenuContext());
    }

    bool AtlasOpen() const
    {
        return rpgMenu.AtlasOpen();
    }

    void FocusAtlas(int target)
    {
        rpgMenu.FocusAtlas(target, MenuContext());
    }

    void NavigateRpg(int direction)
    {
        if (rpgMenu.AtlasOpen())
        {
            rpgMenu.MoveAtlas(0, direction);
            return;
        }
        const auto options = rpgMenu.Options(legacy.rpg, legacy.combat.level, MenuContext());
        rpgMenu.Navigate(direction, options.size());
    }

    void AdjustTradeQuantity(int direction)
    {
        if (rpgMenu.Current() == RpgMenu::Page::Patrol)
        {
            rpgMenu.AdjustPatrol(direction);
            return;
        }
        if (rpgMenu.AtlasOpen())
        {
            rpgMenu.MoveAtlas(direction, 0);
            return;
        }
        if (rpgMenu.Current() == RpgMenu::Page::Exploration)
        {
            rpgMenu.AdjustRegion(direction, legacy.journey.Memories().Count());
            return;
        }
        rpgMenu.AdjustTradeQuantity(direction);
    }

    void ToggleExpeditionReport()
    {
        if (RpgOpen() || showJournal || showDiagnostics)
        {
            return;
        }
        if (!expeditionReport.Toggle())
        {
            Notice("아직 이번 실행의 귀환 요약이 없습니다. 원정을 다녀온 뒤 6으로 확인하세요.");
        }
    }

    void ToggleRest()
    {
        if (RpgOpen() || showJournal || showDiagnostics)
        {
            return;
        }
        if (restRemaining > 0)
        {
            CancelRest("휴식을 중단했습니다.");
            return;
        }
        const auto place = RestPlace();
        if (!place.ready)
        {
            Notice(place.reason);
            return;
        }
        if (legacy.combat.health >= legacy.combat.MaxHealth())
        {
            Notice("체력이 가득 찼습니다. 영약을 준비하고 다음 원정을 떠나세요.");
            return;
        }
        restRemaining = CampRest::Duration;
        restHealth = legacy.combat.health;
        restKills = legacy.combat.kills;
        restOrigin = PlayerPosition();
        restVillage = place.village;
        Notice("잠시 쉬어 체력을 회복합니다. 움직임·피격·적 접근 시 중단 · 5 취소");
    }

    void UseQuickTonic()
    {
        if (RpgOpen() || showJournal || showDiagnostics)
        {
            return;
        }
        expeditionReport.BeginIfExploring(Services());
        CancelRest();
        const unsigned lessons = legacy.combat.LearnedLessons();
        std::string message;
        if (ConsumeTonic(message))
        {
            RecordNewLessons(lessons);
            monitoring.Record("tonic_used", message, VillageId(chunkX, chunkY), "player");
            Save();
        }
        Notice(message);
    }

    void UseSkill(PlayerSkills::Id id)
    {
        if (rpgMenu.Open() || !legacy.CanSave())
        {
            return;
        }
        CancelRest("전투술을 사용해 휴식을 중단했습니다.");
        expeditionReport.BeginIfExploring(Services());
        const auto before = ObserveCombat();
        const auto origin = PlayerPosition();
        const bool roadBattle =
            legacy.convoyAmbush.Contains(WorldX(), WorldY(), legacy.journey.StageTwo(), convoyMap);
        const auto roadOrigin =
            roadBattle ? legacy.convoyAmbush.Origin() : VillageSociety::Position{};
        double x = roadBattle ? WorldX() - roadOrigin.x : CombatX(),
               y = roadBattle ? WorldY() - roadOrigin.y : CombatY();
        const double oldX = x, oldY = y;
        if (roadBattle)
        {
            if (legacy.convoyAmbush.warning > 0)
            {
                Notice("습격 예고 중입니다. 잠시 뒤 현장에서 전투할 수 있습니다.");
                return;
            }
            legacy.convoyAmbush.SyncPlayer(legacy.combat, legacy.skills);
        }
        auto& combat = roadBattle ? legacy.convoyAmbush.battle : legacy.combat;
        const auto& map = roadBattle ? convoyMap : farmingMap;
        const auto result = id == PlayerSkills::Id::Dash
                                ? combat.Dash(legacy.skills, x, y, lastMoveX, lastMoveY, map)
                                : combat.CastSkill(legacy.skills, id, x, y, map);
        if (result != PlayerSkills::Status::Ready)
        {
            Notice(PlayerSkills::Message(result));
            return;
        }
        if (id == PlayerSkills::Id::Dash)
        {
            localX += x - oldX;
            localY += y - oldY;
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
        if (roadBattle)
        {
            legacy.convoyAmbush.Resolve(legacy.regrowth.Elapsed(), legacy.combat,
                                        legacy.livingWorld, legacy.patrolContracts, WorldX(),
                                        WorldY(), true);
        }
        skillEffectOrigin = origin;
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
        expeditionReport.FinishIfTown(Services(), ExpeditionReport::Reason::Walk);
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
            message = "일과 성향에 관한 이야기를 들었습니다. " + context.atmosphereAdvice + " " +
                      legacy.society.RoutineDescription(resident);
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

    void ClearSupplyGuide()
    {
        if (!supplyGoal.active)
        {
            return;
        }
        supplyGoal = {};
        supplyView = {};
        supplyNode = {};
        supplyScanStarted = false;
        rpgMenu.InvalidatePointer();
        if (rpgMenu.Open())
        {
            rpgMenu.Notify("보급 길잡이를 해제했습니다.");
        }
        Notice("보급 길잡이를 해제했습니다. 기존 의뢰·토벌 추적은 유지됩니다.");
    }

    void ActivateSupplyGuide(const RpgMenu::Option& option, const RpgMenu::Context& context)
    {
        const bool camp = option.action == RpgMenu::Action::TrackCampSupply;
        const auto region = camp ? context.campSupply.region : RegionMemories::Key{0, 0};
        const int village = camp ? context.campSupply.request.village : option.supply.village;
        if (supplyGoal.Matches(camp, village, region))
        {
            ClearSupplyGuide();
            return;
        }
        const auto request =
            VillageSupply::Current(legacy.economy, legacy.rpg, legacy.society, village);
        if (!option.enabled || !request.unlocked || (camp && !context.campSupply.settled))
        {
            rpgMenu.Notify("정착과 연결 마을의 지역 의뢰·주민 협력을 먼저 확인하세요.");
            return;
        }
        trackedResident = -1;
        npcView = {};
        supplyGoal = {true, camp, village, region};
        supplyNode = {};
        supplyScanStarted = false;
        rpgMenu.Notify("보급 길잡이를 켰습니다. 메뉴를 닫으면 채집·제작·납품 위치를 안내합니다. "
                       "U로 해제합니다.");
        Notice("보급 물자 확보 길잡이 · 현재 요청에 맞춰 갱신 · U 해제");
    }

    void ClearNpcGuide()
    {
        if (trackedResident < 0)
        {
            return;
        }
        trackedResident = -1;
        npcView = {};
        rpgMenu.InvalidatePointer();
        if (rpgMenu.Open())
        {
            rpgMenu.Notify("인물 길잡이를 해제했습니다. 기존 보급·토벌·의뢰 추적은 유지됩니다.");
        }
        Notice("인물 길잡이를 해제했습니다.");
    }

    void ActivateNpcGuide(const RpgMenu::Option& option)
    {
        if (option.residentId == trackedResident)
        {
            ClearNpcGuide();
            return;
        }
        const auto* resident =
            option.residentId >= 0
                ? legacy.society.FindResident(static_cast<unsigned>(option.residentId))
                : nullptr;
        if (!resident || !option.enabled)
        {
            rpgMenu.Notify("주민 정보를 찾을 수 없습니다. 의뢰나 대화를 다시 열어 주세요.");
            return;
        }
        trackedResident = option.residentId;
        npcView = NpcGuide::Evaluate(Services(), trackedResident);
        rpgMenu.Notify("인물 길잡이를 켰습니다. Esc로 메뉴를 닫고 표식을 따라가세요. "
                       "Backspace로 해제합니다. 다른 추적은 유지됩니다.");
        Notice(VillageSociety::ResidentName(*resident) + " · 현재 위치 추적 · Backspace 해제");
    }

    void ActivatePatrol(const RpgMenu::Option& option, const RpgMenu::Context& context)
    {
        auto& service = legacy.patrolContracts;
        if (option.action == RpgMenu::Action::PatrolTrack)
        {
            if (!option.enabled)
            {
                rpgMenu.Notify("추적할 공동 정찰이나 호송이 없습니다.");
                return;
            }
            service.tracking = !service.tracking;
            rpgMenu.Notify(service.tracking ? "순찰 의뢰 길잡이를 켰습니다."
                                            : "순찰 의뢰 길잡이를 해제했습니다.");
            return;
        }
        if (!legacy.CanSave() || !context.nearPatrol || !option.enabled ||
            option.patrolVillage != rpgMenu.SelectedPatrol())
        {
            rpgMenu.Notify("같은 순찰대 가까이에서 생존/저장 상태와 의뢰 조건을 확인하세요.");
            return;
        }
        const int village = option.patrolVillage;
        bool changed = false;
        std::string message;
        using Action = RpgMenu::Action;
        switch (option.action)
        {
        case Action::PatrolTalk:
            changed = service.Talk(village);
            message = service.Describe(village);
            break;
        case Action::PatrolAccept:
            changed = service.Accept(village);
            message =
                "공동 정찰 수락 · 다음 야외 사냥에서 이 순찰대와 함께 일반 몹 셋을 제압하세요.";
            break;
        case Action::PatrolReport:
            changed = service.ReportHunt(village);
            message =
                "정찰 보고를 기억했습니다. 우체국의 실제 출발 화물에 호송을 배치할 수 있습니다.";
            break;
        case Action::PatrolPartner:
            changed = service.SelectPartner(village);
            message = "다음 야외 정찰에 이 순찰대가 동행합니다.";
            break;
        case Action::PatrolStartEscort:
            changed = context.patrolSafe && !context.patrolLocation.field &&
                      !context.patrolLocation.escorting &&
                      service.Start(rpgMenu.DisplayedEscort(), legacy.economy, legacy.society);
            message = changed ? "실물 호송 출발 · 배달부와 순찰대를 따라가세요. 4개 동행 구간 중 "
                                "3개와 도착 동행이 필요합니다."
                              : "출발 화물/시각 또는 현장 조건이 바뀌었습니다. 실제 화물 상세를 "
                                "다시 확인하세요.";
            break;
        case Action::PatrolReserve:
            changed = context.patrolSafe && !context.patrolLocation.field &&
                      !context.patrolLocation.escorting && service.Reserve(village);
            message = changed ? "다음 실물 보급 출발의 호위를 예약했습니다. 실제 화물이 출발하면 "
                                "순찰대가 합류합니다."
                              : "호위 예약 조건이 바뀌었습니다. 다시 확인하세요.";
            break;
        case Action::PatrolReportEscort:
            changed = service.ReportEscort(village);
            message =
                service.Describe(village) + "\n순찰대가 실제 길을 따라 우체국으로 복귀합니다.";
            break;
        case Action::PatrolRecall:
            changed = !legacy.cargoRecovery.CrewForVillage(village) && service.Recall(village);
            message = "순찰대 복귀를 요청했습니다. 기존 화물 운송은 계속됩니다.";
            break;
        case Action::PatrolSupport:
            changed = legacy.cargoRecovery.RequestSupport(village, service, legacy.economy,
                                                          legacy.society, legacy.convoyAmbush);
            message =
                changed
                    ? "화물 수습 지원을 요청했습니다. 대화를 닫으면 순찰대가 현장에서 수습합니다."
                    : "진행 중인 화물과 전투·순찰대 상태를 다시 확인하세요.";
            break;
        default:
            return;
        }
        if (changed)
        {
            if (option.action == Action::PatrolAccept ||
                option.action == Action::PatrolStartEscort ||
                option.action == Action::PatrolReserve)
            {
                trackedResident = -1;
                npcView = {};
            }
            monitoring.Record("patrol_contract", message, VillageSociety::Id(village));
            Save();
        }
        rpgMenu.Notify(message.empty() ? "현재 조건에서 수행할 수 없습니다." : message);
    }

    void ActivateRpg()
    {
        if (!rpgMenu.Open() || width < 480 || height < 480)
        {
            return;
        }
        const auto context = MenuContext();
        if (rpgMenu.AtlasOpen())
        {
            rpgMenu.SelectAtlasRecord(context);
            return;
        }
        const auto options = rpgMenu.Options(legacy.rpg, legacy.combat.level, context);
        const auto& option = options[rpgMenu.Selected(options.size())];
        if (option.action == RpgMenu::Action::OpenPatrol)
        {
            ToggleRpg(RpgMenu::Page::Patrol);
            rpgMenu.SelectPatrol(option.patrolVillage);
            return;
        }
        if (rpgMenu.Current() == RpgMenu::Page::Patrol)
        {
            ActivatePatrol(option, context);
            return;
        }
        if (option.action == RpgMenu::Action::OpenAtlas)
        {
            rpgMenu.ToggleAtlas(context);
            return;
        }
        if (option.action == RpgMenu::Action::TrackResident)
        {
            ActivateNpcGuide(option);
            return;
        }
        if (option.action == RpgMenu::Action::TrackCampSupply ||
            option.action == RpgMenu::Action::TrackVillageSupply)
        {
            ActivateSupplyGuide(option, context);
            return;
        }
        if (!legacy.CanSave())
        {
            rpgMenu.Notify("진행을 변경하기 전에 저장 오류를 해결해 주세요.");
            return;
        }
        if (!option.enabled)
        {
            if (option.action == RpgMenu::Action::Trade)
            {
                rpgMenu.Notify(VillageTrade::Message(
                    context.shop ? option.tradeQuote.status : VillageTrade::Status::NotAtShop));
            }
            else if (option.action == RpgMenu::Action::SupplyDelivery)
            {
                rpgMenu.Notify(!option.supply.Available()
                                   ? "현재 필요한 보급이 확보됐습니다. 다른 마을도 살펴보세요."
                                   : VillageTrade::Message(context.shop && context.marketVillage ==
                                                                               option.supply.village
                                                               ? option.supply.quote.status
                                                               : VillageTrade::Status::NotAtShop));
            }
            else
            {
                rpgMenu.Notify("현재 실행할 수 없습니다. 아래 조건을 확인하세요.");
            }
            Notice(option.detail);
            return;
        }
        if (option.action == RpgMenu::Action::TrackBoss)
        {
            const bool clear = trackedBoss == option.bossArena &&
                               trackedBossRegion == legacy.journey.ActiveRegion();
            trackedBoss = clear ? -1 : option.bossArena;
            trackedBossRegion = legacy.journey.ActiveRegion();
            const std::string message =
                clear ? "토벌 길잡이를 해제했습니다."
                      : "토벌 길잡이: " + Services().BossDirection(trackedBoss);
            rpgMenu.Navigate(0, options.size());
            rpgMenu.Notify(message);
            Notice(message);
            return;
        }
        if (option.irreversible && !rpgMenu.Confirming())
        {
            rpgMenu.Confirm();
            return;
        }
        if (option.action == RpgMenu::Action::TravelCamp ||
            option.action == RpgMenu::Action::TravelVillage)
        {
            TravelToCamp(option.action == RpgMenu::Action::TravelVillage);
            return;
        }
        if (option.action == RpgMenu::Action::CampBriefing ||
            option.action == RpgMenu::Action::CampSupplyDelivery)
        {
            UseCampSupply(option.action == RpgMenu::Action::CampSupplyDelivery);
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
                          " / 동전 " + std::to_string(memories.Coins(record.region)) +
                          " / O 야영지 이동 해금";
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
            changed = ConsumeTonic(message);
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
        case Action::SupplyDelivery:
        {
            const auto displayed = rpgMenu.DisplayedSupply();
            const auto status = VillageSupply::Deliver(legacy.economy, legacy.rpg, legacy.society,
                                                       ShopVillage(), displayed);
            changed = status == VillageTrade::Status::Ready;
            message =
                changed ? std::string(VillageSociety::Name(displayed.village)) + "에 " +
                              VillageTrade::Name(static_cast<VillageTrade::Item>(displayed.item)) +
                              " " + std::to_string(displayed.quantity) + "개 보급 / 정산 +" +
                              std::to_string(displayed.quote.total) +
                              "동전 / 다음 부족 물자를 확인하세요."
                        : VillageTrade::Message(status);
            break;
        }
        case Action::BasicDash:
        case Action::BasicSurge:
            message = option.action == Action::BasicDash
                          ? "메뉴를 닫고 사냥터에서 Space: 마지막 이동 방향으로 회피합니다."
                          : "메뉴를 닫고 사냥터에서 F: 주변 적에게 공명 파열을 사용합니다.";
            break;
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
            const bool supply = option.action == Action::SupplyDelivery;
            const bool trade = option.action == Action::Trade || supply;
            monitoring.Record(supply  ? "village_supply_delivered"
                              : trade ? "shop_trade"
                                      : "rpg_action",
                              message,
                              trade ? VillageSociety::Id(ShopVillage()) : VillageId(chunkX, chunkY),
                              "player");
            Save();
        }
        rpgMenu.Notify(message);
        Notice(message);
    }

    void UseCampSupply(bool deliver)
    {
        if (rpgMenu.Current() != RpgMenu::Page::Exploration || rpgMenu.AtlasOpen())
        {
            return;
        }
        const auto& memories = legacy.journey.Memories();
        const auto* record = memories.At(rpgMenu.SelectedRegion(memories.Count()));
        if (!record)
        {
            return;
        }
        const auto current = CampSupply::Current(Services(), record->region);
        if (!current.counter)
        {
            rpgMenu.Notify(current.access);
            Notice(current.access);
            return;
        }
        if (!deliver)
        {
            rpgMenu.Notify(CampSupply::Briefing(current));
            Notice(std::string(CampSupply::Role(current.kind)) +
                   ": 연결 마을의 창고 요청을 확인했습니다.");
            return;
        }
        const auto displayed = rpgMenu.DisplayedCampSupply();
        const auto status =
            CampSupply::Deliver(legacy.economy, legacy.rpg, legacy.society, current, displayed);
        const bool changed = status == VillageTrade::Status::Ready;
        const std::string message =
            changed
                ? std::string(VillageSociety::Name(displayed.request.village)) + " 창고에 " +
                      VillageTrade::Name(static_cast<VillageTrade::Item>(displayed.request.item)) +
                      " " + std::to_string(displayed.request.quantity) + "개 납품 / 정산 +" +
                      std::to_string(displayed.request.quote.total) +
                      "동전 / 다른 창구와 재고를 공유합니다."
                : VillageTrade::Message(status);
        if (changed)
        {
            monitoring.Record("camp_supply_delivered", message,
                              VillageSociety::Id(displayed.request.village),
                              RegionMemories::Id(displayed.region));
            Save();
        }
        rpgMenu.Notify(message);
        Notice(message);
    }

    void TravelToCamp(bool village)
    {
        CaptureWorld();
        if (rpgMenu.Current() != RpgMenu::Page::Exploration || !rpgMenu.Confirming())
        {
            return;
        }
        const auto index = rpgMenu.SelectedRegion(legacy.journey.Memories().Count());
        auto plan = CampTravel::Evaluate(Services(), index, village);
        // A rejected confirmation stays in the menu and requires a fresh confirmation.
        rpgMenu.Close();
        if (!plan.ready)
        {
            rpgMenu.Notify(plan.reason);
            Notice(plan.reason);
            return;
        }

        // Only explicit travel prepares a destination; menu drawing never copies the world.
        auto nextJourney = legacy.journey;
        auto nextCombat = legacy.combat;
        LevelOneMap nextMap;
        try
        {
            if (!nextJourney.Select(nextCombat, plan.region.first * 5, plan.region.second * 5))
            {
                rpgMenu.Notify("목적지 지역을 준비하지 못했습니다. 현재 위치를 유지합니다.");
                return;
            }
            nextMap.Generate(nextCombat.seed, nextJourney.Away());
            nextCombat.Update(0, plan.x, plan.y, nextMap);
            nextJourney.ApplyMemory(nextCombat);
        }
        catch (const std::runtime_error&)
        {
            rpgMenu.Notify("보관된 지역 기록을 확인하지 못했습니다. 현재 진행을 유지합니다.");
            return;
        }
        if (!CampTravel::Landing(nextMap, nextCombat, plan))
        {
            rpgMenu.Notify("목적지의 길이나 주변 적 때문에 안전하게 도착할 수 없습니다. 다른 "
                           "거점을 선택하세요.");
            return;
        }
        const auto tileChunkX = static_cast<std::int64_t>(std::floor(plan.x / 16));
        const auto tileChunkY = static_cast<std::int64_t>(std::floor(plan.y / 16));
        nextJourney.Memories().Track(index);
        legacy.journey = std::move(nextJourney);
        legacy.combat = std::move(nextCombat);
        farmingMap = std::move(nextMap);
        chunkX = plan.region.first * 5 + tileChunkX;
        chunkY = plan.region.second * 5 + tileChunkY;
        localX = plan.x - tileChunkX * 16;
        localY = plan.y - tileChunkY * 16;
        legacy.skills.CancelEffects();
        UpdateBossGuide();
        BuildMinimap();
        chunks.clear();
        dirtyResourceTiles.clear();
        resetRegionScene = true;
        legacy.society.ReleaseDialogue();
        rpgMenu.Toggle(RpgMenu::Page::Exploration);
        expeditionReport.FinishIfTown(Services(), ExpeditionReport::Reason::Travel);
        expeditionReport.BeginIfExploring(Services());
        const std::string message =
            plan.name + " 인근에 도착했습니다. 체력·마력과 진행 기록은 유지됩니다.";
        monitoring.Record("camp_travel", message, "",
                          RegionMemories::Id(legacy.journey.ActiveRegion()));
        ObserveQuests();
        Save();
        Notice(message);
    }

    bool NearPortal() const
    {
        return Services().NearPortal();
    }

    void UsePortal()
    {
        CaptureWorld();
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
        UpdateBossGuide();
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
        expeditionReport.BeginIfExploring(Services());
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
        return Services().NearRuinsRune();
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
            if (enemy.health > 0 &&
                (!enemy.boss || enemy.worldBoss || legacy.combat.bossAwakened) &&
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
        return Services().NearCamp();
    }

    bool CampSafe() const
    {
        return Services().CampSafe();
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

    void TalkToNearbyResident()
    {
        if (!HudInteractive() || !nearbyResident.valid)
        {
            return;
        }
        CancelRest("대화를 시작해 휴식을 중단했습니다.");
        if (!OpenResidentDialogue(nearbyResident.id))
        {
            hudControls.Invalidate();
            nearbyResident.valid = false;
            Notice("주민이 이동했습니다. 가까이 다가가 대화하세요.");
        }
    }

    bool OpenResidentDialogue(unsigned id)
    {
        const auto* resident = legacy.society.FindResident(id);
        if (legacy.journey.StageTwo() || !resident ||
            std::hypot(resident->position.x - WorldX(), resident->position.y - WorldY()) >= 2.4)
        {
            return false;
        }
        selectedResident = static_cast<int>(resident - legacy.society.residents.data());
        ToggleRpg(RpgMenu::Page::Dialogue);
        dialogueResident = resident->id;
        legacy.society.HoldDialogue(resident->id);
        if (legacy.CanSave() && ObserveRelationship(*resident))
        {
            Save();
        }
        return true;
    }

    void GatherNearbyResource()
    {
        if (!HudInteractive() || !nearbyResource.valid || legacy.journey.StageTwo())
        {
            return;
        }
        if (!legacy.CanSave() || legacy.combat.PlayerDead())
        {
            Notice("저장 상태와 생존 상태를 확인한 뒤 채집하세요.");
            return;
        }
        const auto key = nearbyResource.key;
        const auto targetX = std::get<0>(key), targetY = std::get<1>(key);
        const int index = std::get<2>(key);
        // Check adjacent chunks before subtraction, including at the coordinate limits.
        const auto adjacent = [](std::int64_t target, std::int64_t current)
        {
            return target == current || (target > current && target - 1 == current) ||
                   (target < current && target + 1 == current);
        };
        if (index < 0 || index >= 256 || !adjacent(targetX, chunkX) || !adjacent(targetY, chunkY))
        {
            nearbyResource.valid = false;
            hudControls.Invalidate();
            Notice("채집 대상이 멀어졌습니다. 자원 가까이 다가가세요.");
            return;
        }
        const int x = static_cast<int>(targetX - chunkX) * 16 + index % 16,
                  y = static_cast<int>(targetY - chunkY) * 16 + index / 16;
        const double dx = x - localX, dy = y - localY;
        if (dx * dx + dy * dy > 2.25)
        {
            nearbyResource.valid = false;
            hudControls.Invalidate();
            Notice("채집 대상이 멀어졌습니다. 자원 가까이 다가가세요.");
            return;
        }
        const auto tile = At(x, y);
        const Kind kind = nearbyResource.herb ? Flowers : Crystal;
        if (tile.kind == kind)
        {
            CancelRest("채집으로 휴식을 중단했습니다.");
            HarvestResource(x, y, kind);
        }
        else if (tile.growing == kind)
        {
            const int seconds =
                static_cast<int>(std::ceil(legacy.regrowth.Remaining(key, ResourceKind(kind))));
            Notice(std::string(kind == Flowers ? "약초 새싹" : "응집 중인 정수") + " / 재생까지 " +
                   std::to_string(seconds) + "초 / 다른 곳을 탐험한 뒤 돌아오세요.");
        }
        else
        {
            nearbyResource.valid = false;
            hudControls.Invalidate();
            Notice("채집 대상이 바뀌었습니다. 가까운 자원을 다시 확인하세요.");
        }
    }

    void HarvestResource(int x, int y, Kind kind)
    {
        const int cx = FloorDiv(x), cy = FloorDiv(y), index = (y - cy * 16) * 16 + (x - cx * 16);
        const LegacyState::Harvest key{chunkX + cx, chunkY + cy, index};
        if (legacy.harvested.size() >= 1000000 && !legacy.harvested.count(key))
        {
            Notice("시제품의 채집 기록 한도에 도달했습니다.");

            return;
        }

        const bool herb = kind == Flowers;
        if (!legacy.regrowth.CanSchedule(key, ResourceKind(kind)))
        {
            Notice("재생 대기 자원이 많습니다. 먼저 채집한 곳이 다시 자랄 때까지 기다려 "
                   "주세요.");
            return;
        }
        const bool inserted = legacy.harvested.insert(key).second;
        if (!legacy.regrowth.Schedule(key, ResourceKind(kind)))
        {
            if (inserted)
            {
                legacy.harvested.erase(key);
            }
            Notice("재생 기록을 준비할 수 없습니다. 잠시 뒤 다시 시도하세요.");
            return;
        }
        if (legacy.rpg.StoreMaterial(herb ? 0 : 1, 1) != 1)
        {
            legacy.regrowth.Cancel(key);
            if (inserted)
            {
                legacy.harvested.erase(key);
            }
            Notice("해당 재료가 가득 찼습니다. 제작으로 공간을 확보하세요.");
            return;
        }

        dirtyResourceTiles.insert(key);
        monitoring.Record(herb ? "herb_gathered" : "crystal_gathered",
                          herb ? "약초 1개를 채집했습니다." : "수정에서 정수 1개를 얻었습니다.",
                          VillageId(chunkX + cx, chunkY + cy), "player");
        Notice(herb ? "약초 +1 / 3분 뒤 재생 / I 소지품, C 제작"
                    : "정수 +1 / 6분 뒤 재생 / I 소지품, C 제작");
        Save();
        nearbyResource.valid = false;
        hudControls.Invalidate();
    }

    void Interact()
    {
        CancelRest("상호작용으로 휴식을 중단했습니다.");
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
        if (legacy.cargoRecovery.NearAction(WorldX(), WorldY(), legacy.society) >= 0)
        {
            if (!legacy.CanSave() || legacy.combat.PlayerDead())
            {
                Notice("생존 상태와 저장 상태를 확인한 뒤 화물을 회수·인계하세요.");
                return;
            }
            if (legacy.cargoRecovery.Interact(WorldX(), WorldY(), legacy.patrolContracts,
                                              legacy.economy, legacy.society))
            {
                const auto message = legacy.cargoRecovery.TakeNotice();
                Notice(message);
                monitoring.Record("cargo_recovery", message);
                Save();
            }
            return;
        }
        if (legacy.roadEvents.NearWork(WorldX(), WorldY()) >= 0)
        {
            if (!legacy.CanSave() || legacy.combat.PlayerDead())
            {
                Notice("생존 상태와 저장 상태를 확인한 뒤 길을 정비하세요.");
                return;
            }
            if (legacy.roadEvents.Repair(WorldX(), WorldY(), legacy.regrowth.Elapsed(),
                                         legacy.patrolContracts, legacy.economy, legacy.society))
            {
                const auto message = legacy.roadEvents.TakeNotice();
                Notice(message);
                monitoring.Record("convoy_road_repair", message);
                Save();
            }
            return;
        }
        if (trackedResident >= 0 && OpenResidentDialogue(static_cast<unsigned>(trackedResident)))
        {
            return;
        }
        if (NearCamp())
        {
            ToggleRpg(RpgMenu::Page::Exploration);
            rpgMenu.SelectRegion(legacy.journey.Memories().IndexOf(legacy.journey.ActiveRegion()));
            return;
        }
        if (NearPatrol() >= 0)
        {
            const int village = NearPatrol();
            ToggleRpg(RpgMenu::Page::Patrol);
            rpgMenu.SelectPatrol(village);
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
            OpenResidentDialogue(legacy.society.residents[citizen].id);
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

                HarvestResource(x, y, kind);

                return;
            }
        }

        for (int y = py - 1; y <= py + 1; ++y)
        {
            for (int x = px - 1; x <= px + 1; ++x)
            {
                const auto tile = At(x, y);
                if (tile.growing == Ground ||
                    (x - localX) * (x - localX) + (y - localY) * (y - localY) > 2.25)
                {
                    continue;
                }
                const int cx = FloorDiv(x), cy = FloorDiv(y),
                          index = (y - cy * 16) * 16 + (x - cx * 16);
                const int seconds = static_cast<int>(std::ceil(legacy.regrowth.Remaining(
                    {chunkX + cx, chunkY + cy, index}, ResourceKind(tile.growing))));
                Notice(std::string(tile.growing == Flowers ? "약초 새싹" : "응집 중인 정수") +
                       " / 재생까지 " + std::to_string(seconds) +
                       "초 / 다른 곳을 탐험한 뒤 돌아오세요.");
                return;
            }
        }
        Notice("주민·게시판·장터·꽃·수정에 다가가 E 키를 누르세요. L 의뢰 / C 제작 / B 상점");
    }

    void Resize(int w, int h)
    {
        hudControls.Invalidate();
        rpgMenu.InvalidatePointer();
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
        CancelRest();
        CaptureWorld();
        expeditionReport.Finish(Services(), ExpeditionReport::Reason::Return);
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
        if (restRemaining > 0 && (RpgOpen() || showJournal || showDiagnostics))
        {
            CancelRest("화면을 열어 휴식을 중단했습니다.");
        }
        patrolPlaying = dt > 0 && !RpgOpen() && !legacy.combat.PlayerDead();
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

    void RecordTransport(const VillageEconomy::TransportEvent& event)
    {
        legacy.patrolContracts.OnTransport(
            event, legacy.economy, legacy.society, WorldX(), WorldY(),
            !legacy.combat.PlayerDead() && (patrolPlaying || RpgOpen()));
        savePending = true;
        monitoring.Record(event.type, event.message, VillageSociety::Id(event.village),
                          VillageSociety::ResidentId(event.courier));
        if (VillageSociety::At(WorldX(), WorldY()) == event.village && noticeTimer <= 0 &&
            !rpgMenu.Open())
        {
            Notice(event.message);
        }
    }

    void UpdateResourceRegrowth(float dt)
    {
        const auto changes = legacy.regrowth.Advance(dt);
        for (const auto& key : changes.matured)
        {
            const Key chunk{std::get<0>(key), std::get<1>(key)};
            if (chunks.count(chunk))
            {
                dirtyResourceTiles.insert(key);
            }
        }
        if (changes.baselineReady)
        {
            // Only inspect loaded raw tiles, never walk the million-entry collection history.
            for (const auto& chunk : chunks)
            {
                for (int index = 0; index < 256; ++index)
                {
                    const Kind kind = chunk.second[index].kind;
                    const bool relevant = (kind == Flowers && (changes.baselineReady & 1u)) ||
                                          (kind == Crystal && (changes.baselineReady & 2u));
                    const LegacyState::Harvest key{chunk.first.first, chunk.first.second, index};
                    if (relevant && legacy.harvested.count(key) &&
                        legacy.regrowth.Ready(key, ResourceKind(kind)))
                    {
                        dirtyResourceTiles.insert(key);
                    }
                }
            }
        }
        if (!changes.matured.empty() || (changes.baselineReady && !legacy.harvested.empty()))
        {
            savePending = true;
            monitoring.Record("resources_regrown",
                              "자원 재생 주기 갱신 / 개별 타이머 완료 " +
                                  std::to_string(changes.matured.size()) +
                                  "곳 / 이전 채집지는 종류별 첫 재생 주기를 적용합니다.");
            if (!dirtyResourceTiles.empty() && noticeTimer <= 0 && !RpgOpen())
            {
                Notice("주변의 약초·정수가 다시 자랐습니다. 새싹을 살피며 탐험을 이어가세요.");
            }
        }
    }

    void UpdateSociety(float dt)
    {
        legacy.patrolContracts.SeedCargo(legacy.economy);
        CaptureCargoImpact();
        UpdateResourceRegrowth(dt);
        legacy.roadEvents.Update(dt, legacy.regrowth.Elapsed(), legacy.patrolContracts,
                                 legacy.economy, legacy.society, WorldX(), WorldY(),
                                 patrolPlaying && !legacy.journey.StageTwo() &&
                                     !legacy.cargoRecovery.Active());
        legacy.convoyAmbush.UpdateWorld(
            dt, legacy.regrowth.Elapsed(), legacy.patrolContracts, legacy.roadEvents,
            legacy.economy, legacy.society, legacy.livingWorld, legacy.combat, WorldX(), WorldY(),
            patrolPlaying && !legacy.journey.StageTwo() && !legacy.cargoRecovery.Active());
        legacy.cargoRecovery.Update(dt, legacy.patrolContracts, legacy.economy, legacy.society,
                                    legacy.convoyAmbush, HeldPatrol());
        legacy.society.HoldRoadCourier(HeldConvoyCourier());
        // Unload a returning courier before the next social step can dispatch another letter.
        for (const auto& event : legacy.economy.RecoverReturnedCargo(legacy.society))
        {
            RecordTransport(event);
        }
        legacy.society.Update(dt, legacy.regrowth.Elapsed());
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
            VillageEconomy::TransportEvent transport;
            if (legacy.economy.HandleCourierEvent(event, legacy.society, transport))
            {
                RecordTransport(transport);
            }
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
        const int heldPatrol = HeldPatrol();
        legacy.patrolContracts.Update(dt, legacy.economy, legacy.society, WorldX(), WorldY(),
                                      patrolPlaying, heldPatrol);
        savePending = legacy.patrolContracts.TakeDirty() || savePending;
        savePending = legacy.roadEvents.TakeDirty() || savePending;
        savePending = legacy.convoyAmbush.TakeDirty() || savePending;
        savePending = legacy.cargoRecovery.TakeDirty() || savePending;
        const auto ambushNotice = legacy.convoyAmbush.TakeNotice();
        if (!ambushNotice.empty())
        {
            Notice(ambushNotice);
            monitoring.Record("convoy_ambush", ambushNotice);
            if (rpgMenu.Current() == RpgMenu::Page::Patrol)
            {
                rpgMenu.Notify(ambushNotice);
            }
        }
        const auto roadNotice = legacy.roadEvents.TakeNotice();
        if (!roadNotice.empty())
        {
            Notice(roadNotice);
            monitoring.Record("convoy_road_event", roadNotice);
            if (rpgMenu.Current() == RpgMenu::Page::Patrol)
            {
                rpgMenu.Notify(roadNotice);
            }
        }
        if (noticeTimer <= 0 || rpgMenu.Current() == RpgMenu::Page::Patrol)
        {
            const auto message = legacy.patrolContracts.TakeNotice();
            if (!message.empty())
            {
                if (rpgMenu.Current() == RpgMenu::Page::Patrol)
                {
                    rpgMenu.Notify(message);
                }
                Notice(message);
                monitoring.Record("patrol_mission", message);
            }
        }
        const auto recoveryNotice = legacy.cargoRecovery.TakeNotice();
        if (!recoveryNotice.empty())
        {
            Notice(recoveryNotice);
            monitoring.Record("cargo_recovery", recoveryNotice);
            if (rpgMenu.Current() == RpgMenu::Page::Patrol)
            {
                rpgMenu.Notify(recoveryNotice);
            }
        }
        const auto text = audit.str();
        if (!text.empty())
        {
            RenderDiagnostics::Get().Event("society_events\n" + text);
        }
    }

    void UpdateGameplay(float dt, float horizontal, float vertical, bool fast)
    {
        expeditionReport.Update(dt);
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
        tonicFeedback = (std::max)(0.f, tonicFeedback - dt);
        victoryRemaining = (std::max)(0.f, victoryRemaining - dt);

        const bool wasHunting = InHunting();
        float length = std::sqrt(horizontal * horizontal + vertical * vertical);

        if (length > 0 && !legacy.combat.PlayerDead())
        {
            horizontal /= length;
            vertical /= length;
            // Inverse isometric projection: WASD follows the screen axes.
            double dx = (horizontal + vertical) * .70710678,
                   dy = (vertical - horizontal) * .70710678;
            lastMoveX = dx;
            lastMoveY = dy;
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
            if (dt > 0)
            {
                expeditionReport.BeginIfExploring(Services());
            }
            const auto before = ObserveCombat();
            legacy.skills.Update(dt);
            legacy.livingWorld.AssignPatrols(legacy.patrolContracts.preferred,
                                             legacy.patrolContracts.Reserved());
            legacy.livingWorld.Prepare(legacy.combat, farmingMap, legacy.journey.ActiveRegion(),
                                       legacy.regrowth.Elapsed(), CombatX(), CombatY());
            legacy.combat.Update(dt, CombatX(), CombatY(), farmingMap, &legacy.rpg, &legacy.skills);
            legacy.convoyAmbush.UpdateBattle(
                dt, legacy.regrowth.Elapsed(), legacy.combat, legacy.skills, legacy.livingWorld,
                legacy.patrolContracts, convoyMap, WorldX(), WorldY(), legacy.journey.StageTwo());
            legacy.livingWorld.UpdatePatrols(dt, legacy.combat, farmingMap,
                                             legacy.journey.ActiveRegion(),
                                             legacy.regrowth.Elapsed(), CombatX(), CombatY());
            const auto worldNotice = legacy.livingWorld.TakeNotice();
            if (!worldNotice.empty())
            {
                Notice(worldNotice);
                monitoring.Record("living_world", worldNotice);
            }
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

        UpdateRest(dt, horizontal, vertical);
        expeditionReport.FinishIfTown(Services(), ExpeditionReport::Reason::Walk);
        if (saveTimer >= (savePending ? 2.f : 10.f))
        {
            Save();
        }
    }

    void Draw(Renderer& r)
    {
        hudControls.Prepare(width, height, HudInteractive(), WorldHud::SaveWarningVisible(legacy));
        frameEnvironment = Atmosphere();
        sceneryBudget = 0;
        RecordFrame();
        const auto start = FrameClock::now();
        const auto createdBefore = scene.CreatedCount();
        const auto removedBefore = scene.RemovedCount();
        SyncScene();
        hudControls.SetTalkAvailable(nearbyResident.valid);
        hudControls.SetHarvestAvailable(nearbyResource.valid);
        const auto synced = FrameClock::now();
        scene.PrepareDraw();
        const auto prepared = FrameClock::now();
        r.Begin();
        if (detailedAtmosphere && !rpgMenu.Open() && !showHelp)
        {
            const auto atmosphere = frameEnvironment;
            const int frameWidth = width, frameHeight = height;
            const float frameZoom = zoom;
            const auto& disaster = legacy.livingWorld.calamity;
            const double remaining = disaster.due - legacy.regrowth.Elapsed();
            const float danger =
                disaster.active ? (disaster.region == legacy.journey.ActiveRegion() ? 1.f : .15f)
                : disaster.due > 0 && remaining >= 0 && remaining < 120
                    ? static_cast<float>(1 - remaining / 120) * .45f
                    : 0;
            const bool roamingFocus =
                std::any_of(legacy.combat.enemies.begin(), legacy.combat.enemies.end(),
                            [this](const LevelOneCombat::Enemy& enemy)
                            {
                                return enemy.worldBoss &&
                                       std::hypot(enemy.x - CombatX(), enemy.y - CombatY()) < 16;
                            });
            const bool combatFocus =
                InHunting() &&
                (roamingFocus || (legacy.combat.bossAwakened &&
                                  LevelOneMap::BossArenaAt(CombatX(), CombatY()) >= 0));
            // Queue before actor overlays so damage numbers and skill feedback stay above it.
            r.WorldOverlay(
                [atmosphere, frameWidth, frameHeight, frameZoom, combatFocus,
                 danger](Renderer& overlay)
                {
                    WorldAtmosphere::Draw(overlay, atmosphere, frameWidth, frameHeight, frameZoom,
                                          combatFocus);
                    WorldScenery::Calamity(overlay, atmosphere, frameWidth, frameHeight, danger);
                });
        }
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
        hudControls.Complete();
        const auto uiEnd = FrameClock::now();
        r.SetSceneProfile(scene.Size(), FrameMilliseconds(start, synced),
                          FrameMilliseconds(synced, prepared),
                          FrameMilliseconds(prepared, worldEnd),
                          FrameMilliseconds(worldEnd, postEnd), FrameMilliseconds(postEnd, uiEnd));
    }
};
