#pragma once

#include "LevelOneMap.h"
#include "NpcBonds.h"
#include "WorldEnvironment.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <initializer_list>
#include <map>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// Persistent domain model. Actors only present nearby residents; simulation and
// information delivery continue independently of the loaded terrain chunks.
class VillageSociety
{
public:

    static constexpr int VillageCount = WorldStories::VillageCount;
    static constexpr int InitialPopulation = WorldStories::InitialPopulation;
    static constexpr int LotsPerVillage = 60;
    static constexpr int BaseResidentCount = VillageCount * InitialPopulation;
    static constexpr int WardResidentCount = 24;
    static constexpr int TotalResidentCount = BaseResidentCount + WardResidentCount;
    static constexpr int MaxLots = LotsPerVillage + LevelOneMap::WardLots;
    static constexpr int HalfSize = 24;
    static constexpr double WalkSpeed = 3.5;
    static constexpr double RunSpeed = 7.0;
    static constexpr int StreetY = WorldStories::StreetY;
    static constexpr int CenterSpacing = WorldStories::CenterSpacing;

    struct Position
    {
        double x = 0, y = 0;
    };

    enum class State
    {
        Home,
        ToSquare,
        Square,
        ToHome,
        CourierOut,
        CourierBack,
        Migrating
    };

    enum class Terrain
    {
        Natural,
        Ground,
        Road,
        House,
        PostOffice
    };

    enum class Rest
    {
        None,
        Night,
        Rain
    };

    struct News
    {
        unsigned version = 0;
        int safety = 50, trade = 50, arcane = 50;
        int topic = 0;
        bool rumor = false;
        unsigned questChoice = 0; // Confirmed history survives newer, possibly rumored headlines.
    };

    using Knowledge = std::array<News, VillageCount>;

    struct Resident
    {
        unsigned id = 0;
        int village = 0, lot = 0, personality = 0;
        bool courier = false;
        Position position;
        State state = State::Home;
        double wait = 0, decision = 0;
        int destination = -1, reservedLot = -1;
        std::vector<Position> route;
        std::size_t waypoint = 0;
        Knowledge known, letter;
    };

    struct Event
    {
        std::string type, message;
        int village = 0;
        int resident = -1;
        bool rumor = false;
    };

    bool initialized = false;
    std::vector<Resident> residents;
    std::array<Knowledge, VillageCount> boards;
    NpcBonds bonds;
    unsigned lettersSent = 0, lettersDelivered = 0, conversations = 0, migrations = 0;

    const Resident* FindResident(unsigned id) const
    {
        if (id < residents.size() && residents[id].id == id)
        {
            return &residents[id];
        }
        const auto found = std::find_if(residents.begin(), residents.end(),
                                        [id](const Resident& resident)
                                        {
                                            return resident.id == id;
                                        });
        return found == residents.end() ? nullptr : &*found;
    }

    bool HoldDialogue(unsigned id)
    {
        if (!FindResident(id))
        {
            return false;
        }
        dialogueResident = static_cast<int>(id);
        return true;
    }

    void ReleaseDialogue()
    {
        dialogueResident = -1;
    }

    bool InPlayerDialogue(unsigned id) const
    {
        return dialogueResident >= 0 && id == static_cast<unsigned>(dialogueResident);
    }

    // Derived each social frame from the bounded, saved road incident. Never serialized here.
    void HoldRoadCourier(int id)
    {
        roadCourier = id;
    }

    static Position Center(int village)
    {
        return {WorldStories::CenterX(village), static_cast<double>(StreetY)};
    }

    static const char* Name(int village)
    {
        static const char* names[VillageCount] = {"잿빛 마을",     "청동 상단", "달그늘 마을",
                                                  "고요한 안식처", "갈대 마을", "붉은 나루",
                                                  "별빛 마을"};
        return village >= 0 && village < VillageCount ? names[village] : "마을 밖";
    }

    static std::string Id(int village)
    {
        return village >= 0 && village < VillageCount ? "village/" + std::to_string(village) : "";
    }

    static std::string ResidentId(unsigned id)
    {
        return "resident/" + std::to_string(id);
    }

    static std::string ResidentName(const Resident& resident)
    {
        const auto* story = WorldStories::ForResident(resident.id);
        if (story)
        {
            return resident.id == story->giver ? story->giverName : story->partnerName;
        }
        return "주민 " + std::to_string(resident.id + 1);
    }

    static std::string HomeId(int village, int lot)
    {
        return Id(village) + "/home/" + std::to_string(lot);
    }

    static const char* Personality(int value)
    {
        return value == 0 ? "안정 추구" : (value == 1 ? "상업 지향" : "주술 탐구");
    }

    static const char* StateCode(State state)
    {
        static const char* codes[] = {"at_home",        "to_square",         "socializing",
                                      "returning_home", "delivering_letter", "courier_return",
                                      "migrating"};
        return codes[static_cast<int>(state)];
    }

    static const char* StateLabel(State state)
    {
        static const char* labels[] = {"집에서 휴식", "광장으로 이동", "광장에서 교류",
                                       "귀가 중",     "편지 배달 중",  "우편 배달 후 귀환",
                                       "이사 중"};
        return labels[static_cast<int>(state)];
    }

    static Position House(int village, int lot)
    {
        if (village == 0 && lot >= LotsPerVillage)
        {
            const int ward = lot - LotsPerVillage;
            return {static_cast<double>(LevelOneMap::WardHouseX(ward)),
                    static_cast<double>(LevelOneMap::WardHouseY(ward))};
        }
        const auto center = Center(village);
        const int row = lot / 10;
        const int offsetY = row < 3 ? -18 + row * 6 : 6 + (row - 3) * 6;
        return {center.x - 18 + (lot % 10) * 4, center.y + offsetY};
    }

    static int LotCount(int village)
    {
        return village == 0 ? MaxLots : LotsPerVillage;
    }

    static int HomeOffset(int village)
    {
        return village * LotsPerVillage + (village > 0 ? LevelOneMap::WardLots : 0);
    }

    static Position SquareSpot(int village, int lot)
    {
        if (village == 0 && lot >= LotsPerVillage)
        {
            const int ward = lot - LotsPerVillage;
            if (ward < LevelOneMap::EastWardLots)
            {
                const int row = ward / 7;
                const double rows[] = {8.0, 9.25, 13.45};
                return {41.2 + (ward % 7) * 1.25 + (row == 1 ? .3 : 0), rows[row]};
            }
            return {19.0 + (ward - LevelOneMap::EastWardLots) * 1.8, 31.5};
        }
        if (village == 0 && lot > 0 && lot % 8 == 0)
        {
            const int visitor = lot / 8 - 1;
            if (visitor >= 4)
            {
                return {23.5 + (visitor - 4) * 2.4, 12};
            }
            return {6.2 + (visitor % 4) * 1.2, 8.7 + (visitor / 4) * 1.25};
        }
        const int column = lot % 15;
        const double x = column < 8 ? -3.0 - column * 1.12 : 3.0 + (column - 8) * 1.12;
        const double rows[] = {-3.35, -2.15, 2.15, 3.35};
        const int row = lot / 15;
        return {Center(village).x + x + (row == 0 || row == 3 ? .56 : 0), StreetY + rows[row]};
    }

    static Position PostOffice(int village)
    {
        return {WorldStories::PostX(village), StreetY - 3.0};
    }

    static std::array<Position, 4> EscortRoad(int source, int destination)
    {
        const auto start = PostStop(source), end = PostStop(destination);
        const double lane = TravelLane(source, destination);
        return {{start, {start.x, lane}, {end.x, lane}, end}};
    }

    static int At(double x, double y)
    {
        if (LevelOneMap::IsVillage(x, y) ||
            (std::abs(x - LevelOneMap::PlazaX) < 1.5 && y >= -6.5 && y < -.5))
        {
            return 0;
        }
        for (int i = 0; i < VillageCount; ++i)
        {
            const auto center = Center(i);
            if (std::abs(x - center.x) <= HalfSize && std::abs(y - center.y) <= HalfSize)
            {
                return i;
            }
        }
        return -1;
    }

    static int LotAt(int village, double x, double y)
    {
        const auto center = Center(village);
        const int col = static_cast<int>(std::round((x - center.x + 18) / 4));
        if (col < 0 || col >= 10 || std::abs(x - (center.x - 18 + col * 4)) > .01)
        {
            return -1;
        }
        for (int row = 0; row < 6; ++row)
        {
            const int lot = row * 10 + col;
            if (std::abs(y - House(village, lot).y) < .01)
            {
                return lot;
            }
        }
        return -1;
    }

    static Terrain Tile(std::int64_t x, std::int64_t y)
    {
        if (LevelOneMap::IsVillage(static_cast<double>(x), static_cast<double>(y)))
        {
            return Terrain::Natural; // The starter district's authored tiles own this area.
        }
        const int village = At(static_cast<double>(x), static_cast<double>(y));
        if (village >= 0)
        {
            const auto center = Center(village);
            if (LotAt(village, static_cast<double>(x), static_cast<double>(y)) >= 0)
            {
                return Terrain::House;
            }
            if (x == static_cast<std::int64_t>(PostOffice(village).x) && y == StreetY - 3)
            {
                return Terrain::PostOffice;
            }
            if (std::abs(x - center.x) <= 1 || std::abs(y - StreetY) <= 1)
            {
                return Terrain::Road;
            }
            for (int row = 0; row < 6; ++row)
            {
                if (y == static_cast<std::int64_t>(House(village, row * 10).y) + 2)
                {
                    return Terrain::Road;
                }
            }
            return Terrain::Ground;
        }
        // Continuous three-tile road and a link to the level-one camp.
        if ((x >= Center(0).x - HalfSize && x <= Center(VillageCount - 1).x + HalfSize &&
             std::abs(y - StreetY) <= 1) ||
            (x >= 7 && x <= 9 && y >= StreetY && y <= 11))
        {
            return Terrain::Road;
        }
        return Terrain::Natural;
    }

    int Reserved(int village) const
    {
        int count = 0;
        for (const auto& resident : residents)
        {
            count += resident.state == State::Migrating && resident.destination == village;
        }
        return count;
    }

    int Owner(int village, int lot) const
    {
        for (std::size_t i = 0; i < residents.size(); ++i)
        {
            if (residents[i].village == village && residents[i].lot == lot)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    int Departing(int village) const
    {
        int count = 0;
        for (const auto& resident : residents)
        {
            count += resident.village == village && resident.state == State::Migrating;
        }
        return count;
    }

    int ReservationOwner(int village, int lot) const
    {
        for (std::size_t i = 0; i < residents.size(); ++i)
        {
            const auto& resident = residents[i];
            if (resident.state == State::Migrating && resident.destination == village &&
                resident.reservedLot == lot)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    static int KnownVillages(const Resident& resident)
    {
        int count = 0;
        for (const auto& news : resident.known)
        {
            count += news.version != 0;
        }
        return count;
    }

    static std::string Headline(const News& news)
    {
        if (news.topic == 3)
        {
            return std::string("여행자가 영혼핵으로 주민의 치료를 도왔다는 소식") +
                   (news.rumor ? " (미확인 소문)" : " (확인된 소식)");
        }
        if (news.topic == 4)
        {
            return std::string("여행자가 의뢰의 영혼핵으로 자신의 힘을 택했다는 소식") +
                   (news.rumor ? " (미확인 소문)" : " (확인된 소식)");
        }
        const std::string topic =
            news.topic == 0   ? "길의 안전 소식 / 안전 " + std::to_string(news.safety)
            : news.topic == 1 ? "시장과 일자리 소식 / 교역 " + std::to_string(news.trade)
                              : "주술 연구 소식 / 주술 " + std::to_string(news.arcane);
        return topic + (news.rumor ? " (미확인 소문)" : " (확인된 소식)");
    }

    void Initialize()
    {
        if (initialized)
        {
            return;
        }
        static const int profiles[VillageCount][3] = {{78, 45, 25}, {42, 88, 20}, {30, 38, 92},
                                                      {90, 30, 32}, {55, 67, 62}, {36, 78, 74},
                                                      {72, 52, 84}};
        for (int village = 0; village < VillageCount; ++village)
        {
            boards[village][village] = {
                ++newsVersion, profiles[village][0], profiles[village][1], profiles[village][2], 0,
                false};
            for (int i = 0; i < InitialPopulation; ++i)
            {
                Resident resident;
                resident.id = static_cast<unsigned>(residents.size());
                resident.village = village;
                resident.lot = i + i / 5; // Spread the ten vacancies across the neighborhood.
                resident.personality = static_cast<int>(resident.id % 3);
                resident.courier = i < 2;
                const auto house = House(village, resident.lot);
                resident.position = {house.x, house.y + 1.2};
                resident.wait = (resident.id * 37u % 97u) * .25;
                resident.decision = 20 + i;
                resident.known[village] = boards[village][village];
                const auto spot = SquareSpot(village, resident.lot);
                if (spot.y >= 0)
                {
                    resident.position = spot;
                    resident.state = State::Square;
                    resident.wait = 18 + i % 12;
                }
                residents.push_back(std::move(resident));
            }
        }
        AppendWardResidents();
        bonds.Initialize();
        initialized = true;
    }

    void PlayerQuestOutcome(bool helped)
    {
        Initialize();
        auto& news = boards[0][0];
        news.version = ++newsVersion;
        news.topic = helped ? 3 : 4;
        news.rumor = false;
        news.questChoice = helped ? 1u : 2u;
        news.safety = (std::max)(0, (std::min)(100, news.safety + (helped ? 5 : -2)));
        news.arcane = (std::min)(100, news.arcane + (helped ? 2 : 4));
        for (auto& resident : residents)
        {
            if (resident.id == 2)
            {
                resident.known[0] = news;
                break;
            }
        }
        events.push_back(
            {"village_news", std::string(Name(0)) + ": " + Headline(news), 0, -1, false});
    }

    bool RestorePlayerQuestMemory(unsigned choice)
    {
        if (!initialized || choice < 1 || choice > 2 || boards[0][0].questChoice == choice)
        {
            return false;
        }
        // Migrate old saves at the source only. Distant NPCs still need a letter or conversation.
        auto& news = boards[0][0];
        news.questChoice = choice;
        news.version = ++newsVersion;
        for (auto& resident : residents)
        {
            if (resident.id == 2)
            {
                resident.known[0] = news;
                break;
            }
        }
        return true;
    }

    Rest RestReason(const Resident& resident) const
    {
        if (!environmentReady || resident.courier || resident.state == State::Migrating)
        {
            return Rest::None;
        }
        if (rainShelter[resident.village])
        {
            return Rest::Rain;
        }
        const int offset = static_cast<int>(resident.id % 4) * 15;
        return minuteOfDay >= 21 * 60 + offset || minuteOfDay < 6 * 60 + offset ? Rest::Night
                                                                                : Rest::None;
    }

    const char* ActivityLabel(const Resident& resident) const
    {
        const auto rest = RestReason(resident);
        if (rest != Rest::None)
        {
            if (resident.state == State::Home)
            {
                return rest == Rest::Rain ? "집 앞에서 비 피하기" : "집에서 야간 휴식";
            }
            if (resident.state == State::ToHome)
            {
                return rest == Rest::Rain ? "비를 피해 귀가 중" : "밤이 되어 귀가 중";
            }
            return "광장 경유 후 귀가";
        }
        return StateLabel(resident.state);
    }

    std::string RoutineDescription(const Resident& resident) const
    {
        const auto home = House(resident.village, resident.lot);
        std::string result = std::string(ActivityLabel(resident)) + ". 배정된 집은 " +
                             Name(resident.village) + " " + std::to_string(resident.lot + 1) +
                             "번 (" + std::to_string(static_cast<int>(home.x)) + "," +
                             std::to_string(static_cast<int>(home.y)) + ")입니다. ";
        if (resident.courier)
        {
            return result + "우편과 공동 물자는 시간과 날씨에 관계없이 운송합니다.";
        }
        const std::string minute = std::to_string(100 + (resident.id % 4) * 15).substr(1);
        return result + "평소 21:" + minute + "부터 06:" + minute +
               "까지 쉬어요. 강한 비에는 귀가합니다. 낮에 비가 잦아들면 다시 광장에 나와요. "
               "쉬는 동안에는 집 앞에서 E로 대화할 수 있어요.";
    }

    void Update(float dt, double worldElapsed)
    {
        if (!initialized || !std::isfinite(dt) || dt <= 0)
        {
            return;
        }
        RefreshEnvironment(worldElapsed);
        bonds.Advance(dt);
        // Advance paths at frame cadence. Social decisions stay on their fixed clock.
        double remaining = dt;
        while (remaining > 0)
        {
            const double slice = (std::min)(remaining, .25 - accumulator);
            AdvanceResidents(slice);
            remaining -= slice;
            accumulator += slice;
            if (accumulator >= .25 - 1e-9)
            {
                accumulator = 0;
                Step(.25);
            }
        }
    }

    std::vector<Event> TakeEvents()
    {
        std::vector<Event> result;
        result.swap(events);
        return result;
    }

    void Write(std::ostream& out) const
    {
        out << "VILLAGES_V5 " << newsVersion << ' ' << newsCursor << ' ' << accumulator << ' '
            << newsTimer << ' ' << gossipTimer << ' ' << lettersSent << ' ' << lettersDelivered
            << ' ' << conversations << ' ' << migrations << '\n';
        for (const auto& board : boards)
        {
            WriteKnowledge(out, board);
        }
        out << residents.size() << '\n';
        for (const auto& resident : residents)
        {
            out << resident.id << ' ' << resident.village << ' ' << resident.lot << ' '
                << resident.personality << ' ' << resident.courier << ' ' << resident.position.x
                << ' ' << resident.position.y << ' ' << static_cast<int>(resident.state) << ' '
                << resident.wait << ' ' << resident.decision << ' ' << resident.destination << ' '
                << resident.reservedLot << ' ' << resident.waypoint << ' ' << resident.route.size()
                << '\n';
            for (const auto& point : resident.route)
            {
                out << point.x << ' ' << point.y << '\n';
            }
            WriteKnowledge(out, resident.known);
            WriteKnowledge(out, resident.letter);
        }
        bonds.Write(out);
    }

    bool Read(std::istream& in)
    {
        VillageSociety loaded;
        std::string marker;
        if (!(in >> marker >> loaded.newsVersion >> loaded.newsCursor >> loaded.accumulator >>
              loaded.newsTimer >> loaded.gossipTimer >> loaded.lettersSent >>
              loaded.lettersDelivered >> loaded.conversations >> loaded.migrations) ||
            (marker != "VILLAGES_V1" && marker != "VILLAGES_V2" && marker != "VILLAGES_V3" &&
             marker != "VILLAGES_V4" && marker != "VILLAGES_V5") ||
            loaded.newsVersion < VillageCount || !Timer(loaded.accumulator, .25) ||
            !Timer(loaded.newsTimer, 30) || !Timer(loaded.gossipTimer, 3) ||
            loaded.lettersDelivered > loaded.lettersSent)
        {
            return false;
        }
        const bool hasQuestMemory = marker == "VILLAGES_V4" || marker == "VILLAGES_V5";
        for (int village = 0; village < VillageCount; ++village)
        {
            if (!ReadKnowledge(in, loaded.boards[village], loaded.newsVersion, hasQuestMemory) ||
                loaded.boards[village][village].version == 0)
            {
                return false;
            }
        }
        std::size_t count = 0;
        const bool oldDistrict = marker == "VILLAGES_V1";
        if (!(in >> count) ||
            count != static_cast<std::size_t>(oldDistrict ? BaseResidentCount : TotalResidentCount))
        {
            return false;
        }
        std::array<std::array<bool, MaxLots>, VillageCount> owned = {}, reserved = {};
        loaded.residents.resize(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            auto& resident = loaded.residents[i];
            int state = 0;
            std::size_t routeCount = 0;
            const bool ward = i >= static_cast<std::size_t>(BaseResidentCount);
            if (!(in >> resident.id >> resident.village >> resident.lot >> resident.personality >>
                  resident.courier >> resident.position.x >> resident.position.y >> state >>
                  resident.wait >> resident.decision >> resident.destination >>
                  resident.reservedLot >> resident.waypoint >> routeCount) ||
                resident.id != i || resident.village < 0 || resident.village >= VillageCount ||
                resident.lot < 0 || resident.lot >= LotCount(resident.village) ||
                (ward ? resident.village != 0 ||
                            resident.lot != WardLot(static_cast<int>(i) - BaseResidentCount) ||
                            resident.courier || state == static_cast<int>(State::Migrating)
                      : resident.lot >= LotsPerVillage) ||
                resident.personality < 0 || resident.personality > 2 || state < 0 ||
                state > static_cast<int>(State::Migrating) || !ValidPosition(resident.position) ||
                !Timer(resident.wait, 300) || !Timer(resident.decision, 300) ||
                resident.destination < -1 || resident.destination >= VillageCount ||
                routeCount > 8 || resident.waypoint > routeCount ||
                owned[resident.village][resident.lot])
            {
                return false;
            }
            resident.state = static_cast<State>(state);
            owned[resident.village][resident.lot] = true;
            if (resident.state == State::Migrating)
            {
                if (resident.courier || resident.destination < 0 ||
                    resident.destination == resident.village || resident.reservedLot < 0 ||
                    resident.reservedLot >= LotsPerVillage ||
                    reserved[resident.destination][resident.reservedLot])
                {
                    return false;
                }
                reserved[resident.destination][resident.reservedLot] = true;
            }
            else if (resident.reservedLot != -1 ||
                     ((resident.state == State::CourierOut ||
                       resident.state == State::CourierBack) &&
                      (!resident.courier || resident.destination < 0 ||
                       resident.destination == resident.village)))
            {
                return false;
            }
            const bool moving = resident.state != State::Home && resident.state != State::Square;
            if (moving && (routeCount == 0 || resident.waypoint >= routeCount))
            {
                return false;
            }
            resident.route.resize(routeCount);
            for (auto& point : resident.route)
            {
                if (!(in >> point.x >> point.y) || !ValidPosition(point))
                {
                    return false;
                }
            }
            if (!ReadKnowledge(in, resident.known, loaded.newsVersion, hasQuestMemory) ||
                !ReadKnowledge(in, resident.letter, loaded.newsVersion, hasQuestMemory))
            {
                return false;
            }
        }
        for (int village = 0; village < VillageCount; ++village)
        {
            const int population = loaded.MigrationPopulation(village);
            if (population < 45 || population > 55 || population - loaded.Departing(village) < 45 ||
                population + loaded.Reserved(village) > 55)
            {
                return false;
            }
            for (int lot = 0; lot < LotCount(village); ++lot)
            {
                if (owned[village][lot] && reserved[village][lot])
                {
                    return false;
                }
            }
        }
        loaded.initialized = true;
        for (auto& resident : loaded.residents)
        {
            if (resident.state == State::Square)
            {
                RejoinSquare(resident);
            }
        }
        if (oldDistrict)
        {
            loaded.AppendWardResidents();
        }
        if (marker == "VILLAGES_V5")
        {
            if (!loaded.bonds.Read(in, loaded.residents.size()))
            {
                return false;
            }
        }
        else
        {
            loaded.bonds.Initialize();
        }
        *this = std::move(loaded);
        return true;
    }

private:

    unsigned newsVersion = 0, newsCursor = 0;
    double accumulator = 0, newsTimer = 0, gossipTimer = 0;
    std::vector<Event> events;
    int dialogueResident = -1; // Transient: loading never leaves a resident held by a closed menu.
    int roadCourier = -1;
    // Derived cache only: existing state/route fields remain the entire saved routine.
    bool environmentReady = false;
    double environmentSecond = -1;
    int minuteOfDay = 8 * 60;
    std::array<bool, VillageCount> rainShelter = {};

    void RefreshEnvironment(double elapsed)
    {
        if (!std::isfinite(elapsed) || elapsed < 0)
        {
            return;
        }
        const double second = std::floor(elapsed);
        if (environmentReady && second == environmentSecond)
        {
            return;
        }
        environmentSecond = second;
        const bool wasNight = minuteOfDay >= 21 * 60 || minuteOfDay < 6 * 60;
        for (int village = 0; village < VillageCount; ++village)
        {
            const auto center = Center(village);
            const auto weather = WorldEnvironment::Evaluate(second, center.x, center.y, false);
            minuteOfDay = weather.hour * 60 + weather.minute;
            // A history-free threshold gives the same decision after reloading a save.
            const bool shelter = weather.rain >= .55f;
            if (environmentReady && shelter != rainShelter[village])
            {
                events.push_back(
                    {"village_routine",
                     std::string(Name(village)) +
                         (shelter ? ": 비가 거세져 주민들이 집으로 돌아갑니다."
                                  : ": 비가 잦아들었습니다. 낮에는 광장 일과를 재개합니다."),
                     village, -1, false});
            }
            rainShelter[village] = shelter;
        }
        const bool night = minuteOfDay >= 21 * 60 || minuteOfDay < 6 * 60;
        if (environmentReady && night != wasNight)
        {
            for (int village = 0; village < VillageCount; ++village)
            {
                events.push_back(
                    {"village_routine",
                     std::string(Name(village)) +
                         (night ? ": 밤이 되어 주민들이 차례로 귀가합니다."
                                : ": 아침입니다. 비가 없으면 주민들이 광장으로 나옵니다."),
                     village, -1, false});
            }
        }
        environmentReady = true;
    }

    static int WardLot(int index)
    {
        return LotsPerVillage + index + index / 4;
    }

    void AppendWardResidents()
    {
        residents.reserve(TotalResidentCount);
        for (int i = 0; i < WardResidentCount; ++i)
        {
            Resident resident;
            resident.id = static_cast<unsigned>(residents.size());
            resident.lot = WardLot(i);
            resident.personality = i % 3;
            const auto house = House(0, resident.lot);
            resident.position = {house.x, house.y + 1.2};
            resident.wait = 2 + (i * 7 % 23);
            resident.known[0] = boards[0][0];
            if (i % 3 == 0)
            {
                resident.position = SquareSpot(0, resident.lot);
                resident.state = State::Square;
                resident.wait += 9;
            }
            residents.push_back(std::move(resident));
        }
    }

    int MigrationPopulation(int village) const
    {
        return static_cast<int>(std::count_if(residents.begin(), residents.end(),
                                              [village](const Resident& resident)
                                              {
                                                  return resident.village == village &&
                                                         resident.lot < LotsPerVillage;
                                              }));
    }

    static bool Timer(double value, double maximum)
    {
        return std::isfinite(value) && value >= 0 && value <= maximum;
    }

    static bool ValidPosition(Position position)
    {
        if (!std::isfinite(position.x) || !std::isfinite(position.y))
        {
            return false;
        }
        return (At(position.x, position.y) == 0 && position.y > StreetY + HalfSize) ||
               (position.x >= Center(0).x - HalfSize &&
                position.x <= Center(VillageCount - 1).x + HalfSize &&
                position.y >= StreetY - HalfSize && position.y <= StreetY + HalfSize);
    }

    static void WriteKnowledge(std::ostream& out, const Knowledge& knowledge)
    {
        for (const auto& news : knowledge)
        {
            out << news.version << ' ' << news.safety << ' ' << news.trade << ' ' << news.arcane
                << ' ' << news.topic << ' ' << news.rumor << ' ' << news.questChoice << '\n';
        }
    }

    static bool ReadKnowledge(std::istream& in, Knowledge& knowledge, unsigned version,
                              bool hasQuestMemory)
    {
        for (std::size_t i = 0; i < knowledge.size(); ++i)
        {
            auto& news = knowledge[i];
            if (!(in >> news.version >> news.safety >> news.trade >> news.arcane >> news.topic >>
                  news.rumor) ||
                news.version > version || news.safety < 0 || news.safety > 100 || news.trade < 0 ||
                news.trade > 100 || news.arcane < 0 || news.arcane > 100 || news.topic < 0 ||
                news.topic > 4)
            {
                return false;
            }
            if (hasQuestMemory)
            {
                if (!(in >> news.questChoice))
                {
                    return false;
                }
            }
            else if (i == 0 && news.version && !news.rumor)
            {
                news.questChoice = news.topic == 3 ? 1u : news.topic == 4 ? 2u : 0u;
            }
            if (news.questChoice > 2 || (news.questChoice && (i != 0 || !news.version)) ||
                (hasQuestMemory && news.topic >= 3 &&
                 (i != 0 || news.rumor ||
                  news.questChoice != static_cast<unsigned>(news.topic - 2))))
            {
                return false;
            }
        }
        return true;
    }

    static bool Merge(Knowledge& target, const Knowledge& source)
    {
        bool changed = false;
        for (int i = 0; i < VillageCount; ++i)
        {
            const unsigned remembered =
                target[i].questChoice ? target[i].questChoice : source[i].questChoice;
            if (source[i].version > target[i].version)
            {
                target[i] = source[i];
                changed = true;
            }
            if (remembered && !target[i].questChoice)
            {
                // History can arrive in an older sealed letter than the latest headline.
                target[i].questChoice = remembered;
                changed = true;
            }
        }
        return changed;
    }

    struct MigrationCensus
    {
        std::array<int, VillageCount> population = {}, departing = {}, incoming = {};
        std::array<std::array<bool, LotsPerVillage>, VillageCount> occupied = {};

        int FreeLot(int village) const
        {
            for (int i = 0; i < LotsPerVillage; ++i)
            {
                if (!occupied[village][i])
                {
                    return i;
                }
            }
            return -1;
        }
    };

    MigrationCensus CountMigration() const
    {
        MigrationCensus census;
        for (const auto& resident : residents)
        {
            if (resident.lot < LotsPerVillage)
            {
                ++census.population[resident.village];
                census.occupied[resident.village][resident.lot] = true;
            }
            if (resident.state == State::Migrating)
            {
                ++census.departing[resident.village];
                ++census.incoming[resident.destination];
                census.occupied[resident.destination][resident.reservedLot] = true;
            }
        }
        return census;
    }

    static void Route(Resident& resident, std::initializer_list<Position> points, State state)
    {
        resident.route.assign(points);
        resident.waypoint = 0;
        resident.state = state;
    }

    static void GoHome(Resident& resident)
    {
        const auto center = Center(resident.village);
        const auto house = House(resident.village, resident.lot);
        const double spine = resident.lot >= LotsPerVillage
                                 ? LevelOneMap::WardSpineX(resident.lot - LotsPerVillage) + .25
                                 : center.x + (house.y < StreetY ? -.6 : .6);
        const double lane =
            resident.position.y >= 0 ? resident.position.y : TravelLane(resident.position.x, spine);
        Route(resident,
              {{resident.position.x, lane},
               {spine, lane},
               {spine, house.y + 2},
               {house.x, house.y + 2},
               {house.x, house.y + 1.2}},
              State::ToHome);
    }

    static double TravelLane(double from, double to)
    {
        return StreetY + (from < to ? .55 : -.55);
    }

    static bool RejoinSquare(Resident& resident)
    {
        const auto spot = SquareSpot(resident.village, resident.lot);
        if (std::hypot(resident.position.x - spot.x, resident.position.y - spot.y) <= .01)
        {
            return false;
        }
        const double lane = TravelLane(resident.position.x, spot.x);
        if (spot.y >= 0 && resident.position.y < 0)
        {
            const double spine = LevelOneMap::PlazaX + .6;
            Route(resident, {{resident.position.x, lane}, {spine, lane}, {spine, spot.y}, spot},
                  State::ToSquare);
        }
        else
        {
            const double row = spot.y >= 0 ? spot.y : lane;
            Route(resident, {{resident.position.x, row}, {spot.x, row}, spot}, State::ToSquare);
        }
        return true;
    }

    static Position PostStop(int village)
    {
        return {PostOffice(village).x, StreetY - 1.65};
    }

    static double Score(const News& news, int personality)
    {
        const double values[] = {static_cast<double>(news.safety), static_cast<double>(news.trade),
                                 static_cast<double>(news.arcane)};
        return values[personality] * .8 + values[(personality + 1) % 3] * .1 +
               values[(personality + 2) % 3] * .1;
    }

    bool DecideMove(Resident& resident, MigrationCensus& census)
    {
        if (resident.courier || resident.lot >= LotsPerVillage || resident.decision > 0 ||
            census.population[resident.village] - census.departing[resident.village] <= 45)
        {
            return false;
        }
        resident.decision = 30 + resident.id % 10;
        const double current = Score(resident.known[resident.village], resident.personality);
        std::array<int, VillageCount> socialPull = {};
        for (const auto& neighbor : bonds.Neighbors(resident.id))
        {
            const auto* other = FindResident(neighbor.first);
            if (other)
            {
                socialPull[other->village] += neighbor.second;
            }
        }
        int best = -1;
        double improvement = 10;
        for (int village = 0; village < VillageCount; ++village)
        {
            const auto& news = resident.known[village];
            if (village == resident.village || news.version == 0 ||
                census.population[village] + census.incoming[village] >= 55)
            {
                continue;
            }
            double gain = Score(news, resident.personality) - current;
            if (news.rumor)
            {
                gain *= .65;
            }
            gain += (socialPull[village] - socialPull[resident.village]) * .6;
            if (gain > improvement)
            {
                improvement = gain;
                best = village;
            }
        }
        const int lot = best >= 0 ? census.FreeLot(best) : -1;
        if (lot < 0)
        {
            return false;
        }
        resident.destination = best;
        resident.decision = 120 + resident.id % 60;
        resident.reservedLot = lot;
        // Later decisions in this same step must see the newly reserved home and capacity.
        ++census.departing[resident.village];
        ++census.incoming[best];
        census.occupied[best][lot] = true;
        const auto center = Center(best);
        const auto house = House(best, lot);
        const double lane = TravelLane(resident.village, best);
        const double spine = center.x + (house.y < StreetY ? -.6 : .6);
        const double departure =
            resident.position.y >= 0 ? LevelOneMap::PlazaX - .6 : resident.position.x;
        Route(resident,
              {{departure, resident.position.y},
               {departure, lane},
               {spine, lane},
               {spine, house.y + 2},
               {house.x, house.y + 2},
               {house.x, house.y + 1.2}},
              State::Migrating);
        events.push_back(
            {"migration_started",
             ResidentName(resident) + "이(가) " + Personality(resident.personality) +
                 " 성향과 전해 들은 소식을 바탕으로 " + Name(best) + "의 " +
                 std::to_string(lot + 1) +
                 "번 집으로 이사를 시작했습니다. 판단 근거: " + Headline(resident.known[best]) +
                 " #" + std::to_string(resident.known[best].version) + " / 이웃 관계 차이 " +
                 std::to_string((socialPull[best] - socialPull[resident.village]) * .6),
             resident.village, static_cast<int>(resident.id), false});
        return true;
    }

    bool Dispatch(Resident& resident)
    {
        if (!resident.courier || resident.wait > 0)
        {
            return false;
        }
        const bool east = resident.id % InitialPopulation == 0;
        int destination = resident.village + (east ? 1 : -1);
        if (destination < 0 || destination >= VillageCount)
        {
            resident.wait = 20;
            return false;
        }
        resident.destination = destination;
        resident.letter = boards[resident.village]; // Sealed copy; no changes while in transit.
        const double lane = TravelLane(resident.village, destination);
        const auto stop = PostStop(destination);
        Route(resident, {{resident.position.x, lane}, {stop.x, lane}, stop}, State::CourierOut);
        ++lettersSent;
        events.push_back({"letter_sent",
                          std::string(Name(resident.village)) + "에서 " + Name(destination) +
                              "로 편지를 보냈습니다.",
                          resident.village, static_cast<int>(resident.id), false});
        return true;
    }

    void Arrive(Resident& resident)
    {
        resident.route.clear();
        resident.waypoint = 0;
        if (resident.state == State::CourierOut)
        {
            Merge(boards[resident.destination], resident.letter);
            Merge(resident.known, resident.letter);
            Merge(resident.known, boards[resident.destination]);
            resident.letter = boards[resident.destination];
            ++lettersDelivered;
            events.push_back({"letter_delivered",
                              std::string(Name(resident.destination)) +
                                  "에 편지가 도착해 게시판에 소식이 전해졌습니다.",
                              resident.destination, static_cast<int>(resident.id), false});
            const double lane = TravelLane(resident.destination, resident.village);
            const auto spot = SquareSpot(resident.village, resident.lot);
            Route(resident, {{resident.position.x, lane}, {spot.x, lane}, spot},
                  State::CourierBack);
        }
        else if (resident.state == State::CourierBack)
        {
            if (Merge(boards[resident.village], resident.letter))
            {
                events.push_back({"traveler_news",
                                  ResidentName(resident) +
                                      "이(가) 배달에서 돌아와 다른 마을의 소식을 전했습니다.",
                                  resident.village, static_cast<int>(resident.id), false});
            }
            Merge(resident.known, resident.letter);
            resident.letter = Knowledge();
            resident.destination = -1;
            resident.state = State::Square;
            resident.wait = 20;
            RejoinSquare(resident);
        }
        else if (resident.state == State::Migrating)
        {
            resident.village = resident.destination;
            resident.lot = resident.reservedLot;
            resident.destination = resident.reservedLot = -1;
            resident.state = State::Home;
            resident.wait = 8;
            ++migrations;
            events.push_back({"migration_arrived",
                              ResidentName(resident) + "이(가) " + Name(resident.village) + " " +
                                  std::to_string(resident.lot + 1) +
                                  "번 집에 정착했습니다. 이전 주택은 빈집이 되었습니다.",
                              resident.village, static_cast<int>(resident.id), false});
        }
        else
        {
            if (resident.state == State::ToSquare && RejoinSquare(resident))
            {
                return;
            }
            resident.state = resident.state == State::ToSquare ? State::Square : State::Home;
            resident.wait =
                resident.state == State::Square ? 10 + resident.id % 8 : 6 + resident.id % 12;
        }
    }

    void Step(double dt)
    {
        newsTimer += dt;
        gossipTimer += dt;
        if (newsTimer >= 30)
        {
            newsTimer -= 30;
            const int origin = static_cast<int>(newsCursor % VillageCount);
            auto news = boards[origin][origin];
            news.version = ++newsVersion;
            news.topic = static_cast<int>((newsCursor / VillageCount) % 3);
            news.rumor = newsCursor % 2 != 0;
            // Alternate decline/recovery instead of converging permanently on 20/100/100.
            // Existing cursor/timers preserve the phase across saves without a second clock.
            const bool recovery = (newsCursor / (VillageCount * 3)) % 2 != 0;
            if (news.topic == 0)
            {
                news.safety = (std::max)(20, (std::min)(100, news.safety + (recovery ? 4 : -4)));
            }
            else if (news.topic == 1)
            {
                news.trade = (std::max)(20, (std::min)(100, news.trade + (recovery ? -5 : 5)));
            }
            else
            {
                news.arcane = (std::max)(20, (std::min)(100, news.arcane + (recovery ? -4 : 4)));
            }
            boards[origin][origin] = news;
            ++newsCursor;
            events.push_back({news.rumor ? "village_rumor" : "village_news",
                              std::string(Name(origin)) + ": " + Headline(news), origin, -1,
                              news.rumor});
        }
        auto census = CountMigration();
        for (auto& resident : residents)
        {
            if (InPlayerDialogue(resident.id))
            {
                continue;
            }
            resident.decision = (std::max)(0.0, resident.decision - dt);
            resident.wait = (std::max)(0.0, resident.wait - dt);
            if (RestReason(resident) != Rest::None)
            {
                if (resident.state == State::Square)
                {
                    GoHome(resident);
                }
                else if (resident.state == State::Home)
                {
                    // Keep existing paths intact and stagger departures after rest ends.
                    resident.wait = (std::max)(resident.wait, 1.0 + (resident.id % 16) * .5);
                }
                continue;
            }
            if (resident.state == State::Home && resident.wait <= 0)
            {
                const auto center = Center(resident.village);
                const auto house = House(resident.village, resident.lot);
                const auto square = SquareSpot(resident.village, resident.lot);
                const double spine =
                    resident.lot >= LotsPerVillage
                        ? LevelOneMap::WardSpineX(resident.lot - LotsPerVillage) - .25
                        : center.x + (house.y < StreetY ? .6 : -.6);
                const double lane = square.y >= 0 ? square.y : TravelLane(spine, square.x);
                Route(resident,
                      {{house.x, house.y + 2},
                       {spine, house.y + 2},
                       {spine, lane},
                       {square.x, lane},
                       square},
                      State::ToSquare);
            }
            else if (resident.state == State::Square)
            {
                Merge(resident.known, boards[resident.village]);
                if (Merge(boards[resident.village], resident.known))
                {
                    events.push_back(
                        {"traveler_news",
                         ResidentName(resident) + "이(가) 광장에 새로운 소식을 전했습니다.",
                         resident.village, static_cast<int>(resident.id), false});
                }
                if (Dispatch(resident) || DecideMove(resident, census))
                {
                    continue;
                }
                if (resident.wait <= 0)
                {
                    GoHome(resident);
                }
            }
        }
        if (gossipTimer >= 3)
        {
            gossipTimer -= 3;
            ShareNearby();
        }
    }

    void AdvanceResidents(double dt)
    {
        for (auto& resident : residents)
        {
            if (InPlayerDialogue(resident.id) || resident.route.empty() ||
                (roadCourier >= 0 && resident.id == static_cast<unsigned>(roadCourier) &&
                 resident.courier && resident.state == State::CourierOut))
            {
                continue;
            }
            const bool travelling = resident.state == State::CourierOut ||
                                    resident.state == State::CourierBack ||
                                    resident.state == State::Migrating;
            const double speed =
                travelling ? (resident.courier ? WalkSpeed : 2.2) : 1.25 + (resident.id % 5) * .08;
            double remaining = dt * speed;
            while (resident.waypoint < resident.route.size())
            {
                const auto target = resident.route[resident.waypoint];
                const double distance =
                    std::hypot(target.x - resident.position.x, target.y - resident.position.y);
                if (distance <= remaining + .000001)
                {
                    resident.position = target;
                    remaining = (std::max)(0.0, remaining - distance);
                    ++resident.waypoint;
                }
                else
                {
                    resident.position.x += (target.x - resident.position.x) / distance * remaining;
                    resident.position.y += (target.y - resident.position.y) / distance * remaining;
                    break;
                }
            }
            if (resident.waypoint == resident.route.size())
            {
                Arrive(resident);
            }
        }
    }

    void ShareNearby()
    {
        using Cell = std::pair<int, int>;
        std::map<Cell, std::vector<std::size_t>> cells;
        std::vector<bool> spoke(residents.size(), false);
        for (std::size_t i = 0; i < residents.size(); ++i)
        {
            if (residents[i].state == State::Home || InPlayerDialogue(residents[i].id))
            {
                continue;
            }
            const auto p = residents[i].position;
            cells[{static_cast<int>(std::floor(p.x / 3)), static_cast<int>(std::floor(p.y / 3))}]
                .push_back(i);
        }
        for (std::size_t i = 0; i < residents.size(); ++i)
        {
            auto& a = residents[i];
            if (a.state == State::Home || InPlayerDialogue(a.id) || spoke[i])
            {
                continue;
            }
            const int x = static_cast<int>(std::floor(a.position.x / 3));
            const int y = static_cast<int>(std::floor(a.position.y / 3));
            for (int dy = -1; dy <= 1 && !spoke[i]; ++dy)
            {
                for (int dx = -1; dx <= 1 && !spoke[i]; ++dx)
                {
                    const auto found = cells.find({x + dx, y + dy});
                    if (found == cells.end())
                    {
                        continue;
                    }
                    for (const auto j : found->second)
                    {
                        if (j <= i || spoke[j])
                        {
                            continue;
                        }
                        auto& b = residents[j];
                        const double distanceX = a.position.x - b.position.x;
                        const double distanceY = a.position.y - b.position.y;
                        if (distanceX * distanceX + distanceY * distanceY <= 9)
                        {
                            // Both participants stop after one successful exchange this round.
                            // This prevents instant crowd-wide relays without copying all knowledge.
                            const bool changedA = Merge(a.known, b.known);
                            const bool changedB = Merge(b.known, a.known);
                            const bool bondChanged =
                                bonds.Meet(a.id, a.personality, b.id, b.personality);
                            if (changedA || changedB || bondChanged)
                            {
                                spoke[i] = spoke[j] = true;
                                ++conversations;
                                const auto* bond = bonds.Find(a.id, b.id);
                                const std::string relation =
                                    bondChanged && bond ? std::string(" / 이웃 관계 ") +
                                                              NpcBonds::Label(bond->affinity) +
                                                              " " + std::to_string(bond->affinity)
                                                        : "";
                                events.push_back({"npc_conversation",
                                                  ResidentName(a) + "과(와) " + ResidentName(b) +
                                                      "이(가) 가까이에서 대화를 나눴습니다." +
                                                      relation,
                                                  At(a.position.x, a.position.y),
                                                  static_cast<int>(a.id), false});
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
};
