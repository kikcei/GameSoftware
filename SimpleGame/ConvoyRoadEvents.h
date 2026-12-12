#pragma once

#include "PatrolContracts.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>
#include <utility>

// One bounded interruption of a real shipment. Stock and delivery remain economy-owned.
class ConvoyRoadEvents
{
public:

    struct Road
    {
        unsigned repairs = 0, outcome = 0, kind = 0;
        int slot = -1;
        double safeUntil = 0;
    };

    struct Incident
    {
        int slot = -1;
        unsigned trip = 0, cleared = 0, kind = 0;
        double remaining = 0;
    };

    struct View
    {
        bool active = false, repaired = false;
        unsigned kind = 0, cleared = 0;
        double x = 0, y = 0;
    };

    std::array<Road, 6> roads{};
    Incident incident;

    bool Active() const
    {
        return incident.slot >= 0;
    }

    static int RoadIndex(int slot)
    {
        if (slot < 0 || slot >= static_cast<int>(VillageEconomy::CourierCount))
        {
            return -1;
        }
        const int a = VillageEconomy::CargoSource(slot), b = VillageEconomy::CargoDestination(slot);
        return a >= 0 && a < 7 && b >= 0 && b < 7 ? (std::min)(a, b) : -1;
    }

    static VillageSociety::Position Site(int slot)
    {
        const auto road = VillageSociety::EscortRoad(VillageEconomy::CargoSource(slot),
                                                     VillageEconomy::CargoDestination(slot));
        return {(road[1].x + road[2].x) * .5, road[1].y};
    }

    static VillageSociety::Position WorkPoint(int slot, unsigned point)
    {
        const auto site = Site(slot);
        return {site.x + (point == 0 ? -2.1 : 2.1), site.y};
    }

    static const char* KindName(unsigned kind)
    {
        return kind == 1 ? "쓰러진 나무" : "무너진 돌무더기";
    }

    // Called again before a save: recall or a changed cargo cannot leave a stale hold on disk.
    void Reconcile(const PatrolContracts& contracts, const VillageEconomy& economy,
                   const VillageSociety& society)
    {
        if (Active() && !Matches(contracts, economy, society))
        {
            incident = {};
            dirty = true;
            notice = "호송 배치가 바뀌어 도로 대기를 해제했습니다. 배달부는 운송을 계속합니다.";
        }
    }

    void Update(double dt, double now, const PatrolContracts& contracts,
                const VillageEconomy& economy, const VillageSociety& society, double px, double py,
                bool present)
    {
        if (!std::isfinite(dt) || !std::isfinite(now) || now < 0)
        {
            return;
        }
        dt = (std::max)(0.0, (std::min)(.5, dt));
        Reconcile(contracts, economy, society);
        if (Active())
        {
            incident.remaining = (std::max)(0.0, incident.remaining - dt);
            if (incident.remaining <= 0)
            {
                Finish(now, false);
            }
            return;
        }
        const auto& escort = contracts.escort;
        if (dt <= 0 || !present || escort.duty != PatrolContracts::Duty::Outbound ||
            RoadIndex(escort.slot) < 0 || (seenSlot == escort.slot && seenTrip == escort.trip))
        {
            return;
        }
        const auto* carrier = society.FindResident(VillageEconomy::CourierId(escort.slot));
        if (!carrier || carrier->state != VillageSociety::State::CourierOut ||
            !contracts.Validate(economy, society))
        {
            return;
        }
        const auto site = Site(escort.slot);
        const auto guard = PatrolContracts::RoadPosition(escort.slot, escort.distance);
        const double progress = PatrolContracts::RoadProgress(escort.slot, carrier->position),
                     middle = PatrolContracts::RoadProgress(escort.slot, site);
        // A late arrival never spawns an obstacle behind a courier that has already passed.
        if (progress < middle - 7 || progress > middle - 3 ||
            std::hypot(px - carrier->position.x, py - carrier->position.y) > 8 ||
            std::hypot(guard.x - carrier->position.x, guard.y - carrier->position.y) > 5)
        {
            return;
        }
        seenSlot = escort.slot;
        seenTrip = escort.trip;
        dirty = true;
        if (now < roads[RoadIndex(escort.slot)].safeUntil)
        {
            notice = "앞서 정비한 물자길입니다. 순찰대가 표식을 확인하고 멈추지 않고 통과합니다.";
            return;
        }
        incident.slot = escort.slot;
        incident.trip = escort.trip;
        incident.kind = 1 + (escort.trip + static_cast<unsigned>(escort.slot)) % 2;
        incident.remaining = 45;
        notice = std::string("물자길에 ") + KindName(incident.kind) +
                 "! 두 작업 지점에서 E로 정비하세요. 45초 후 운송대가 스스로 길을 엽니다.";
    }

    int HeldCourier() const
    {
        return Active() ? static_cast<int>(VillageEconomy::CourierId(incident.slot)) : -1;
    }

    int NearWork(double px, double py) const
    {
        if (!Active())
        {
            return -1;
        }
        for (unsigned i = 0; i < 2; ++i)
        {
            const auto point = WorkPoint(incident.slot, i);
            if (!(incident.cleared & (1u << i)) && std::hypot(px - point.x, py - point.y) <= 1.3)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    bool Repair(double px, double py, double now, const PatrolContracts& contracts,
                const VillageEconomy& economy, const VillageSociety& society)
    {
        const int point = NearWork(px, py);
        if (point < 0 || !std::isfinite(now) || now < 0 || !Matches(contracts, economy, society))
        {
            return false;
        }
        incident.cleared |= 1u << point;
        dirty = true;
        notice = "한쪽 길을 정리했습니다. 반대편 작업 표식에서도 E로 정비하세요.";
        if (incident.cleared == 3)
        {
            Finish(now, true);
        }
        return true;
    }

    PatrolContracts::Guide MakeGuide(double px, double py, bool indoor) const
    {
        PatrolContracts::Guide result;
        if (!Active() || indoor)
        {
            return result;
        }
        const auto point = WorkPoint(incident.slot, (incident.cleared & 1) ? 1 : 0);
        result.active = true;
        result.x = point.x;
        result.y = point.y;
        result.title = std::string("물자길 긴급 정비 · ") + KindName(incident.kind);
        result.task = std::string("현장에서 E · 정비 ") + (incident.cleared ? "1" : "0") +
                      "/2 · 운송대 대기 " +
                      std::to_string(static_cast<int>(std::ceil(incident.remaining))) + "초";
        result.direction = "작업 지점 (" + std::to_string(std::llround(point.x)) + "," +
                           std::to_string(std::llround(point.y)) + ") · " +
                           std::to_string(static_cast<long long>(
                               std::ceil(std::hypot(point.x - px, point.y - py)))) +
                           "타일";
        return result;
    }

    View RoadView(unsigned road) const
    {
        View result;
        const auto& record = roads[road];
        const bool blocked = Active() && RoadIndex(incident.slot) == static_cast<int>(road);
        if (!blocked && !record.outcome)
        {
            return result;
        }
        const auto point = Site(blocked ? incident.slot : record.slot);
        result.active = true;
        result.repaired = !blocked;
        result.x = point.x;
        result.y = point.y;
        result.kind = blocked ? incident.kind : record.kind;
        result.cleared = blocked ? incident.cleared : 3;
        return result;
    }

    std::string Describe(int village, double now) const
    {
        std::string result;
        for (unsigned i = 0; i < roads.size(); ++i)
        {
            if (static_cast<int>(i) != village && static_cast<int>(i + 1) != village)
            {
                continue;
            }
            const auto& road = roads[i];
            result += "\n" + std::string(VillageSociety::Name(i)) + " ↔ " +
                      VillageSociety::Name(i + 1) + ": ";
            if (Active() && RoadIndex(incident.slot) == static_cast<int>(i))
            {
                result += std::string(KindName(incident.kind)) + " 정비 " +
                          (incident.cleared ? "1/2" : "0/2") + " · 대기 " +
                          std::to_string(static_cast<int>(std::ceil(incident.remaining))) +
                          "초. 현장의 두 표식에서 E.";
            }
            else if (!road.outcome)
            {
                result += "아직 정비 기록이 없는 길입니다.";
            }
            else
            {
                result += "함께 정비 " + std::to_string(road.repairs) + "회. " +
                          (road.outcome == 1 ? "직접 세운 표식이 남아 있습니다. "
                                             : "운송대가 길을 열었습니다. ");
                result += now < road.safeUntil ? "현재 정비 효과로 다음 호송도 통과합니다."
                                               : "정비 흔적은 남지만 다시 점검이 필요합니다.";
            }
        }
        return result;
    }

    bool TakeDirty()
    {
        const bool result = dirty;
        dirty = false;
        return result;
    }

    std::string TakeNotice()
    {
        std::string result;
        result.swap(notice);
        return result;
    }

    void Write(std::ostream& out) const
    {
        out << "CONVOY_ROADS_V1 " << seenSlot << ' ' << seenTrip << '\n';
        for (const auto& road : roads)
        {
            out << road.repairs << ' ' << road.outcome << ' ' << road.kind << ' ' << road.slot
                << ' ' << road.safeUntil << '\n';
        }
        out << incident.slot << ' ' << incident.trip << ' ' << incident.cleared << ' '
            << incident.kind << ' ' << incident.remaining << '\n';
    }

    bool Read(std::istream& in)
    {
        ConvoyRoadEvents loaded;
        std::string marker;
        if (!(in >> marker >> loaded.seenSlot >> loaded.seenTrip) || marker != "CONVOY_ROADS_V1" ||
            loaded.seenTrip > 1000000000u ||
            (loaded.seenSlot == -1 ? loaded.seenTrip != 0
                                   : RoadIndex(loaded.seenSlot) < 0 || loaded.seenTrip == 0))
        {
            return false;
        }
        for (unsigned i = 0; i < loaded.roads.size(); ++i)
        {
            auto& road = loaded.roads[i];
            if (!(in >> road.repairs >> road.outcome >> road.kind >> road.slot >> road.safeUntil) ||
                road.repairs > 1000000000u || road.outcome > 2 || !std::isfinite(road.safeUntil) ||
                road.safeUntil < 0 ||
                (road.outcome == 0
                     ? road.repairs || road.kind || road.slot != -1 || road.safeUntil != 0
                     : RoadIndex(road.slot) != static_cast<int>(i) || road.kind < 1 ||
                           road.kind > 2 || (road.outcome == 1 && road.repairs == 0)))
            {
                return false;
            }
        }
        auto& event = loaded.incident;
        if (!(in >> event.slot >> event.trip >> event.cleared >> event.kind >> event.remaining) ||
            !std::isfinite(event.remaining) ||
            (event.slot == -1
                 ? event.trip || event.cleared || event.kind || event.remaining != 0
                 : RoadIndex(event.slot) < 0 || event.slot != loaded.seenSlot ||
                       event.trip != loaded.seenTrip || event.cleared > 2 || event.kind < 1 ||
                       event.kind > 2 || event.remaining <= 0 || event.remaining > 45))
        {
            return false;
        }
        *this = std::move(loaded);
        return true;
    }

    bool Validate(const PatrolContracts& contracts, const VillageEconomy& economy,
                  const VillageSociety& society) const
    {
        return !Active() || Matches(contracts, economy, society);
    }

private:

    int seenSlot = -1;
    unsigned seenTrip = 0;
    bool dirty = false;
    std::string notice;

    bool Matches(const PatrolContracts& contracts, const VillageEconomy& economy,
                 const VillageSociety& society) const
    {
        return Active() && contracts.escort.duty == PatrolContracts::Duty::Outbound &&
               contracts.escort.slot == incident.slot && contracts.escort.trip == incident.trip &&
               contracts.Validate(economy, society);
    }

    void Finish(double now, bool player)
    {
        auto& road = roads[RoadIndex(incident.slot)];
        if (player)
        {
            road.repairs = (std::min)(1000000000u, road.repairs + 1);
        }
        road.outcome = player ? 1 : 2;
        road.kind = incident.kind;
        road.slot = incident.slot;
        road.safeUntil = now + (player ? 600 : 120);
        incident = {};
        dirty = true;
        notice = player
                     ? "물자길을 열었습니다! 배달을 재개합니다. 정비 표식과 10분간의 안전한 통행이 "
                       "남습니다."
                     : "운송대가 장애물을 치우고 출발했습니다. 직접 정비 기록은 늘어나지 않습니다.";
    }
};
