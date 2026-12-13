#pragma once

#include "ConvoyAmbush.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>
#include <utility>

// Custody markers refer to a subset of the economy-owned cargo, not inventory or extra loot.
class CargoRecovery
{
public:

    struct Record
    {
        unsigned completed = 0, recovered = 0, crew = 0;
    };

    std::array<Record, 6> records{};
    int slot = -1;
    unsigned trip = 0, item = 0, quantity = 0, count = 0, picked = 0, handed = 0;
    double x = 0, remaining = 0;
    unsigned crewPicked = 0;
    bool supportRequested = false, crewWorking = false, crewCounted = false;
    double crewX = 0, crewY = 0;

    bool Active() const
    {
        return slot >= 0;
    }

    static unsigned Bits(unsigned mask)
    {
        return (mask & 1u) + ((mask >> 1u) & 1u);
    }

    unsigned Outstanding() const
    {
        return count - Bits(handed);
    }

    unsigned Carried() const
    {
        return Bits(picked & ~handed & ~crewPicked);
    }

    unsigned CrewCarried() const
    {
        return Bits(crewPicked & ~handed);
    }

    bool CrewForVillage(int village) const
    {
        return Active() && crewWorking && VillageEconomy::CargoSource(slot) == village;
    }

    bool CrewReturning() const
    {
        return CrewCarried() || !HasUnpicked();
    }

    bool CanRequestSupport(int village, const PatrolContracts& contracts,
                           const VillageEconomy& economy, const VillageSociety& society,
                           const ConvoyAmbush& ambush) const
    {
        return Active() && !supportRequested && !crewWorking && HasUnpicked() &&
               village == VillageEconomy::CargoSource(slot) && CrewEligible(contracts) &&
               !ambush.Active() && Matches(contracts, economy, society);
    }

    bool RequestSupport(int village, const PatrolContracts& contracts,
                        const VillageEconomy& economy, const VillageSociety& society,
                        const ConvoyAmbush& ambush)
    {
        if (!CanRequestSupport(village, contracts, economy, society, ambush))
        {
            return false;
        }
        supportRequested = true;
        dirty = true;
        notice =
            "순찰대가 수습 지원을 맡았습니다. 대화를 마치면 상자를 회수해 배달부에게 인계합니다.";
        return true;
    }

    VillageSociety::Position Point(unsigned index) const
    {
        return {x + (index == 0 ? -2.2 : 2.2), VillageSociety::StreetY + (index == 0 ? -.3 : .3)};
    }

    int HeldCourier() const
    {
        return Active() ? static_cast<int>(VillageEconomy::CourierId(slot)) : -1;
    }

    bool Matches(const PatrolContracts& contracts, const VillageEconomy& economy,
                 const VillageSociety& society) const
    {
        if (!Active() || ConvoyRoadEvents::RoadIndex(slot) < 0 || contracts.CargoTrip(slot) != trip)
        {
            return false;
        }
        const auto& load = economy.Shipments()[slot];
        const auto* carrier = society.FindResident(VillageEconomy::CourierId(slot));
        return carrier && carrier->courier && load.state != VillageEconomy::CargoState::Empty &&
               static_cast<unsigned>(load.item) == item && load.separated == Outstanding() &&
               load.quantity >= load.separated && load.quantity <= quantity;
    }

    bool Start(const ConvoyAmbush::CargoImpact& impact, const PatrolContracts& contracts,
               VillageEconomy& economy, const VillageSociety& society)
    {
        if (Active() || ConvoyRoadEvents::RoadIndex(impact.slot) < 0 || !impact.trip ||
            contracts.CargoTrip(impact.slot) != impact.trip)
        {
            return false;
        }
        const auto& load = economy.Shipments()[impact.slot];
        const auto* carrier = society.FindResident(VillageEconomy::CourierId(impact.slot));
        if (!carrier || carrier->state != VillageSociety::State::CourierOut ||
            load.state != VillageEconomy::CargoState::Outbound || load.quantity < 2)
        {
            return false;
        }
        const int road = ConvoyRoadEvents::RoadIndex(impact.slot);
        if (!ValidAnchor(road, carrier->position.x))
        {
            return false;
        }
        const auto amount = (std::min)(2u, load.quantity - 1);
        if (!economy.SeparateCargo(impact.slot, load.item, load.quantity, amount))
        {
            return false;
        }
        slot = impact.slot;
        trip = impact.trip;
        item = static_cast<unsigned>(load.item);
        quantity = load.quantity;
        count = amount;
        picked = handed = 0;
        x = carrier->position.x;
        remaining = 60;
        dirty = true;
        notice = "피격으로 실물 화물이 흩어졌습니다. 금빛 상자에서 E 회수 후 배달부 가까이에서 E로 "
                 "인계하세요.";
        return true;
    }

    int NearAction(double px, double py, const VillageSociety& society) const
    {
        if (!Active())
        {
            return -1;
        }
        const auto* carrier = society.FindResident(VillageEconomy::CourierId(slot));
        if (Carried() && carrier &&
            std::hypot(px - carrier->position.x, py - carrier->position.y) < 2.4)
        {
            return 2;
        }
        for (unsigned i = 0; i < count; ++i)
        {
            const auto point = Point(i);
            if (!(picked & (1u << i)) && std::hypot(px - point.x, py - point.y) <= 1.3)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    bool Interact(double px, double py, const PatrolContracts& contracts, VillageEconomy& economy,
                  const VillageSociety& society)
    {
        const int action = NearAction(px, py, society);
        if (action < 0 || !Matches(contracts, economy, society))
        {
            return false;
        }
        if (action == 2)
        {
            const auto amount = Carried();
            if (!economy.RestoreCargo(slot, static_cast<VillageTrade::Item>(item), Outstanding(),
                                      amount))
            {
                return false;
            }
            auto& record = records[ConvoyRoadEvents::RoadIndex(slot)];
            record.recovered = (std::min)(1000000000u, record.recovered + amount);
            handed |= picked & ~crewPicked;
            notice = "회수 화물 " + std::to_string(amount) + "개를 실제 배달부에게 인계했습니다.";
            if (!Outstanding())
            {
                if (!crewCounted)
                {
                    record.completed = (std::min)(1000000000u, record.completed + 1);
                }
                // A helper still walking home keeps its position until it actually rejoins.
                if (!crewWorking)
                {
                    Clear();
                }
                else
                {
                    remaining = (std::max)(remaining, 3.0);
                }
                notice = "흩어진 실물 화물을 모두 인계했습니다! 보급 물자를 지켜냈습니다.";
            }
        }
        else
        {
            picked |= 1u << action;
            notice = "화물을 회수했습니다. 배달부 가까이에서 E로 인계해야 다시 배송할 수 있습니다.";
        }
        dirty = true;
        return true;
    }

    void Reconcile(const PatrolContracts& contracts, const VillageEconomy& economy,
                   const VillageSociety& society, const ConvoyAmbush& ambush)
    {
        if (!Active())
        {
            return;
        }
        if ((!Matches(contracts, economy, society) && economy.Shipments()[slot].separated == 0) ||
            (!Outstanding() && (!CrewEligible(contracts) || ambush.Active())))
        {
            Clear();
            dirty = true;
            return;
        }
        if (crewWorking && (!CrewEligible(contracts) || ambush.Active()))
        {
            crewWorking = false;
            crewX = crewY = 0;
            dirty = true;
        }
    }

    void Update(double dt, const PatrolContracts& contracts, VillageEconomy& economy,
                const VillageSociety& society, const ConvoyAmbush& ambush, int heldVillage)
    {
        Reconcile(contracts, economy, society, ambush);
        if (!Active() || !std::isfinite(dt) || dt <= 0)
        {
            return;
        }
        if (!Matches(contracts, economy, society))
        {
            // No independent stock is discarded. A completed reservation has nothing to restore.
            if (economy.Shipments()[slot].separated == 0)
            {
                Clear();
                dirty = true;
                notice = "화물 인계 상태가 갱신되어 현장 회수 안내를 마쳤습니다.";
            }
            return;
        }
        remaining = (std::max)(0.0, remaining - (std::min)(.5, dt));
        if (remaining <= 0)
        {
            if (!Outstanding() || economy.RestoreCargo(slot, static_cast<VillageTrade::Item>(item),
                                                       Outstanding(), Outstanding()))
            {
                const bool hadCargo = Outstanding() != 0;
                if (hadCargo)
                {
                    CountCrew();
                    const unsigned rest = ((1u << count) - 1) & ~handed;
                    picked |= rest;
                    crewPicked |= rest;
                    handed |= rest;
                }
                if (hadCargo && crewWorking && CrewEligible(contracts) && !ambush.Active())
                {
                    remaining = 3;
                }
                else
                {
                    Clear();
                }
                dirty = true;
                notice = "운송대가 남은 화물과 운반 중인 짐을 모두 수습해 다시 실었습니다.";
            }
            return;
        }
        UpdateCrew((std::min)(.5, dt), contracts, economy, society, ambush, heldVillage);
    }

    PatrolContracts::Guide MakeGuide(double px, double py, bool indoor,
                                     const VillageSociety& society) const
    {
        PatrolContracts::Guide guide;
        if (!Active() || indoor)
        {
            return guide;
        }
        const auto* carrier = society.FindResident(VillageEconomy::CourierId(slot));
        VillageSociety::Position target;
        if (Carried() && carrier)
        {
            target = carrier->position;
        }
        else if (crewWorking)
        {
            target = {crewX, crewY};
        }
        else
        {
            unsigned i = 0;
            while (i + 1 < count && (picked & (1u << i)))
            {
                ++i;
            }
            target = Point(i);
        }
        guide.active = true;
        guide.x = target.x;
        guide.y = target.y;
        guide.title = Carried()     ? "회수한 화물을 배달부에게 인계"
                      : crewWorking ? "순찰대가 물자를 수습하는 중"
                                    : "흩어진 보급 화물 회수";
        guide.task = "인계 " + std::to_string(Bits(handed)) + "/" + std::to_string(count) +
                     " · 운반 " + std::to_string(Carried()) + "개 · 수습 " +
                     std::to_string(static_cast<int>(std::ceil(remaining))) + "초";
        if (crewWorking)
        {
            guide.task += " · 순찰대 운반 " + std::to_string(CrewCarried());
            if (!Outstanding())
            {
                guide.task = "화물 인계 완료 · 순찰대가 배달부에게 합류 중";
            }
        }
        guide.direction = "(" + std::to_string(std::llround(target.x)) + "," +
                          std::to_string(std::llround(target.y)) + ") · " +
                          std::to_string(static_cast<long long>(
                              std::ceil(std::hypot(target.x - px, target.y - py)))) +
                          "타일 · E";
        return guide;
    }

    std::string Describe(int village) const
    {
        std::string result;
        for (unsigned i = 0; i < records.size(); ++i)
        {
            if (static_cast<int>(i) != village && static_cast<int>(i + 1) != village)
            {
                continue;
            }
            const auto& record = records[i];
            result += "\n" + std::string(VillageSociety::Name(i)) + " ↔ " +
                      VillageSociety::Name(i + 1) + " 직접 회수·인계 " +
                      std::to_string(record.completed) + "회 / 직접 인계 " +
                      std::to_string(record.recovered) + "개 / 운송대 수습 " +
                      std::to_string(record.crew) + "회.";
            if (Active() && ConvoyRoadEvents::RoadIndex(slot) == static_cast<int>(i))
            {
                result += " 현재 인계 " + std::to_string(Bits(handed)) + "/" +
                          std::to_string(count) + ".";
                result += crewWorking ? " 순찰대가 상자와 배달부 사이를 오가며 수습합니다."
                          : supportRequested
                              ? " 수습 지원을 요청했습니다."
                              : " 전투가 끝나면 가까운 순찰대에게 수습 지원을 요청할 수 있습니다.";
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
        out << "CARGO_RECOVERY_V2\n";
        for (const auto& record : records)
        {
            out << record.completed << ' ' << record.recovered << ' ' << record.crew << '\n';
        }
        out << slot << ' ' << trip << ' ' << item << ' ' << quantity << ' ' << count << ' '
            << picked << ' ' << handed << ' ' << x << ' ' << remaining << ' ' << crewPicked << ' '
            << supportRequested << ' ' << crewWorking << ' ' << crewCounted << ' ' << crewX << ' '
            << crewY << '\n';
    }

    bool Read(std::istream& in)
    {
        CargoRecovery loaded;
        std::string marker;
        if (!(in >> marker) || (marker != "CARGO_RECOVERY_V1" && marker != "CARGO_RECOVERY_V2"))
        {
            return false;
        }
        for (auto& record : loaded.records)
        {
            if (!(in >> record.completed >> record.recovered >> record.crew) ||
                record.completed > 1000000000u || record.recovered > 1000000000u ||
                record.crew > 1000000000u || record.completed > record.recovered)
            {
                return false;
            }
        }
        const bool support = marker == "CARGO_RECOVERY_V2";
        if (!(in >> loaded.slot >> loaded.trip >> loaded.item >> loaded.quantity >> loaded.count >>
              loaded.picked >> loaded.handed >> loaded.x >> loaded.remaining) ||
            (support &&
             !(in >> loaded.crewPicked >> loaded.supportRequested >> loaded.crewWorking >>
               loaded.crewCounted >> loaded.crewX >> loaded.crewY)) ||
            !std::isfinite(loaded.x) || !std::isfinite(loaded.remaining) ||
            !std::isfinite(loaded.crewX) || !std::isfinite(loaded.crewY) ||
            (loaded.crewPicked & ~loaded.picked) != 0 ||
            loaded.crewCounted != ((loaded.crewPicked & loaded.handed) != 0) ||
            (!loaded.crewWorking && (loaded.crewX || loaded.crewY)) ||
            (loaded.slot == -1
                 ? loaded.trip || loaded.item || loaded.quantity || loaded.count || loaded.picked ||
                       loaded.handed || loaded.x || loaded.remaining || loaded.crewPicked ||
                       loaded.supportRequested || loaded.crewWorking || loaded.crewCounted
                 : ConvoyRoadEvents::RoadIndex(loaded.slot) < 0 || loaded.trip == 0 ||
                       loaded.trip > 1000000000u || loaded.item > 2 || loaded.count < 1 ||
                       loaded.count > 2 || loaded.quantity <= loaded.count ||
                       loaded.quantity > VillageEconomy::CargoLimit(
                                             static_cast<VillageTrade::Item>(loaded.item)) ||
                       (loaded.picked & ~((1u << loaded.count) - 1)) != 0 ||
                       (loaded.handed & ~loaded.picked) != 0 ||
                       (loaded.Outstanding() == 0 && !loaded.crewWorking) ||
                       loaded.remaining <= 0 || loaded.remaining > 60 ||
                       !ValidAnchor(ConvoyRoadEvents::RoadIndex(loaded.slot), loaded.x) ||
                       (loaded.crewWorking &&
                        (std::abs(loaded.crewX - loaded.x) > 6 ||
                         std::abs(loaded.crewY - VillageSociety::StreetY) > 1))))
        {
            return false;
        }
        *this = std::move(loaded);
        return true;
    }

    bool Validate(const PatrolContracts& contracts, const VillageEconomy& economy,
                  const VillageSociety& society) const
    {
        if (Active() && !Matches(contracts, economy, society))
        {
            return false;
        }
        if (crewWorking && !CrewEligible(contracts))
        {
            return false;
        }
        if (Active() && crewCounted && records[ConvoyRoadEvents::RoadIndex(slot)].crew == 0)
        {
            return false;
        }
        for (std::size_t i = 0; i < economy.Shipments().size(); ++i)
        {
            if (economy.Shipments()[i].separated !=
                (Active() && static_cast<int>(i) == slot ? Outstanding() : 0))
            {
                return false;
            }
        }
        return true;
    }

private:

    bool dirty = false;
    std::string notice;

    bool HasUnpicked() const
    {
        return count && picked != (1u << count) - 1;
    }

    bool CrewEligible(const PatrolContracts& contracts) const
    {
        return Active() && contracts.escort.duty == PatrolContracts::Duty::Outbound &&
               contracts.escort.slot == slot && contracts.escort.trip == trip;
    }

    void CountCrew()
    {
        if (!crewCounted)
        {
            auto& record = records[ConvoyRoadEvents::RoadIndex(slot)];
            record.crew = (std::min)(1000000000u, record.crew + 1);
            crewCounted = true;
        }
    }

    void UpdateCrew(double dt, const PatrolContracts& contracts, VillageEconomy& economy,
                    const VillageSociety& society, const ConvoyAmbush& ambush, int heldVillage)
    {
        if (!CrewEligible(contracts) || ambush.Active())
        {
            dirty = crewWorking || dirty;
            crewWorking = false;
            crewX = crewY = 0;
            return;
        }
        const auto home = PatrolContracts::RoadPosition(slot, contracts.escort.distance);
        if (!crewWorking)
        {
            if (!HasUnpicked() || (!supportRequested && remaining > 48))
            {
                return;
            }
            crewWorking = true;
            crewX = home.x;
            crewY = home.y;
            dirty = true;
            notice = "순찰대가 흩어진 화물을 수습하러 움직입니다.";
        }
        if (Outstanding() && heldVillage == VillageEconomy::CargoSource(slot))
        {
            return;
        }
        auto target = home;
        unsigned point = 0;
        const bool collecting = !CrewCarried() && HasUnpicked() && Outstanding();
        if (collecting)
        {
            while (point + 1 < count && (picked & (1u << point)))
            {
                ++point;
            }
            target = Point(point);
        }
        const double distance = std::hypot(target.x - crewX, target.y - crewY),
                     step = (std::min)(distance, dt * 2.2);
        if (distance > .001)
        {
            crewX += (target.x - crewX) / distance * step;
            crewY += (target.y - crewY) / distance * step;
        }
        if (distance - step > .12)
        {
            return;
        }
        dirty = true;
        if (collecting)
        {
            picked |= 1u << point;
            crewPicked |= 1u << point;
            notice = "순찰대가 상자를 회수했습니다. 배달부에게 돌아가 인계합니다.";
            return;
        }
        const auto* carrier = society.FindResident(VillageEconomy::CourierId(slot));
        if (CrewCarried() && carrier &&
            std::hypot(crewX - carrier->position.x, crewY - carrier->position.y) < 2.4 &&
            economy.RestoreCargo(slot, static_cast<VillageTrade::Item>(item), Outstanding(),
                                 CrewCarried()))
        {
            handed |= crewPicked;
            CountCrew();
            notice = "순찰대가 회수 화물을 실제 배달부에게 인계했습니다.";
        }
        if (!Outstanding())
        {
            Clear();
        }
        else if (!HasUnpicked() && !CrewCarried())
        {
            crewWorking = false;
            crewX = crewY = 0;
        }
    }

    static bool ValidAnchor(int road, double anchor)
    {
        return road >= 0 && road < 6 && std::isfinite(anchor) &&
               anchor >= VillageSociety::Center(road).x + VillageSociety::HalfSize + 3 &&
               anchor <= VillageSociety::Center(road + 1).x - VillageSociety::HalfSize - 3;
    }

    void Clear()
    {
        slot = -1;
        trip = item = quantity = count = picked = handed = 0;
        x = remaining = 0;
        crewPicked = 0;
        supportRequested = crewWorking = crewCounted = false;
        crewX = crewY = 0;
    }
};
