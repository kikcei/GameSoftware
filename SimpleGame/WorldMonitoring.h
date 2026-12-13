#pragma once

#include "RenderDiagnostics.h"
#include <condition_variable>
#include <array>
#include <cstdint>
#include <iomanip>
#include <exception>
#include <deque>
#include <locale>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <map>

// Monitoring DTOs contain values only; the worker never accesses gameplay or OpenGL objects.
namespace Monitoring
{
    inline std::uint64_t NowMilliseconds()
    {
        return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                              std::chrono::system_clock::now().time_since_epoch())
                                              .count());
    }

    inline void String(std::ostream& out, const std::string& value)
    {
        out << '"';
        const char* hex = "0123456789abcdef";
        for (unsigned char c : value)
        {
            if (c == '"' || c == '\\')
            {
                out << '\\' << static_cast<char>(c);
            }
            else if (c < 32)
            {
                out << "\\u00" << hex[c >> 4] << hex[c & 15];
            }
            else
            {
                out << static_cast<char>(c);
            }
        }
        out << '"';
    }

    struct Npc
    {
        unsigned sourceId = 0;
        int sourceVillage = 0, sourceHome = 0, sourceDestination = -1, sourceLocation = -1;
        int sourceTrait = 0, sourceState = 0;
        bool sourceCourier = false;
        std::string id, villageId, mood, trait, state;
        std::string name, role, homeId, homeVillageId, destinationVillageId, locationVillageId;
        double homeX = 0, homeY = 0;
        int knownVillages = 0;
        int playerRelation = 0;
        std::string playerStanding;
        bool talkingToPlayer = false;
        std::int64_t chunkX = 0, chunkY = 0;
        double x = 0, y = 0;
        std::size_t waypoint = 0;
    };

    struct Village
    {
        std::string id, name, kind, atmosphere;
        std::int64_t chunkX = 0, chunkY = 0;
        std::size_t npcCount = 0, mobCount = 0, houses = 0;
        bool loaded = false;
        double x = 0, y = 0;
        int residents = 0, incoming = 0, departing = 0;
        int safety = 0, trade = 0, arcane = 0;
    };

    struct Mob
    {
        unsigned id = 0;
        double x = 0, y = 0;
        float health = 0, maxHealth = 0;
        bool boss = false;
        std::string state;
        std::string source = "region";
        unsigned worldBoss = 0;
    };

    struct Event
    {
        std::uint64_t id = 0, timestamp = 0;
        std::string type, message, villageId, subjectId;
        std::string status = "confirmed";
    };

    struct Home
    {
        std::size_t sourceHome = 0;
        int sourceOwner = -1, sourceReservation = -1;
        std::string id, villageId, ownerId, reservedBy;
        double x = 0, y = 0;
    };

    struct News
    {
        std::string knownByVillageId, originVillageId, headline;
        unsigned version = 0;
        bool rumor = false;
    };

    struct Letter
    {
        std::string courierId, fromVillageId, toVillageId;
        double x = 0, y = 0;
        bool returning = false;
        std::array<unsigned, 7> reportVersions = {};
    };

    struct Quest
    {
        std::string id, title, status, reward, destination;
        bool tracked = false;
        unsigned choice = 0;
        std::vector<unsigned> counts, targets;
    };

    struct NpcBond
    {
        std::string firstId, secondId;
        int affinity = 0;
        unsigned meetings = 0;
        bool reconciled = false;
    };

    struct Market
    {
        std::string villageId, specialty;
        std::array<unsigned, 3> stock = {}, capacity = {}, buy = {}, sell = {};
        std::array<unsigned, 3> produced = {}, consumed = {};
        double nextCycle = 0;
        bool cooperating = false;
    };

    struct Region
    {
        std::int64_t x = 0, y = 0;
        unsigned visits = 0, bosses = 0, phase = 0, eventKind = 0;
        int destination = 0;
        bool counted = false;
    };

    struct Shipment
    {
        std::string courierId, fromVillageId, toVillageId, item;
        unsigned quantity = 0;
        bool returning = false;
        unsigned separated = 0;
    };

    struct Raid
    {
        bool active = false;
        std::int64_t regionX = 0, regionY = 0;
        unsigned cycle = 0;
        double nextInSeconds = 0, remainingSeconds = 0;
        float healthFraction = 1;
    };

    struct Patrol
    {
        unsigned village = 0, level = 1, kills = 0, weapon = 0;
        bool active = false, escorting = false, returning = false, recovering = false;
        double x = 0, y = 0;
        float health = 0, maxHealth = 0;
    };

    struct Logistics
    {
        int escortVillage = -1, escortDuty = 0, ambushSlot = -1, recoverySlot = -1;
        bool repairing = false, supportRequested = false, crewWorking = false;
        unsigned enemies = 0, separated = 0, carried = 0, crewCarried = 0;
        double ambushRemaining = 0, recoveryRemaining = 0;
    };

    struct World
    {
        double elapsedSeconds = 0;
        bool stageTwo = false, saveWritable = false;
        std::string saveStatus;
        unsigned generation = 1;
        std::array<unsigned, 3> deaths{};
        float toughness = 1, strength = 1;
        std::array<Raid, 2> raids;
        std::array<Patrol, 7> patrols;
        Logistics logistics;
    };

    inline void WriteWorld(std::ostream& out, const World& world)
    {
        out << "{\"elapsedSeconds\":" << world.elapsedSeconds
            << ",\"stageTwo\":" << (world.stageTwo ? "true" : "false")
            << ",\"saveWritable\":" << (world.saveWritable ? "true" : "false")
            << ",\"saveStatus\":";
        String(out, world.saveStatus);
        out << ",\"generation\":" << world.generation << ",\"deaths\":[" << world.deaths[0] << ','
            << world.deaths[1] << ',' << world.deaths[2] << "],\"toughness\":" << world.toughness
            << ",\"strength\":" << world.strength << ",\"raids\":[";
        for (std::size_t i = 0; i < world.raids.size(); ++i)
        {
            if (i)
            {
                out << ',';
            }
            const auto& raid = world.raids[i];
            out << "{\"kind\":";
            String(out, i == 0 ? "champion" : "calamity");
            out << ",\"active\":" << (raid.active ? "true" : "false")
                << ",\"regionX\":" << raid.regionX << ",\"regionY\":" << raid.regionY
                << ",\"cycle\":" << raid.cycle << ",\"nextInSeconds\":" << raid.nextInSeconds
                << ",\"remainingSeconds\":" << raid.remainingSeconds
                << ",\"healthFraction\":" << raid.healthFraction << '}';
        }
        out << "],\"patrols\":[";
        for (std::size_t i = 0; i < world.patrols.size(); ++i)
        {
            if (i)
            {
                out << ',';
            }
            const auto& patrol = world.patrols[i];
            out << "{\"village\":" << patrol.village << ",\"level\":" << patrol.level
                << ",\"kills\":" << patrol.kills << ",\"weapon\":" << patrol.weapon
                << ",\"active\":" << (patrol.active ? "true" : "false")
                << ",\"escorting\":" << (patrol.escorting ? "true" : "false")
                << ",\"returning\":" << (patrol.returning ? "true" : "false")
                << ",\"recovering\":" << (patrol.recovering ? "true" : "false")
                << ",\"x\":" << patrol.x << ",\"y\":" << patrol.y << ",\"health\":" << patrol.health
                << ",\"maxHealth\":" << patrol.maxHealth << '}';
        }
        const auto& logistics = world.logistics;
        out << "],\"logistics\":{\"escortVillage\":" << logistics.escortVillage
            << ",\"escortDuty\":" << logistics.escortDuty
            << ",\"repairing\":" << (logistics.repairing ? "true" : "false")
            << ",\"ambushSlot\":" << logistics.ambushSlot << ",\"enemies\":" << logistics.enemies
            << ",\"ambushRemaining\":" << logistics.ambushRemaining
            << ",\"recoverySlot\":" << logistics.recoverySlot
            << ",\"separated\":" << logistics.separated << ",\"carried\":" << logistics.carried
            << ",\"crewCarried\":" << logistics.crewCarried
            << ",\"recoveryRemaining\":" << logistics.recoveryRemaining
            << ",\"supportRequested\":" << (logistics.supportRequested ? "true" : "false")
            << ",\"crewWorking\":" << (logistics.crewWorking ? "true" : "false") << "}}";
    }

    // Immutable labels captured once on the game thread, never pointers into live society state.
    struct Labels
    {
        struct Resident
        {
            std::string id, name;
        };

        struct House
        {
            std::string id, villageId;
        };

        std::map<unsigned, Resident> residents;
        std::array<std::string, 7> villages, states;
        std::array<std::string, 3> traits, standings;
        std::vector<House> houses;
    };

    struct Snapshot
    {
        World world;
        std::shared_ptr<const Labels> labels;
        std::uint64_t sequence = 0, timestamp = 0;
        double playerX = 0, playerY = 0;
        float playerHealth = 0;
        int playerLevel = 1, kills = 0;
        unsigned farmingLessons = 0;
        bool bossAwakened = false, bossDefeated = false;
        float playerMana = 100, wardRemaining = 0;
        float dashCooldown = 0, surgeCooldown = 0, evasionRemaining = 0;
        std::array<int, 3> skillRanks{{0, 0, 0}};
        std::array<float, 3> skillCooldowns{{0, 0, 0}};
        std::size_t chunks = 0;
        std::vector<Npc> npcs;
        std::vector<Village> villages;
        std::vector<Mob> mobs;
        std::vector<Event> events;
        std::vector<Home> homes;
        std::vector<News> news;
        std::vector<Letter> letters;
        std::vector<Quest> quests;
        std::vector<NpcBond> npcBonds;
        std::vector<Market> markets;
        std::vector<Shipment> shipments;
        double resourceElapsed = 0;
        std::size_t regrowingNodes = 0;
        std::vector<Region> regions;
        std::int64_t activeRegionX = 0, activeRegionY = 0;
        std::size_t trackedRegion = 0;
        unsigned lettersSent = 0, lettersDelivered = 0, conversations = 0, migrations = 0;
    };

    inline void ResolveLabels(Snapshot& state)
    {
        if (!state.labels)
        {
            return;
        }
        const auto& labels = *state.labels;
        const auto village = [&](int id)
        {
            return id < 0 ? std::string() : labels.villages.at(static_cast<std::size_t>(id));
        };
        for (auto& npc : state.npcs)
        {
            const auto& resident = labels.residents.at(npc.sourceId);
            const auto& home = labels.houses.at(static_cast<std::size_t>(npc.sourceHome));
            npc.id = resident.id;
            npc.name = resident.name;
            npc.villageId = npc.homeVillageId = village(npc.sourceVillage);
            npc.homeId = home.id;
            npc.destinationVillageId = village(npc.sourceDestination);
            npc.locationVillageId = village(npc.sourceLocation);
            npc.mood = "CALM";
            npc.role = npc.sourceCourier ? "courier" : "resident";
            npc.trait = labels.traits.at(static_cast<std::size_t>(npc.sourceTrait));
            npc.state = labels.states.at(static_cast<std::size_t>(npc.sourceState));
            npc.playerStanding = labels.standings[npc.playerRelation <= -5  ? 0
                                                  : npc.playerRelation >= 8 ? 2
                                                                            : 1];
        }
        for (auto& home : state.homes)
        {
            const auto& definition = labels.houses.at(home.sourceHome);
            home.id = definition.id;
            home.villageId = definition.villageId;
            home.ownerId = home.sourceOwner < 0
                               ? ""
                               : labels.residents.at(static_cast<unsigned>(home.sourceOwner)).id;
            home.reservedBy =
                home.sourceReservation < 0
                    ? ""
                    : labels.residents.at(static_cast<unsigned>(home.sourceReservation)).id;
        }
    }

    inline std::string Serialize(const Snapshot& state, const std::string& session)
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::setprecision(12);
        std::size_t settlementCount = 0;
        for (const auto& village : state.villages)
        {
            if (village.kind == "camp" || village.kind == "settlement")
            {
                ++settlementCount;
            }
        }
        out << "{\"schemaVersion\":1,\"sessionId\":";
        String(out, session);
        out << ",\"sequence\":" << state.sequence << ",\"timestampMs\":" << state.timestamp
            << ",\"source\":\"game\",\"player\":{\"x\":" << state.playerX
            << ",\"y\":" << state.playerY << ",\"health\":" << state.playerHealth
            << ",\"level\":" << state.playerLevel << "},\"counts\":{\"npcs\":" << state.npcs.size()
            << ",\"mobs\":" << state.mobs.size() << ",\"villages\":" << settlementCount
            << ",\"areas\":" << state.villages.size() << ",\"loadedChunks\":" << state.chunks
            << "},\"combat\":{\"farmingLessons\":" << state.farmingLessons
            << ",\"kills\":" << state.kills
            << ",\"bossAwakened\":" << (state.bossAwakened ? "true" : "false")
            << ",\"bossDefeated\":" << (state.bossDefeated ? "true" : "false")
            << "},\"skills\":{\"mana\":" << state.playerMana
            << ",\"wardRemaining\":" << state.wardRemaining << ",\"ranks\":[" << state.skillRanks[0]
            << ',' << state.skillRanks[1] << ',' << state.skillRanks[2] << "],\"cooldowns\":["
            << state.skillCooldowns[0] << ',' << state.skillCooldowns[1] << ','
            << state.skillCooldowns[2]
            << "],\"combatArts\":{\"dashCooldown\":" << state.dashCooldown
            << ",\"surgeCooldown\":" << state.surgeCooldown
            << ",\"evasionRemaining\":" << state.evasionRemaining << "}},\"quests\":[";
        bool firstQuest = true;
        for (const auto& quest : state.quests)
        {
            if (!firstQuest)
            {
                out << ',';
            }
            firstQuest = false;
            out << "{\"id\":";
            String(out, quest.id);
            out << ",\"title\":";
            String(out, quest.title);
            out << ",\"status\":";
            String(out, quest.status);
            out << ",\"reward\":";
            String(out, quest.reward);
            out << ",\"destination\":";
            String(out, quest.destination);
            out << ",\"tracked\":" << (quest.tracked ? "true" : "false")
                << ",\"choice\":" << quest.choice << ",\"counts\":[";
            for (std::size_t i = 0; i < quest.counts.size(); ++i)
            {
                if (i)
                {
                    out << ',';
                }
                out << quest.counts[i];
            }
            out << "],\"targets\":[";
            for (std::size_t i = 0; i < quest.targets.size(); ++i)
            {
                if (i)
                {
                    out << ',';
                }
                out << quest.targets[i];
            }
            out << "]}";
        }
        out << "],\"npcs\":[";
        bool first = true;
        for (const auto& npc : state.npcs)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":";
            String(out, npc.id);
            out << ",\"villageId\":";
            String(out, npc.villageId);
            out << ",\"mood\":";
            String(out, npc.mood);
            out << ",\"trait\":";
            String(out, npc.trait);
            out << ",\"state\":";
            String(out, npc.state);
            out << ",\"name\":";
            String(out, npc.name);
            out << ",\"role\":";
            String(out, npc.role);
            out << ",\"homeId\":";
            String(out, npc.homeId);
            out << ",\"homeVillageId\":";
            String(out, npc.homeVillageId);
            out << ",\"destinationVillageId\":";
            String(out, npc.destinationVillageId);
            out << ",\"locationVillageId\":";
            String(out, npc.locationVillageId);
            out << ",\"homeX\":" << npc.homeX << ",\"homeY\":" << npc.homeY
                << ",\"knownVillages\":" << npc.knownVillages;
            out << ",\"playerRelation\":" << npc.playerRelation << ",\"playerStanding\":";
            String(out, npc.playerStanding);
            out << ",\"talkingToPlayer\":" << (npc.talkingToPlayer ? "true" : "false");
            out << ",\"chunkX\":" << npc.chunkX << ",\"chunkY\":" << npc.chunkY
                << ",\"x\":" << npc.x << ",\"y\":" << npc.y

                << ",\"waypoint\":" << npc.waypoint << '}';
        }
        out << "],\"villages\":[";
        first = true;
        for (const auto& village : state.villages)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":";
            String(out, village.id);
            out << ",\"name\":";
            String(out, village.name);
            out << ",\"kind\":";
            String(out, village.kind);
            out << ",\"classification\":\"unclassified\",\"classificationSource\":\"unset\","
                   "\"atmosphere\":";
            String(out, village.atmosphere);
            out << ",\"chunkX\":" << village.chunkX << ",\"chunkY\":" << village.chunkY
                << ",\"x\":" << village.x << ",\"y\":" << village.y << ",\"radius\":24"
                << ",\"residentCount\":" << village.residents
                << ",\"incoming\":" << village.incoming << ",\"departing\":" << village.departing
                << ",\"safety\":" << village.safety << ",\"trade\":" << village.trade
                << ",\"arcane\":" << village.arcane << ",\"npcCount\":" << village.npcCount
                << ",\"mobCount\":" << village.mobCount << ",\"houses\":" << village.houses
                << ",\"loaded\":" << (village.loaded ? "true" : "false") << '}';
        }
        out << "],\"mobs\":[";
        first = true;
        for (const auto& mob : state.mobs)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":" << mob.id << ",\"x\":" << mob.x << ",\"y\":" << mob.y
                << ",\"health\":" << mob.health << ",\"maxHealth\":" << mob.maxHealth
                << ",\"boss\":" << (mob.boss ? "true" : "false") << ",\"state\":";
            String(out, mob.state);
            out << ",\"source\":";
            String(out, mob.source);
            out << ",\"worldBoss\":" << mob.worldBoss;
            out << '}';
        }
        out << "],\"events\":[";
        first = true;
        for (const auto& event : state.events)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":\"game/" << event.id << "\",\"timestampMs\":" << event.timestamp
                << ",\"status\":";
            String(out, event.status);
            out << ",\"source\":\"game\",\"type\":";
            String(out, event.type);
            out << ",\"message\":";
            String(out, event.message);
            out << ",\"villageId\":";
            String(out, event.villageId);
            out << ",\"subjectId\":";
            String(out, event.subjectId);
            out << '}';
        }
        out << "],\"communication\":{\"lettersSent\":" << state.lettersSent
            << ",\"lettersDelivered\":" << state.lettersDelivered
            << ",\"conversations\":" << state.conversations
            << ",\"migrations\":" << state.migrations << "},\"homes\":[";
        first = true;
        for (const auto& home : state.homes)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"id\":";
            String(out, home.id);
            out << ",\"villageId\":";
            String(out, home.villageId);
            out << ",\"ownerId\":";
            String(out, home.ownerId);
            out << ",\"reservedBy\":";
            String(out, home.reservedBy);
            out << ",\"x\":" << home.x << ",\"y\":" << home.y << '}';
        }
        out << "],\"villageNews\":[";
        first = true;
        for (const auto& news : state.news)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"knownByVillageId\":";
            String(out, news.knownByVillageId);
            out << ",\"originVillageId\":";
            String(out, news.originVillageId);
            out << ",\"headline\":";
            String(out, news.headline);
            out << ",\"version\":" << news.version << ",\"status\":";
            String(out, news.rumor ? "unverified" : "confirmed");
            out << '}';
        }
        out << "],\"letters\":[";
        first = true;
        for (const auto& letter : state.letters)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"courierId\":";
            String(out, letter.courierId);
            out << ",\"fromVillageId\":";
            String(out, letter.fromVillageId);
            out << ",\"toVillageId\":";
            String(out, letter.toVillageId);
            out << ",\"x\":" << letter.x << ",\"y\":" << letter.y
                << ",\"returning\":" << (letter.returning ? "true" : "false")
                << ",\"reportVersions\":[";
            for (std::size_t i = 0; i < letter.reportVersions.size(); ++i)
            {
                if (i)
                {
                    out << ',';
                }
                out << letter.reportVersions[i];
            }
            out << "]}";
        }
        out << "],\"npcBonds\":[";
        first = true;
        for (const auto& bond : state.npcBonds)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"firstId\":";
            String(out, bond.firstId);
            out << ",\"secondId\":";
            String(out, bond.secondId);
            out << ",\"affinity\":" << bond.affinity << ",\"meetings\":" << bond.meetings
                << ",\"reconciled\":" << (bond.reconciled ? "true" : "false") << '}';
        }
        out << "],\"markets\":[";
        first = true;
        for (const auto& market : state.markets)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"villageId\":";
            String(out, market.villageId);
            out << ",\"specialty\":";
            String(out, market.specialty);
            out << ",\"nextCycle\":" << market.nextCycle
                << ",\"cooperating\":" << (market.cooperating ? "true" : "false");
            const auto values = [&](const char* name, const std::array<unsigned, 3>& data)
            {
                out << ",\"" << name << "\":[" << data[0] << ',' << data[1] << ',' << data[2]
                    << ']';
            };
            values("stock", market.stock);
            values("capacity", market.capacity);
            values("buy", market.buy);
            values("sell", market.sell);
            values("produced", market.produced);
            values("consumed", market.consumed);
            out << '}';
        }
        out << "],\"shipments\":[";
        first = true;
        for (const auto& cargo : state.shipments)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"courierId\":";
            String(out, cargo.courierId);
            out << ",\"fromVillageId\":";
            String(out, cargo.fromVillageId);
            out << ",\"toVillageId\":";
            String(out, cargo.toVillageId);
            out << ",\"item\":";
            String(out, cargo.item);
            out << ",\"quantity\":" << cargo.quantity << ",\"separated\":" << cargo.separated
                << ",\"returning\":" << (cargo.returning ? "true" : "false") << '}';
        }
        out << "],\"resourceRegrowth\":{\"elapsed\":" << state.resourceElapsed
            << ",\"activeCooldowns\":" << state.regrowingNodes
            << "},\"exploration\":{\"activeX\":" << state.activeRegionX
            << ",\"activeY\":" << state.activeRegionY << ",\"tracked\":" << state.trackedRegion
            << ",\"regions\":[";
        first = true;
        for (const auto& region : state.regions)
        {
            if (!first)
            {
                out << ',';
            }
            first = false;
            out << "{\"x\":" << region.x << ",\"y\":" << region.y << ",\"visits\":" << region.visits
                << ",\"bosses\":" << region.bosses << ",\"phase\":" << region.phase
                << ",\"eventKind\":" << region.eventKind
                << ",\"destination\":" << region.destination
                << ",\"counted\":" << (region.counted ? "true" : "false") << '}';
        }
        out << "]},\"world\":";
        WriteWorld(out, state.world);
        out << '}';
        return out.str();
    }

    class Publisher
    {
    public:

        ~Publisher()
        {
            Stop();
        }

        void Record(const std::string& type, const std::string& message,
                    const std::string& village = "", const std::string& subject = "",
                    const std::string& status = "confirmed")
        {
            events.push_back(
                {++eventId, NowMilliseconds(), type, message, village, subject, status});
            if (events.size() > 256)
            {
                events.pop_front();
            }
        }

        bool Due()
        {
            const auto now = std::chrono::steady_clock::now();
            if (now < nextPublish)
            {
                return false;
            }
            nextPublish = now + std::chrono::seconds(1);
            return true;
        }

        void Submit(Snapshot state)
        {
            if (!started)
            {
                directory = RenderArtifactDirectory(L"Monitoring");
                if (directory.empty())
                {
                    if (!reportedError)
                    {
                        std::cerr << "[Monitor] Cannot create output directory.\n";
                    }
                    reportedError = true;
                    return;
                }
                session =
                    std::to_string(NowMilliseconds()) + "-" + std::to_string(GetCurrentProcessId());
                try
                {
                    worker = std::thread(
                        [this]()
                        {
                            WriteLoop();
                        });
                }
                catch (const std::exception& e)
                {
                    if (!reportedError)
                    {
                        std::cerr << "[Monitor] " << e.what() << '\n';
                    }
                    reportedError = true;
                    return;
                }
                started = true;
                std::wcerr << L"[Monitor] JSON: " << directory << L"\\snapshot.json\n";
            }
            state.sequence = ++sequence;
            state.timestamp = NowMilliseconds();
            state.events.assign(events.begin(), events.end());
            auto next = std::make_unique<Snapshot>(std::move(state));
            {
                std::lock_guard<std::mutex> guard(mutex);
                pending.swap(next);
            }
            wake.notify_one();
        }

        void Stop()
        {
            {
                std::lock_guard<std::mutex> guard(mutex);
                stopping = true;
            }
            wake.notify_one();
            if (worker.joinable())
            {
                worker.join();
            }
        }

    private:

        std::deque<Event> events;
        std::uint64_t eventId = 0, sequence = 0;
        std::chrono::steady_clock::time_point nextPublish;
        std::wstring directory;
        std::string session;
        bool started = false, reportedError = false, stopping = false;
        std::mutex mutex;
        std::condition_variable wake;
        std::unique_ptr<Snapshot> pending;
        std::thread worker;

        void WriteLoop()
        {
            bool failed = false;
            for (;;)
            {
                std::unique_ptr<Snapshot> state;
                {
                    std::unique_lock<std::mutex> guard(mutex);
                    wake.wait(guard,
                              [this]()
                              {
                                  return stopping || pending != nullptr;
                              });
                    if (!pending && stopping)
                    {
                        return;
                    }
                    state = std::move(pending);
                }
                try
                {
                    ResolveLabels(*state);
                    const auto json = Serialize(*state, session);
                    const auto destination = directory + L"\\snapshot.json";
                    const auto temporary =
                        destination + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
                    std::ofstream file(temporary.c_str(), std::ios::binary | std::ios::trunc);
                    file.write(json.data(), static_cast<std::streamsize>(json.size()));
                    file.close();
                    const bool ok = file && MoveFileExW(temporary.c_str(), destination.c_str(),
                                                        MOVEFILE_REPLACE_EXISTING);
                    if (!ok)
                    {
                        DeleteFileW(temporary.c_str());
                        if (!failed)
                        {
                            std::cerr
                                << "[Monitor] Snapshot write failed; retrying on next snapshot.\n";
                        }
                        failed = true;
                    }
                    else
                    {
                        failed = false;
                    }
                }
                catch (const std::exception& e)
                {
                    if (!failed)
                    {
                        std::cerr << "[Monitor] Serialization failed: " << e.what() << '\n';
                    }
                    failed = true;
                }
            }
        }
    };
} // namespace Monitoring
