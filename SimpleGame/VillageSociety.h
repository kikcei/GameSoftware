#pragma once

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

    static constexpr int VillageCount = 7;
    static constexpr int InitialPopulation = 50;
    static constexpr int LotsPerVillage = 60;
    static constexpr int HalfSize = 24;
    static constexpr double WalkSpeed = 3.5;
    static constexpr double RunSpeed = 7.0;
    static constexpr int StreetY = -30;
    static constexpr int CenterSpacing = HalfSize * 2 + 70;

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

    struct News
    {
        unsigned version = 0;
        int safety = 50, trade = 50, arcane = 50;
        int topic = 0;
        bool rumor = false;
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
    unsigned lettersSent = 0, lettersDelivered = 0, conversations = 0, migrations = 0;

    static Position Center(int village)
    {
        return {8.0 + village * CenterSpacing, static_cast<double>(StreetY)};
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
        const auto center = Center(village);
        const int row = lot / 10;
        const int offsetY = row < 3 ? -18 + row * 6 : 6 + (row - 3) * 6;
        return {center.x - 18 + (lot % 10) * 4, center.y + offsetY};
    }

    // Death-created NPCs retain their original life/trail. Give every one an
    // address in a northern residential ward, without consuming migration vacancies.
    static Position SuccessorHouse(std::size_t index)
    {
        const int village = static_cast<int>(index % VillageCount);
        const auto center = Center(village);
        const std::size_t local = index / VillageCount;
        return {center.x - 18 + (local % 10) * 4,
                static_cast<double>(StreetY - HalfSize - 8) - (local / 10) * 6};
    }

    static std::string SuccessorHomeId(std::size_t index)
    {
        return Id(static_cast<int>(index % VillageCount)) + "/successor-home/" +
               std::to_string(index);
    }

    static int At(double x, double y)
    {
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

    static int Nearest(double x, double y)
    {
        int best = 0;
        double distance = 1e30;
        for (int i = 0; i < VillageCount; ++i)
        {
            const auto center = Center(i);
            const double d = std::hypot(x - center.x, y - center.y);
            if (d < distance)
            {
                distance = d;
                best = i;
            }
        }
        return best;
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

    static Terrain Tile(std::int64_t x, std::int64_t y, std::size_t successors = 0)
    {
        const int village = At(static_cast<double>(x), static_cast<double>(y));
        if (village >= 0)
        {
            const auto center = Center(village);
            if (LotAt(village, static_cast<double>(x), static_cast<double>(y)) >= 0)
            {
                return Terrain::House;
            }
            if (x == static_cast<std::int64_t>(center.x) && y == StreetY - 3)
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
        for (int town = 0; town < VillageCount; ++town)
        {
            if (successors <= static_cast<std::size_t>(town))
            {
                continue;
            }
            const auto center = Center(town);
            const auto lastLocal = (successors - 1 - town) / VillageCount;
            const auto lastRow = lastLocal / 10;
            const auto firstY = static_cast<std::int64_t>(StreetY - HalfSize - 8);
            if (std::abs(x - center.x) > HalfSize || y >= StreetY - HalfSize ||
                y < firstY - static_cast<std::int64_t>(lastRow) * 6 - 3)
            {
                continue;
            }
            const auto col = static_cast<int>(std::round((x - center.x + 18) / 4));
            if (col >= 0 && col < 10 && std::abs(x - (center.x - 18 + col * 4)) < .01 &&
                y <= firstY && (firstY - y) % 6 == 0)
            {
                const auto local = static_cast<std::size_t>((firstY - y) / 6) * 10 + col;
                if (local * VillageCount + town < successors)
                {
                    return Terrain::House;
                }
            }
            if (std::abs(x - center.x) <= 1 || (y <= firstY + 2 && (firstY + 2 - y) % 6 == 0))
            {
                return Terrain::Road;
            }
            return Terrain::Ground;
        }
        return Terrain::Natural;
    }

    int Population(int village) const
    {
        int count = 0;
        for (const auto& resident : residents)
        {
            count += resident.village == village;
        }
        return count;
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

    int PendingLetters() const
    {
        int count = 0;
        for (const auto& resident : residents)
        {
            count += resident.state == State::CourierOut;
        }
        return count;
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
        const char* topic = news.topic == 0
                                ? "길의 안전 소식"
                                : (news.topic == 1 ? "시장과 일자리 소식" : "주술 연구 소식");
        return std::string(topic) + (news.rumor ? " (미확인 소문)" : " (확인된 소식)");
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
                resident.lot = i;
                resident.personality = static_cast<int>(resident.id % 3);
                resident.courier = i < 2;
                const auto house = House(village, i);
                resident.position = {house.x, house.y + 1.2};
                resident.wait = i % 12;
                resident.decision = 20 + i;
                resident.known[village] = boards[village][village];
                residents.push_back(std::move(resident));
            }
        }
        initialized = true;
    }

    void Update(float dt)
    {
        if (!initialized || dt <= 0)
        {
            return;
        }
        accumulator += dt;
        // Fixed, cheap domain steps for all 350 residents, including unloaded villages.
        while (accumulator >= .25)
        {
            accumulator -= .25;
            Step(.25);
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
        out << "VILLAGES_V1 " << newsVersion << ' ' << newsCursor << ' ' << accumulator << ' '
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
    }

    bool Read(std::istream& in)
    {
        VillageSociety loaded;
        std::string marker;
        if (!(in >> marker >> loaded.newsVersion >> loaded.newsCursor >> loaded.accumulator >>
              loaded.newsTimer >> loaded.gossipTimer >> loaded.lettersSent >>
              loaded.lettersDelivered >> loaded.conversations >> loaded.migrations) ||
            marker != "VILLAGES_V1" || loaded.newsVersion < VillageCount ||
            !Timer(loaded.accumulator, .25) || !Timer(loaded.newsTimer, 30) ||
            !Timer(loaded.gossipTimer, 3) || loaded.lettersDelivered > loaded.lettersSent)
        {
            return false;
        }
        for (int village = 0; village < VillageCount; ++village)
        {
            if (!ReadKnowledge(in, loaded.boards[village], loaded.newsVersion) ||
                loaded.boards[village][village].version == 0)
            {
                return false;
            }
        }
        std::size_t count = 0;
        if (!(in >> count) || count != VillageCount * InitialPopulation)
        {
            return false;
        }
        std::array<std::array<bool, LotsPerVillage>, VillageCount> owned = {}, reserved = {};
        loaded.residents.resize(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            auto& resident = loaded.residents[i];
            int state = 0;
            std::size_t routeCount = 0;
            if (!(in >> resident.id >> resident.village >> resident.lot >> resident.personality >>
                  resident.courier >> resident.position.x >> resident.position.y >> state >>
                  resident.wait >> resident.decision >> resident.destination >>
                  resident.reservedLot >> resident.waypoint >> routeCount) ||
                resident.id != i || resident.village < 0 || resident.village >= VillageCount ||
                resident.lot < 0 || resident.lot >= LotsPerVillage || resident.personality < 0 ||
                resident.personality > 2 || state < 0 ||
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
            if (!ReadKnowledge(in, resident.known, loaded.newsVersion) ||
                !ReadKnowledge(in, resident.letter, loaded.newsVersion))
            {
                return false;
            }
        }
        for (int village = 0; village < VillageCount; ++village)
        {
            if (loaded.Population(village) < 45 || loaded.Population(village) > 55 ||
                loaded.Population(village) - loaded.Departing(village) < 45 ||
                loaded.Population(village) + loaded.Reserved(village) > 55)
            {
                return false;
            }
            for (int lot = 0; lot < LotsPerVillage; ++lot)
            {
                if (owned[village][lot] && reserved[village][lot])
                {
                    return false;
                }
            }
        }
        loaded.initialized = true;
        *this = std::move(loaded);
        return true;
    }

private:

    unsigned newsVersion = 0, newsCursor = 0;
    double accumulator = 0, newsTimer = 0, gossipTimer = 0;
    std::vector<Event> events;

    static bool Timer(double value, double maximum)
    {
        return std::isfinite(value) && value >= 0 && value <= maximum;
    }

    static bool ValidPosition(Position position)
    {
        return std::isfinite(position.x) && std::isfinite(position.y) &&
               position.x >= Center(0).x - HalfSize &&
               position.x <= Center(VillageCount - 1).x + HalfSize &&
               position.y >= StreetY - HalfSize && position.y <= StreetY + HalfSize;
    }

    static void WriteKnowledge(std::ostream& out, const Knowledge& knowledge)
    {
        for (const auto& news : knowledge)
        {
            out << news.version << ' ' << news.safety << ' ' << news.trade << ' ' << news.arcane
                << ' ' << news.topic << ' ' << news.rumor << '\n';
        }
    }

    static bool ReadKnowledge(std::istream& in, Knowledge& knowledge, unsigned version)
    {
        for (auto& news : knowledge)
        {
            if (!(in >> news.version >> news.safety >> news.trade >> news.arcane >> news.topic >>
                  news.rumor) ||
                news.version > version || news.safety < 0 || news.safety > 100 || news.trade < 0 ||
                news.trade > 100 || news.arcane < 0 || news.arcane > 100 || news.topic < 0 ||
                news.topic > 2)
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
            if (source[i].version > target[i].version)
            {
                target[i] = source[i];
                changed = true;
            }
        }
        return changed;
    }

    int FreeLot(int village) const
    {
        std::array<bool, LotsPerVillage> occupied = {};
        for (const auto& resident : residents)
        {
            if (resident.village == village)
            {
                occupied[resident.lot] = true;
            }
            if (resident.state == State::Migrating && resident.destination == village)
            {
                occupied[resident.reservedLot] = true;
            }
        }
        for (int i = 0; i < LotsPerVillage; ++i)
        {
            if (!occupied[i])
            {
                return i;
            }
        }
        return -1;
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
        Route(resident,
              {center, {center.x, house.y + 2}, {house.x, house.y + 2}, {house.x, house.y + 1.2}},
              State::ToHome);
    }

    static double Score(const News& news, int personality)
    {
        const double values[] = {static_cast<double>(news.safety), static_cast<double>(news.trade),
                                 static_cast<double>(news.arcane)};
        return values[personality] * .8 + values[(personality + 1) % 3] * .1 +
               values[(personality + 2) % 3] * .1;
    }

    bool DecideMove(Resident& resident)
    {
        if (resident.courier || resident.decision > 0 ||
            Population(resident.village) - Departing(resident.village) <= 45)
        {
            return false;
        }
        resident.decision = 30 + resident.id % 10;
        const double current = Score(resident.known[resident.village], resident.personality);
        int best = -1;
        double improvement = 10;
        for (int village = 0; village < VillageCount; ++village)
        {
            const auto& news = resident.known[village];
            if (village == resident.village || news.version == 0 ||
                Population(village) + Reserved(village) >= 55)
            {
                continue;
            }
            double gain = Score(news, resident.personality) - current;
            if (news.rumor)
            {
                gain *= .65;
            }
            if (gain > improvement)
            {
                improvement = gain;
                best = village;
            }
        }
        const int lot = best >= 0 ? FreeLot(best) : -1;
        if (lot < 0)
        {
            return false;
        }
        resident.destination = best;
        resident.decision = 120 + resident.id % 60;
        resident.reservedLot = lot;
        const auto center = Center(best);
        const auto house = House(best, lot);
        Route(resident,
              {Center(resident.village),
               center,
               {center.x, house.y + 2},
               {house.x, house.y + 2},
               {house.x, house.y + 1.2}},
              State::Migrating);
        events.push_back(
            {"migration_started",
             ResidentName(resident) + "이(가) " + Personality(resident.personality) +
                 " 성향과 전해 들은 소식을 바탕으로 " + Name(best) + "의 " +
                 std::to_string(lot + 1) +
                 "번 집으로 이사를 시작했습니다. 판단 근거: " + Headline(resident.known[best]) +
                 " #" + std::to_string(resident.known[best].version),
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
        Route(resident, {Center(resident.village), Center(destination)}, State::CourierOut);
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
            Route(resident, {Center(resident.village)}, State::CourierBack);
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
            if (news.topic == 0)
            {
                news.safety = (std::max)(20, news.safety - 4);
            }
            else if (news.topic == 1)
            {
                news.trade = (std::min)(100, news.trade + 5);
            }
            else
            {
                news.arcane = (std::min)(100, news.arcane + 4);
            }
            boards[origin][origin] = news;
            ++newsCursor;
            events.push_back({news.rumor ? "village_rumor" : "village_news",
                              std::string(Name(origin)) + ": " + Headline(news), origin, -1,
                              news.rumor});
        }
        for (auto& resident : residents)
        {
            resident.decision = (std::max)(0.0, resident.decision - dt);
            resident.wait = (std::max)(0.0, resident.wait - dt);
            if (resident.state == State::Home && resident.wait <= 0)
            {
                const auto center = Center(resident.village);
                const auto house = House(resident.village, resident.lot);
                const Position square{center.x + (static_cast<int>(resident.id % 5) - 2) * .65,
                                      center.y +
                                          (static_cast<int>((resident.id / 5) % 3) - 1) * .65};
                Route(resident, {{house.x, house.y + 2}, {center.x, house.y + 2}, center, square},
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
                if (Dispatch(resident) || DecideMove(resident))
                {
                    continue;
                }
                if (resident.wait <= 0)
                {
                    GoHome(resident);
                }
            }
            double remaining = dt * (resident.courier ? WalkSpeed : 2.0 + (resident.id % 3) * .15);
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
            if (!resident.route.empty() && resident.waypoint == resident.route.size())
            {
                Arrive(resident);
            }
        }
        if (gossipTimer >= 3)
        {
            gossipTimer -= 3;
            ShareNearby();
        }
    }

    void ShareNearby()
    {
        using Cell = std::pair<int, int>;
        std::map<Cell, std::vector<std::size_t>> cells;
        for (std::size_t i = 0; i < residents.size(); ++i)
        {
            const auto p = residents[i].position;
            cells[{static_cast<int>(std::floor(p.x / 3)), static_cast<int>(std::floor(p.y / 3))}]
                .push_back(i);
        }
        for (std::size_t i = 0; i < residents.size(); ++i)
        {
            auto& a = residents[i];
            const int x = static_cast<int>(std::floor(a.position.x / 3));
            const int y = static_cast<int>(std::floor(a.position.y / 3));
            for (int dy = -1; dy <= 1; ++dy)
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    const auto found = cells.find({x + dx, y + dy});
                    if (found == cells.end())
                    {
                        continue;
                    }
                    for (const auto j : found->second)
                    {
                        if (j <= i)
                        {
                            continue;
                        }
                        auto& b = residents[j];
                        if (std::hypot(a.position.x - b.position.x, a.position.y - b.position.y) <=
                            3)
                        {
                            const bool changedA = Merge(a.known, b.known);
                            const bool changedB = Merge(b.known, a.known);
                            conversations += changedA || changedB;
                        }
                    }
                }
            }
        }
    }
};
