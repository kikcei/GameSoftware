#pragma once

#include "LivingWorld.h"
#include "VillageEconomy.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// Seven personal cooperation records and one guard following an authentic courier cargo.
// This service observes the economy; it never removes, creates or delivers stock.
class PatrolContracts
{
public:

    enum class Hunt
    {
        Offered,
        Active,
        Ready,
        Trusted
    };
    enum class Duty
    {
        Idle,
        Outbound,
        Report,
        Returning,
        Waiting
    };

    struct Record
    {
        bool met = false;
        Hunt hunt = Hunt::Offered;
        unsigned marks = 0, escorts = 0, lastDelivered = 0;
        bool lastQualified = false;
    };

    struct Offer
    {
        bool ready = false;
        int village = -1, slot = -1;
        unsigned trip = 0, item = 0, quantity = 0;
        std::string reason;

        bool Same(const Offer& other) const
        {
            return ready && other.ready && village == other.village && slot == other.slot &&
                   trip == other.trip && item == other.item && quantity == other.quantity;
        }
    };

    struct Escort
    {
        Duty duty = Duty::Idle;
        int village = -1, slot = -1;
        unsigned trip = 0, item = 0, quantity = 0, delivered = 0, passed = 0, covered = 0;
        double distance = 0;
        bool qualified = false;
    };

    struct Location
    {
        bool valid = false, field = false, escorting = false, returning = false;
        bool recovering = false;
        unsigned village = 0;
        double x = 0, y = 0;
        float health = 0, cooldown = 0;
    };

    struct Guide
    {
        bool active = false;
        double x = 0, y = 0;
        std::string title, task, direction;
    };

    std::array<Record, 7> records;
    Escort escort;
    int preferred = -1;
    bool tracking = true; // UI preference only, not a second mission state.

    static const char* Name(int village)
    {
        static const char* names[] = {"순찰대장 하린", "순찰병 도윤", "정찰자 유리", "호위병 태린",
                                      "숲지기 나래",   "길지기 시온", "초계병 별하"};
        return village >= 0 && village < 7 ? names[village] : "순찰대";
    }

    static VillageSociety::Position Post(int village)
    {
        const auto office = VillageSociety::PostOffice(village);
        return {office.x - .75, VillageSociety::StreetY - 1.65};
    }

    int Reserved() const
    {
        return escort.duty == Duty::Idle ? -1 : escort.village;
    }

    bool Busy() const
    {
        return escort.duty != Duty::Idle;
    }

    unsigned Coverage() const
    {
        unsigned result = 0;
        for (unsigned bit = 1; bit <= 8; bit <<= 1)
        {
            result += (escort.covered & bit) != 0;
        }
        return result;
    }

    unsigned CargoTrip(int slot) const
    {
        return slot >= 0 && slot < static_cast<int>(trips.size()) ? trips[slot] : 0;
    }

    void SeedCargo(const VillageEconomy& economy)
    {
        for (std::size_t slot = 0; slot < trips.size(); ++slot)
        {
            if (economy.Shipments()[slot].quantity && trips[slot] == 0)
            {
                trips[slot] = 1;
                dirty = true;
            }
        }
    }

    void ObserveHunts(const std::vector<unsigned>& villages)
    {
        for (const auto village : villages)
        {
            if (village >= records.size())
            {
                continue;
            }
            auto& record = records[village];
            if (record.hunt != Hunt::Active)
            {
                continue;
            }
            record.marks = (std::min)(3u, record.marks + 1);
            if (record.marks == 3)
            {
                record.hunt = Hunt::Ready;
                notice = std::string(Name(village)) +
                         "와 공동 정찰을 마쳤습니다. 가까이서 T로 보고하세요.";
            }
            dirty = true;
        }
    }

    bool Talk(int village)
    {
        if (!ValidVillage(village) || records[village].met)
        {
            return false;
        }
        records[village].met = true;
        dirty = true;
        return true;
    }

    bool Accept(int village)
    {
        if (!ValidVillage(village) || records[village].hunt != Hunt::Offered)
        {
            return false;
        }
        auto& record = records[village];
        record.met = true;
        record.hunt = Hunt::Active;
        preferred = village;
        tracking = true;
        dirty = true;
        return true;
    }

    bool ReportHunt(int village)
    {
        if (!ValidVillage(village) || records[village].hunt != Hunt::Ready)
        {
            return false;
        }
        records[village].hunt = Hunt::Trusted;
        tracking = false;
        dirty = true;
        return true;
    }

    bool SelectPartner(int village)
    {
        if (!ValidVillage(village) || preferred == village ||
            records[village].hunt == Hunt::Offered || village == Reserved())
        {
            return false;
        }
        preferred = village;
        dirty = true;
        return true;
    }

    Offer Candidate(int village, const VillageEconomy& economy, const VillageSociety& society) const
    {
        Offer offer;
        offer.village = village;
        if (!ValidVillage(village))
        {
            offer.reason = "마을 정보를 찾을 수 없습니다.";
            return offer;
        }
        if (records[village].hunt != Hunt::Trusted)
        {
            offer.reason = "공동 정찰 3회를 함께 마치고 같은 순찰대에 보고하세요.";
            return offer;
        }
        if (Busy())
        {
            offer.reason = "현재 호송의 도착 보고와 순찰대 복귀를 먼저 마치세요.";
            return offer;
        }
        const auto center = VillageSociety::Center(village);
        for (std::size_t slot = 0; slot < trips.size(); ++slot)
        {
            const auto& load = economy.Shipments()[slot];
            const auto* carrier = society.FindResident(VillageEconomy::CourierId(slot));
            if (VillageEconomy::CargoSource(slot) != village || !trips[slot] ||
                trips[slot] >= 1000000000u || !load.quantity ||
                load.state != VillageEconomy::CargoState::Outbound || !carrier ||
                carrier->state != VillageSociety::State::CourierOut ||
                std::hypot(carrier->position.x - center.x, carrier->position.y - center.y) > 40)
            {
                continue;
            }
            offer.ready = true;
            offer.slot = static_cast<int>(slot);
            offer.trip = trips[slot];
            offer.item = static_cast<unsigned>(load.item);
            offer.quantity = load.quantity;
            offer.reason = std::string(VillageTrade::Name(load.item)) + " " +
                           std::to_string(load.quantity) + "개 · " +
                           VillageSociety::Name(VillageEconomy::CargoDestination(slot)) +
                           "행 실제 화물. 우체국의 순찰대 앞에서 출발합니다. 중간 동행 4구간 중 "
                           "3구간과 도착 동행이 필요합니다.";
            return offer;
        }
        offer.reason = "출발 마을 가까이에 있는 실제 출발 화물이 없습니다. 이웃 두 마을의 중재, "
                       "여유 재고와 부족 품목이 맞는 다음 배송을 기다리세요.";
        return offer;
    }

    bool Start(const Offer& shown, const VillageEconomy& economy, const VillageSociety& society)
    {
        const auto current = Candidate(shown.village, economy, society);
        if (!shown.Same(current))
        {
            return false;
        }
        escort = {};
        escort.duty = Duty::Outbound;
        escort.village = current.village;
        escort.slot = current.slot;
        escort.trip = current.trip;
        escort.item = current.item;
        escort.quantity = current.quantity;
        tracking = true;
        anchor = false;
        dirty = true;
        return true;
    }

    bool Reserve(int village)
    {
        if (!ValidVillage(village) || Busy() || records[village].hunt != Hunt::Trusted)
        {
            return false;
        }
        escort = {};
        escort.duty = Duty::Waiting;
        escort.village = village;
        tracking = true;
        dirty = true;
        return true;
    }

    bool ReportEscort(int village)
    {
        if (escort.duty != Duty::Report || escort.village != village)
        {
            return false;
        }
        auto& record = records[village];
        record.lastDelivered = escort.delivered;
        record.lastQualified = escort.qualified;
        if (escort.qualified)
        {
            record.escorts = (std::min)(1000000000u, record.escorts + 1);
        }
        escort.duty = Duty::Returning;
        dirty = true;
        return true;
    }

    bool Recall(int village)
    {
        if ((escort.duty != Duty::Outbound && escort.duty != Duty::Waiting) ||
            escort.village != village)
        {
            return false;
        }
        records[village].lastQualified = false;
        records[village].lastDelivered = 0;
        if (escort.duty == Duty::Waiting)
        {
            escort = {};
        }
        else
        {
            escort.duty = Duty::Returning;
        }
        dirty = true;
        return true;
    }

    Location Locate(int village, const LivingWorld& world, const LivingWorld::Key& region,
                    bool indoor) const
    {
        Location result;
        if (!ValidVillage(village) || indoor)
        {
            return result;
        }
        result.valid = true;
        result.village = static_cast<unsigned>(village);
        result.health = world.hunters[village].MaxHealth();
        if (Reserved() == village)
        {
            const auto p = escort.duty == Duty::Waiting
                               ? Post(village)
                               : RoadPosition(escort.slot, escort.distance);
            result.x = p.x;
            result.y = p.y;
            result.escorting = true;
            result.returning = escort.duty == Duty::Returning;
            return result;
        }
        if (world.PatrolsIn(region))
        {
            for (const auto& patrol : world.patrols)
            {
                if (!patrol.active || static_cast<int>(patrol.village) != village)
                {
                    continue;
                }
                result.valid = patrol.health > 0;
                result.field = true;
                result.x = region.first * 80.0 + patrol.x;
                result.y = region.second * 80.0 + patrol.y;
                result.health = patrol.health;
                result.cooldown = patrol.cooldown;
                result.returning = patrol.returning;
                return result;
            }
        }
        const auto p = Post(village);
        result.x = p.x;
        result.y = p.y;
        return result;
    }

    void OnTransport(const VillageEconomy::TransportEvent& event, const VillageEconomy& economy,
                     const VillageSociety& society, double px, double py, bool present)
    {
        const int slot = VillageEconomy::CourierSlot(event.courier);
        if (slot < 0)
        {
            return;
        }
        if (event.type == "cargo_departed")
        {
            // Exhaustion disables a new offer instead of reusing an old cargo identity.
            trips[slot] = (std::min)(1000000000u, trips[slot] + 1);
            const auto& load = economy.Shipments()[slot];
            if (escort.duty == Duty::Waiting &&
                VillageEconomy::CargoSource(slot) == escort.village &&
                load.state == VillageEconomy::CargoState::Outbound && load.quantity &&
                trips[slot] < 1000000000u)
            {
                escort.duty = Duty::Outbound;
                escort.slot = slot;
                escort.trip = trips[slot];
                escort.item = static_cast<unsigned>(load.item);
                escort.quantity = load.quantity;
                anchor = false;
                notice = "예약한 실제 보급 화물이 출발했습니다. 순찰대가 합류합니다. T를 닫고 "
                         "배달부와 동행하세요.";
            }
            dirty = true;
            return;
        }
        if (escort.duty != Duty::Outbound || escort.slot != slot || escort.trip != trips[slot] ||
            (event.type != "cargo_delivered" && event.type != "cargo_return_pending"))
        {
            return;
        }
        const auto* carrier = society.FindResident(event.courier);
        if (!carrier || carrier->state != VillageSociety::State::CourierBack ||
            carrier->destination != VillageEconomy::CargoDestination(slot) ||
            event.village != VillageEconomy::CargoDestination(slot) ||
            event.delivered > escort.quantity)
        {
            return;
        }
        const auto guard = RoadPosition(slot, escort.distance);
        escort.delivered = (std::min)(escort.quantity, event.delivered);
        escort.qualified =
            escort.delivered > 0 && Coverage() >= 3 && present && Continuous(px, py, .5) &&
            carrier &&
            std::hypot(guard.x - carrier->position.x, guard.y - carrier->position.y) <= 5 &&
            std::hypot(px - carrier->position.x, py - carrier->position.y) <= 8;
        escort.duty = Duty::Report;
        dirty = true;
        notice = escort.qualified
                     ? "보급 화물이 실제로 도착했습니다. 동행한 순찰대에 T로 보고하세요."
                     : "화물 운송이 끝났습니다. 동행 구간/도착 조건과 실제 입고량을 순찰대에 "
                       "확인하세요.";
    }

    void Update(double dt, const VillageEconomy& economy, const VillageSociety& society, double px,
                double py, bool playing, int heldVillage)
    {
        dt = (std::max)(0.0, (std::min)(.5, dt));
        const bool continuous = Continuous(px, py, dt);
        if (escort.duty == Duty::Outbound)
        {
            const auto& load = economy.Shipments()[escort.slot];
            const auto* carrier = society.FindResident(VillageEconomy::CourierId(escort.slot));
            if (!carrier || load.state != VillageEconomy::CargoState::Outbound ||
                escort.trip != trips[escort.slot] || !load.quantity ||
                static_cast<unsigned>(load.item) != escort.item)
            {
                escort.duty = Duty::Returning;
                dirty = true;
                notice = "운송 상태가 바뀌어 순찰대가 복귀합니다. 화물은 기존 배달부가 처리합니다.";
            }
            else
            {
                const double old = escort.distance;
                const double target =
                    (std::max)(0.0, RoadProgress(escort.slot, carrier->position) - 1.25);
                escort.distance += (std::max)(0.0, (std::min)(dt * 7, target - escort.distance));
                const auto guard = RoadPosition(escort.slot, escort.distance);
                for (unsigned i = 0; i < 4; ++i)
                {
                    const double checkpoint = Length(escort.slot) * (i + 1) / 5;
                    if (old < checkpoint && escort.distance >= checkpoint)
                    {
                        const unsigned bit = 1u << i;
                        escort.passed |= bit;
                        if (playing && continuous && std::hypot(px - guard.x, py - guard.y) <= 8 &&
                            std::hypot(px - carrier->position.x, py - carrier->position.y) <= 8)
                        {
                            escort.covered |= bit;
                        }
                        dirty = true;
                    }
                }
            }
        }
        if (escort.duty == Duty::Report && heldVillage != escort.village)
        {
            escort.distance = (std::min)(Length(escort.slot), escort.distance + dt * 3.5);
        }
        if (escort.duty == Duty::Returning && heldVillage != escort.village)
        {
            escort.distance = (std::max)(0.0, escort.distance - dt * 7);
            if (escort.distance <= .001)
            {
                escort = {};
                dirty = true;
                notice =
                    "순찰대가 우체국에 복귀했습니다. 다음 정찰과 실물 호송을 맡길 수 있습니다.";
            }
        }
        previousX = px;
        previousY = py;
        anchor = true;
    }

    Guide MakeGuide(const LivingWorld& world, const LivingWorld::Key& region, bool indoor,
                    double px, double py) const
    {
        Guide guide;
        if (!tracking || indoor)
        {
            return guide;
        }
        if (Busy())
        {
            const auto guard = escort.duty == Duty::Waiting
                                   ? Post(escort.village)
                                   : RoadPosition(escort.slot, escort.distance);
            guide.active = true;
            guide.x = guard.x;
            guide.y = guard.y;
            guide.title = std::string(Name(escort.village)) + " · 보급 호송";
            guide.task =
                escort.duty == Duty::Waiting ? "다음 실제 보급 화물 출발 대기 · T 확인"
                : escort.duty == Duty::Outbound
                    ? "동행 구간 " + std::to_string(Coverage()) + " / 4 · 배달부와 함께 이동"
                : escort.duty == Duty::Report
                    ? "도착 " + std::to_string(escort.delivered) + "개 · 순찰대 T 보고"
                    : "순찰대 우체국 복귀 중";
        }
        else if (ValidVillage(preferred) && (records[preferred].hunt == Hunt::Active ||
                                             records[preferred].hunt == Hunt::Ready))
        {
            const auto position = Locate(preferred, world, region, indoor);
            if (!position.valid)
            {
                return guide;
            }
            guide.active = true;
            guide.x = position.x;
            guide.y = position.y;
            guide.title = std::string(Name(preferred)) + " · 공동 정찰";
            guide.task = records[preferred].hunt == Hunt::Ready
                             ? "공동 정찰 완료 · 가까이서 T 보고"
                             : "순찰대 12타일 안에서 함께 제압 " +
                                   std::to_string(records[preferred].marks) + " / 3";
        }
        if (guide.active)
        {
            guide.direction = "(" + std::to_string(std::llround(guide.x)) + "," +
                              std::to_string(std::llround(guide.y)) + ") · 직선 " +
                              std::to_string(static_cast<long long>(
                                  std::ceil(std::hypot(guide.x - px, guide.y - py)))) +
                              "타일 · T 순찰";
        }
        return guide;
    }

    std::string Describe(int village) const
    {
        if (!ValidVillage(village))
        {
            return "순찰대 정보를 찾을 수 없습니다.";
        }
        const auto& record = records[village];
        std::string text =
            std::string(Name(village)) + " · " + VillageSociety::Name(village) + "\n";
        text += !record.met ? "아직 정식으로 인사를 나누지 않았습니다.\n"
                            : "지난 만남과 공동 정찰 기록을 기억합니다.\n";
        text += record.hunt == Hunt::Offered
                    ? "우선 함께 일반 몹 셋을 제압해 길의 상황을 확인해 주세요."
                : record.hunt == Hunt::Active
                    ? "공동 정찰 " + std::to_string(record.marks) +
                          "/3. 순찰대 가까이에서 플레이어가 전투에 참여해야 합니다."
                : record.hunt == Hunt::Ready
                    ? "정찰 결과를 보고하면 실제 운송 화물의 호위에 참여할 수 있습니다."
                    : "이제 물자길을 함께 지키는 동료입니다. 실제 화물이 출발할 때 우체국에서 "
                      "호송을 접수하세요.";
        text += "\n완료한 호송 " + std::to_string(record.escorts) +
                "회. 추가 동전·XP·물자를 지급하지 않고 기존 거래와 배송을 유지합니다.";
        if (record.lastDelivered)
        {
            text += "\n지난 입고 " + std::to_string(record.lastDelivered) + "개. " +
                    (record.lastQualified ? "함께 지킨 물자길을 기억합니다."
                                          : "화물 도착과 플레이어 동행은 별도로 기록합니다.");
        }
        if (escort.duty == Duty::Waiting && escort.village == village)
        {
            text += "\n다음 실제 출발 화물의 호위를 예약했습니다. 기존 협력·재고 조건을 충족한 "
                    "배송이 출발할 때 합류합니다.";
        }
        else if (Busy() && escort.village == village)
        {
            text += "\n현재 " +
                    std::string(VillageTrade::Name(static_cast<VillageTrade::Item>(escort.item))) +
                    " " + std::to_string(escort.quantity) + "개 호송 · " +
                    VillageSociety::Name(VillageEconomy::CargoDestination(escort.slot)) +
                    "행 · 동행 " + std::to_string(Coverage()) + "/4.";
            if (escort.duty == Duty::Report)
            {
                text += escort.qualified
                            ? " 실제 입고와 동행 조건을 충족했습니다."
                            : "입고 또는 동행 조건이 부족합니다. 확인 후 복귀시킬 수 있습니다.";
            }
        }
        return text;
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
        out << "PATROL_CONTRACTS_V1 " << preferred << '\n';
        for (const auto trip : trips)
        {
            out << trip << ' ';
        }
        out << '\n';
        for (const auto& record : records)
        {
            out << record.met << ' ' << static_cast<unsigned>(record.hunt) << ' ' << record.marks
                << ' ' << record.escorts << ' ' << record.lastDelivered << ' '
                << record.lastQualified << '\n';
        }
        out << static_cast<unsigned>(escort.duty) << ' ' << escort.village << ' ' << escort.slot
            << ' ' << escort.trip << ' ' << escort.item << ' ' << escort.quantity << ' '
            << escort.delivered << ' ' << escort.passed << ' ' << escort.covered << ' '
            << escort.distance << ' ' << escort.qualified << '\n';
    }

    bool Read(std::istream& in)
    {
        PatrolContracts loaded;
        std::string marker;
        if (!(in >> marker >> loaded.preferred) || marker != "PATROL_CONTRACTS_V1" ||
            loaded.preferred < -1 || loaded.preferred >= 7)
        {
            return false;
        }
        for (auto& trip : loaded.trips)
        {
            if (!(in >> trip) || trip > 1000000000u)
            {
                return false;
            }
        }
        for (auto& record : loaded.records)
        {
            unsigned hunt = 0;
            if (!(in >> record.met >> hunt >> record.marks >> record.escorts >>
                  record.lastDelivered >> record.lastQualified) ||
                hunt > 3 || record.marks > 3 || record.escorts > 1000000000u ||
                record.lastDelivered > 6 || ((hunt == 0) && (record.marks || record.escorts)) ||
                (hunt == 1 && record.marks >= 3) || (hunt >= 2 && record.marks != 3) ||
                (hunt > 0 && !record.met) || (record.escorts && hunt != 3))
            {
                return false;
            }
            record.hunt = static_cast<Hunt>(hunt);
            if ((record.lastQualified && (!record.escorts || !record.lastDelivered)) ||
                (hunt < 3 && record.lastDelivered))
            {
                return false;
            }
        }
        if (loaded.preferred >= 0 && loaded.records[loaded.preferred].hunt == Hunt::Offered)
        {
            return false;
        }
        unsigned duty = 0;
        auto& e = loaded.escort;
        if (!(in >> duty >> e.village >> e.slot >> e.trip >> e.item >> e.quantity >> e.delivered >>
              e.passed >> e.covered >> e.distance >> e.qualified) ||
            duty > 4 || !std::isfinite(e.distance) || e.distance < 0 || e.item > 2 ||
            e.passed > 15 || (e.covered & ~e.passed) != 0)
        {
            return false;
        }
        e.duty = static_cast<Duty>(duty);
        if (e.duty == Duty::Idle)
        {
            if (e.village != -1 || e.slot != -1 || e.trip || e.item || e.quantity || e.delivered ||
                e.passed || e.covered || e.distance || e.qualified)
            {
                return false;
            }
        }
        else if (e.duty == Duty::Waiting)
        {
            if (!ValidVillage(e.village) || loaded.records[e.village].hunt != Hunt::Trusted ||
                e.slot != -1 || e.trip || e.item || e.quantity || e.delivered || e.passed ||
                e.covered || e.distance || e.qualified)
            {
                return false;
            }
        }
        else if (!ValidVillage(e.village) || e.slot < 0 ||
                 e.slot >= static_cast<int>(loaded.trips.size()) ||
                 VillageEconomy::CargoSource(e.slot) != e.village ||
                 VillageEconomy::CargoDestination(e.slot) < 0 ||
                 VillageEconomy::CargoDestination(e.slot) >= 7 || !e.trip ||
                 e.trip > loaded.trips[e.slot] || e.quantity == 0 ||
                 e.quantity > VillageEconomy::CargoLimit(static_cast<VillageTrade::Item>(e.item)) ||
                 e.delivered > e.quantity || e.distance > Length(e.slot) + .001 ||
                 loaded.records[e.village].hunt != Hunt::Trusted ||
                 (e.qualified &&
                  (e.duty == Duty::Outbound || !e.delivered || loaded.Coverage() < 3)))
        {
            return false;
        }
        if (e.duty == Duty::Outbound || e.duty == Duty::Report)
        {
            if (e.duty == Duty::Outbound && (e.delivered || e.qualified))
            {
                return false;
            }
            for (unsigned i = 0; i < 4; ++i)
            {
                if ((e.passed & (1u << i)) && e.distance + .001 < Length(e.slot) * (i + 1) / 5)
                {
                    return false;
                }
            }
        }
        *this = std::move(loaded);
        return true;
    }

    bool Validate(const VillageEconomy& economy, const VillageSociety& society) const
    {
        if (escort.duty != Duty::Outbound)
        {
            return true;
        }
        const auto& load = economy.Shipments()[escort.slot];
        const auto* carrier = society.FindResident(VillageEconomy::CourierId(escort.slot));
        return carrier && carrier->state == VillageSociety::State::CourierOut &&
               escort.trip == trips[escort.slot] &&
               load.state == VillageEconomy::CargoState::Outbound &&
               static_cast<unsigned>(load.item) == escort.item && load.quantity == escort.quantity;
    }

private:

    std::array<unsigned, VillageEconomy::CourierCount> trips{};
    bool dirty = false, anchor = false;
    double previousX = 0, previousY = 0;
    std::string notice;

    static bool ValidVillage(int village)
    {
        return village >= 0 && village < 7;
    }

    bool Continuous(double x, double y, double dt) const
    {
        return anchor && std::hypot(x - previousX, y - previousY) <=
                             VillageSociety::RunSpeed * (std::max)(0.0, dt) + 6.0;
    }

public:

    // The courier, guard and roadside incidents share the same route geometry.
    static double Length(int slot)
    {
        const auto road = VillageSociety::EscortRoad(VillageEconomy::CargoSource(slot),
                                                     VillageEconomy::CargoDestination(slot));
        double result = 0;
        for (std::size_t i = 1; i < road.size(); ++i)
        {
            result += std::hypot(road[i].x - road[i - 1].x, road[i].y - road[i - 1].y);
        }
        return result;
    }

    static VillageSociety::Position RoadPosition(int slot, double distance)
    {
        const auto road = VillageSociety::EscortRoad(VillageEconomy::CargoSource(slot),
                                                     VillageEconomy::CargoDestination(slot));
        for (std::size_t i = 1; i < road.size(); ++i)
        {
            const double length = std::hypot(road[i].x - road[i - 1].x, road[i].y - road[i - 1].y);
            if (distance <= length)
            {
                const double f = length > .001 ? distance / length : 0;
                return {road[i - 1].x + (road[i].x - road[i - 1].x) * f - .75,
                        road[i - 1].y + (road[i].y - road[i - 1].y) * f};
            }
            distance -= length;
        }
        return {road.back().x - .75, road.back().y};
    }

    static double RoadProgress(int slot, VillageSociety::Position p)
    {
        const auto road = VillageSociety::EscortRoad(VillageEconomy::CargoSource(slot),
                                                     VillageEconomy::CargoDestination(slot));
        double progress = 0, best = 1e100, result = 0;
        for (std::size_t i = 1; i < road.size(); ++i)
        {
            const double dx = road[i].x - road[i - 1].x, dy = road[i].y - road[i - 1].y,
                         squared = dx * dx + dy * dy;
            const double f = squared > .001
                                 ? (std::max)(0.0, (std::min)(1.0, ((p.x - road[i - 1].x) * dx +
                                                                    (p.y - road[i - 1].y) * dy) /
                                                                       squared))
                                 : 0;
            const double d = std::hypot(p.x - road[i - 1].x - dx * f, p.y - road[i - 1].y - dy * f);
            if (d < best)
            {
                best = d;
                result = progress + std::sqrt(squared) * f;
            }
            progress += std::sqrt(squared);
        }
        return result;
    }
};
