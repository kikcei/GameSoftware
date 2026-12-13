#pragma once

#include "RpgProgress.h"
#include "VillageSociety.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <istream>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// Seven bounded markets. Simulation, displayed quotes and atomic trades share these rules.
class VillageEconomy
{
public:

    struct Profile
    {
        const char* specialty;
        std::array<unsigned, 3> target, basePrice;
        unsigned herbOutput, essenceOutput, brewBatches;
        std::array<unsigned, 3> demand;
    };

    struct Market
    {
        std::array<unsigned, 3> stock = {}, produced = {}, consumed = {};
    };

    enum class CargoState
    {
        Empty,
        Outbound,
        Returning
    };

    struct Cargo
    {
        VillageTrade::Item item = VillageTrade::Item::Herb;
        unsigned quantity = 0;
        CargoState state = CargoState::Empty;
        unsigned separated = 0; // Subset of quantity, never an additional stock owner.
    };

    struct TransportEvent
    {
        std::string type, message;
        int village = 0;
        unsigned courier = 0;
        unsigned delivered = 0;
    };

    static constexpr std::size_t CourierCount = WorldStories::VillageCount * 2;

    static unsigned CourierId(std::size_t slot)
    {
        return static_cast<unsigned>(slot / 2) * WorldStories::InitialPopulation +
               static_cast<unsigned>(slot % 2);
    }

    static int CargoSource(std::size_t slot)
    {
        return static_cast<int>(slot / 2);
    }

    static int CargoDestination(std::size_t slot)
    {
        return CargoSource(slot) + (slot % 2 == 0 ? 1 : -1);
    }

    static unsigned CargoLimit(VillageTrade::Item item)
    {
        return item == VillageTrade::Item::Herb      ? 6u
               : item == VillageTrade::Item::Essence ? 3u
                                                     : 2u;
    }

    static int CourierSlot(unsigned id)
    {
        const unsigned village = id / WorldStories::InitialPopulation;
        const unsigned local = id % WorldStories::InitialPopulation;
        return village < WorldStories::VillageCount && local < 2
                   ? static_cast<int>(village * 2 + local)
                   : -1;
    }

    const std::array<Cargo, CourierCount>& Shipments() const
    {
        return cargo;
    }

    const Cargo* CargoFor(unsigned courier) const
    {
        const int slot = CourierSlot(courier);
        return slot >= 0 && cargo[slot].quantity ? &cargo[slot] : nullptr;
    }

    bool SeparateCargo(int slot, VillageTrade::Item item, unsigned expectedQuantity,
                       unsigned amount)
    {
        if (slot < 0 || slot >= static_cast<int>(cargo.size()))
        {
            return false;
        }
        auto& load = cargo[slot];
        if (load.state != CargoState::Outbound || load.item != item || load.separated ||
            load.quantity != expectedQuantity || !amount || amount > 2 || amount >= load.quantity)
        {
            return false;
        }
        load.separated = amount;
        return true;
    }

    bool RestoreCargo(int slot, VillageTrade::Item item, unsigned expectedSeparated,
                      unsigned amount)
    {
        if (slot < 0 || slot >= static_cast<int>(cargo.size()))
        {
            return false;
        }
        auto& load = cargo[slot];
        if (load.state == CargoState::Empty || load.item != item ||
            load.separated != expectedSeparated || !amount || amount > load.separated)
        {
            return false;
        }
        load.separated -= amount;
        return true;
    }

    std::string CargoDescription(unsigned courier) const
    {
        const auto* load = CargoFor(courier);
        if (!load)
        {
            return "공동 물자 없음. 두 이웃 마을의 중재와 여유 재고·부족 품목이 맞으면 출발 때 "
                   "싣습니다.";
        }
        const auto slot = static_cast<std::size_t>(CourierSlot(courier));
        return std::string(load->state == CargoState::Returning ? "반송 중: " : "운송 중: ") +
               VillageTrade::Name(load->item) + " " + std::to_string(load->quantity) + "개 → " +
               VillageSociety::Name(load->state == CargoState::Returning ? CargoSource(slot)
                                                                         : CargoDestination(slot)) +
               (load->separated ? " / 현장 회수·인계 대기 " + std::to_string(load->separated) + "개"
                                : "");
    }

    std::string TransportSummary(int village, const VillageSociety* society = nullptr) const
    {
        std::string result;
        for (std::size_t slot = 0; slot < cargo.size(); ++slot)
        {
            if (cargo[slot].quantity &&
                (CargoSource(slot) == village || CargoDestination(slot) == village))
            {
                const auto* carrier = society ? society->FindResident(CourierId(slot)) : nullptr;
                result += (carrier ? VillageSociety::ResidentName(*carrier) : "우편 배달부") +
                          " / " + CargoDescription(CourierId(slot)) + "\n";
            }
        }
        return result.empty() ? "운송 물자 없음. 이웃 두 마을을 중재하면 여유 재고를 실어 나릅니다."
                              : result;
    }

    bool ValidateCargo(const VillageSociety& society) const
    {
        for (std::size_t slot = 0; slot < cargo.size(); ++slot)
        {
            if (!cargo[slot].quantity)
            {
                continue;
            }
            const auto* carrier = society.FindResident(CourierId(slot));
            if (!carrier || !carrier->courier || carrier->village != CargoSource(slot) ||
                carrier->state == VillageSociety::State::Migrating ||
                ((carrier->state == VillageSociety::State::CourierOut ||
                  carrier->state == VillageSociety::State::CourierBack) &&
                 carrier->destination != CargoDestination(slot)) ||
                (cargo[slot].state == CargoState::Outbound &&
                 carrier->state != VillageSociety::State::CourierOut))
            {
                return false;
            }
        }
        return true;
    }

    bool HandleCourierEvent(const VillageSociety::Event& event, const VillageSociety& society,
                            TransportEvent& report)
    {
        // Consume the authentic, ordered events from the same bounded society update before saving.
        if (!initialized || event.resident < 0 ||
            (event.type != "letter_sent" && event.type != "letter_delivered"))
        {
            return false;
        }
        const int index = CourierSlot(static_cast<unsigned>(event.resident));
        if (index < 0)
        {
            return false;
        }
        const auto slot = static_cast<std::size_t>(index);
        const int source = CargoSource(slot), destination = CargoDestination(slot);
        const auto* carrier = society.FindResident(static_cast<unsigned>(event.resident));
        if (!carrier || !carrier->courier || carrier->village != source || destination < 0 ||
            destination >= WorldStories::VillageCount || carrier->destination != destination)
        {
            return false;
        }
        auto& load = cargo[slot];
        if (event.type == "letter_sent")
        {
            if (load.quantity || event.village != source ||
                carrier->state != VillageSociety::State::CourierOut ||
                !Cooperating(source, society) || !Cooperating(destination, society))
            {
                return false;
            }
            unsigned bestQuantity = 0, bestNeed = 0;
            VillageTrade::Item selected = VillageTrade::Item::Herb;
            for (unsigned item = 0; item < 3; ++item)
            {
                const auto kind = static_cast<VillageTrade::Item>(item);
                const unsigned available =
                    markets[source].stock[item] > Industry(source).target[item]
                        ? markets[source].stock[item] - Industry(source).target[item]
                        : 0;
                unsigned promised = 0;
                for (std::size_t other = 0; other < cargo.size(); ++other)
                {
                    if (cargo[other].state == CargoState::Outbound && cargo[other].item == kind &&
                        CargoDestination(other) == destination)
                    {
                        promised += cargo[other].quantity;
                    }
                }
                const unsigned supply = markets[destination].stock[item] + promised;
                const unsigned need = supply < Industry(destination).target[item]
                                          ? Industry(destination).target[item] - supply
                                          : 0;
                const unsigned quantity = (std::min)(CargoLimit(kind), (std::min)(available, need));
                const unsigned priority = need * 100 / Industry(destination).target[item];
                if (quantity && (!bestQuantity || priority > bestNeed))
                {
                    selected = kind;
                    bestQuantity = quantity;
                    bestNeed = priority;
                }
            }
            if (!bestQuantity)
            {
                return false;
            }
            load = {selected, bestQuantity, CargoState::Outbound};
            markets[source].stock[static_cast<unsigned>(selected)] -= bestQuantity;
            report = {"cargo_departed", CargoDescription(carrier->id), source, carrier->id};
            return true;
        }
        if (load.state != CargoState::Outbound || event.village != destination ||
            carrier->state != VillageSociety::State::CourierBack)
        {
            return false;
        }
        const auto item = load.item;
        const unsigned delivered = Add(markets[destination].stock[static_cast<unsigned>(item)],
                                       load.quantity - load.separated, item);
        load.quantity -= delivered;
        if (load.quantity)
        {
            load.state = CargoState::Returning;
        }
        else
        {
            load = {};
        }
        report = {delivered ? "cargo_delivered" : "cargo_return_pending",
                  std::string(VillageTrade::Name(item)) + " " + std::to_string(delivered) +
                      "개 도착 / " + VillageSociety::Name(destination) +
                      (load.quantity
                           ? " / 창고 공간 부족, " + std::to_string(load.quantity) + "개 반송"
                           : ""),
                  destination, carrier->id, delivered};
        return true;
    }

    std::vector<TransportEvent> RecoverReturnedCargo(const VillageSociety& society)
    {
        std::vector<TransportEvent> reports;
        if (!initialized)
        {
            return reports;
        }
        for (std::size_t slot = 0; slot < cargo.size(); ++slot)
        {
            auto& load = cargo[slot];
            if (load.state != CargoState::Returning)
            {
                continue;
            }
            const auto* carrier = society.FindResident(CourierId(slot));
            const int source = CargoSource(slot);
            if (!carrier || !carrier->courier || carrier->village != source ||
                carrier->state == VillageSociety::State::Migrating ||
                carrier->state == VillageSociety::State::CourierOut ||
                carrier->state == VillageSociety::State::CourierBack ||
                VillageSociety::At(carrier->position.x, carrier->position.y) != source)
            {
                continue;
            }
            const auto item = load.item;
            const unsigned returned = Add(markets[source].stock[static_cast<unsigned>(item)],
                                          load.quantity - load.separated, item);
            if (!returned)
            {
                continue;
            }
            load.quantity -= returned;
            if (!load.quantity)
            {
                load = {};
            }
            reports.push_back(
                {"cargo_returned",
                 std::string(VillageTrade::Name(item)) + " " + std::to_string(returned) +
                     "개를 출발 창고에 돌려놓았습니다." +
                     (load.quantity ? " 남은 물자는 창고 공간이 생길 때까지 보관합니다." : ""),
                 source, carrier->id});
        }
        return reports;
    }

    static const Profile& Industry(int village)
    {
        static const std::array<Profile, WorldStories::VillageCount> profiles{
            {{"치료품과 약초", {{60, 24, 12}}, {{5, 12, 30}}, 8, 3, 1, {{3, 1, 2}}},
             {"상단의 재료 공급", {{80, 40, 16}}, {{5, 11, 28}}, 5, 3, 1, {{4, 2, 2}}},
             {"주술 정수", {{40, 60, 12}}, {{6, 8, 32}}, 6, 8, 1, {{3, 3, 2}}},
             {"회복 영약", {{60, 28, 24}}, {{5, 13, 21}}, 8, 4, 4, {{4, 1, 2}}},
             {"약초 수확", {{120, 20, 10}}, {{3, 13, 31}}, 16, 2, 1, {{3, 1, 2}}},
             {"나루의 생활 물자", {{48, 20, 12}}, {{7, 16, 36}}, 4, 2, 1, {{6, 3, 3}}},
             {"정수 정제", {{50, 44, 16}}, {{6, 10, 33}}, 6, 6, 2, {{3, 3, 2}}}}};
        return profiles[village >= 0 && village < WorldStories::VillageCount ? village : 0];
    }

    static unsigned StorageLimit(VillageTrade::Item item)
    {
        return item == VillageTrade::Item::Herb      ? 240u
               : item == VillageTrade::Item::Essence ? 120u
                                                     : 60u;
    }

    void Initialize()
    {
        if (!initialized)
        {
            for (int village = 0; village < WorldStories::VillageCount; ++village)
            {
                markets[village].stock = Industry(village).target;
            }
            initialized = true;
        }
    }

    const Market* At(int village) const
    {
        return initialized && village >= 0 && village < WorldStories::VillageCount
                   ? &markets[village]
                   : nullptr;
    }

    double NextCycle() const
    {
        return 30 - accumulator;
    }

    VillageTrade::Quote GetQuote(const RpgProgress& player, const VillageSociety& society,
                                 int village, unsigned offerIndex, unsigned quantity) const
    {
        using namespace VillageTrade;
        Quote quote;
        quote.village = village;
        quote.offer = offerIndex;
        quote.quantity = quantity;
        const auto* market = At(village);
        const auto* offer = Find(offerIndex);
        if (!market || !offer || !ValidQuantity(quantity))
        {
            return quote;
        }
        const auto index = static_cast<unsigned>(offer->item);
        quote.stock = market->stock[index];
        quote.capacity = StorageLimit(offer->item);
        // Unavailable batches show a hypothetical quote, but never bypass the stock checks below.
        quote.minimumPrice = MaxUnitPrice;
        for (unsigned unit = 0; unit < quantity; ++unit)
        {
            // A sale restores a stock level whose matching purchase price is used at a discount.
            // Thus buying then immediately reselling any batch cannot profit from its own scarcity.
            const unsigned stock = offer->buying ? (quote.stock > unit ? quote.stock - unit : 0)
                                                 : quote.stock + unit + 1;
            const unsigned buyPrice = BuyPrice(society, village, offer->item, stock);
            const unsigned price = offer->buying ? buyPrice : (std::max)(1u, buyPrice * 7 / 10);
            quote.total += price;
            quote.minimumPrice = (std::min)(quote.minimumPrice, price);
            quote.maximumPrice = (std::max)(quote.maximumPrice, price);
        }
        quote.status = offer->buying && quantity > quote.stock ? Status::OutOfStock
                       : !offer->buying && quantity > quote.capacity - quote.stock
                           ? Status::MarketFull
                           : player.CheckTrade(offerIndex, quantity, quote.total);
        return quote;
    }

    VillageTrade::Status Trade(RpgProgress& player, const VillageSociety& society,
                               int actualVillage, const VillageTrade::Quote& displayed)
    {
        using namespace VillageTrade;
        if (actualVillage < 0 || actualVillage != displayed.village)
        {
            return Status::NotAtShop;
        }
        const auto current =
            GetQuote(player, society, actualVillage, displayed.offer, displayed.quantity);
        if (current.status != Status::Ready)
        {
            return current.status;
        }
        if (displayed.status != Status::Ready || displayed.total != current.total)
        {
            return Status::PriceChanged;
        }
        if (!player.Trade(current.offer, current.quantity, current.total))
        {
            return Status::InvalidRequest;
        }
        auto& stock =
            markets[actualVillage].stock[static_cast<unsigned>(Find(current.offer)->item)];
        if (Find(current.offer)->buying)
        {
            stock -= current.quantity;
        }
        else
        {
            stock += current.quantity;
        }
        return Status::Ready;
    }

    bool Update(float dt, const VillageSociety& society)
    {
        if (!initialized || !std::isfinite(dt) || dt <= 0)
        {
            return false;
        }
        accumulator += dt;
        if (accumulator < 30)
        {
            return false;
        }
        std::array<unsigned, WorldStories::VillageCount> population = {};
        for (const auto& resident : society.residents)
        {
            ++population[resident.village];
        }
        while (accumulator >= 30)
        {
            accumulator -= 30;
            for (int village = 0; village < WorldStories::VillageCount; ++village)
            {
                Cycle(village, population[village], society);
            }
        }
        return true;
    }

    void Write(std::ostream& out) const
    {
        out << "VILLAGE_ECONOMY_V2 " << markets.size() << ' ' << accumulator << '\n';
        for (std::size_t village = 0; village < markets.size(); ++village)
        {
            out << village;
            for (const auto* values :
                 {&markets[village].stock, &markets[village].produced, &markets[village].consumed})
            {
                for (unsigned value : *values)
                {
                    out << ' ' << value;
                }
            }
            out << '\n';
        }
        out << "COURIER_CARGO_V2 " << cargo.size() << '\n';
        for (std::size_t slot = 0; slot < cargo.size(); ++slot)
        {
            out << slot << ' ' << static_cast<unsigned>(cargo[slot].item) << ' '
                << cargo[slot].quantity << ' ' << static_cast<unsigned>(cargo[slot].state) << ' '
                << cargo[slot].separated << '\n';
        }
    }

    bool Read(std::istream& in)
    {
        VillageEconomy loaded;
        std::string marker;
        std::size_t count = 0;
        if (!(in >> marker >> count >> loaded.accumulator) ||
            (marker != "VILLAGE_ECONOMY_V1" && marker != "VILLAGE_ECONOMY_V2") ||
            count != loaded.markets.size() || !std::isfinite(loaded.accumulator) ||
            loaded.accumulator < 0 || loaded.accumulator >= 30)
        {
            return false;
        }
        for (std::size_t village = 0; village < count; ++village)
        {
            std::size_t id = 0;
            if (!(in >> id) || id != village)
            {
                return false;
            }
            auto& market = loaded.markets[village];
            for (auto* values : {&market.stock, &market.produced, &market.consumed})
            {
                for (unsigned item = 0; item < values->size(); ++item)
                {
                    if (!(in >> (*values)[item]) ||
                        (*values)[item] > StorageLimit(static_cast<VillageTrade::Item>(item)))
                    {
                        return false;
                    }
                }
            }
        }
        if (marker == "VILLAGE_ECONOMY_V2")
        {
            if (!(in >> marker >> count) ||
                (marker != "COURIER_CARGO_V1" && marker != "COURIER_CARGO_V2") ||
                count != loaded.cargo.size())
            {
                return false;
            }
            const bool recovery = marker == "COURIER_CARGO_V2";
            for (std::size_t slot = 0; slot < loaded.cargo.size(); ++slot)
            {
                unsigned id = 0, item = 0, quantity = 0, state = 0, separated = 0;
                if (!(in >> id >> item >> quantity >> state) || (recovery && !(in >> separated)) ||
                    separated > quantity || separated > 2 || id != slot || item > 2 || state > 2 ||
                    (quantity == 0 && (item != 0 || state != 0)) ||
                    (quantity != 0 &&
                     (state == 0 || quantity > CargoLimit(static_cast<VillageTrade::Item>(item)) ||
                      CargoDestination(slot) < 0 ||
                      CargoDestination(slot) >= WorldStories::VillageCount)))
                {
                    return false;
                }
                loaded.cargo[slot] = {static_cast<VillageTrade::Item>(item), quantity,
                                      static_cast<CargoState>(state), separated};
            }
        }
        loaded.initialized = true;
        *this = std::move(loaded);
        return true;
    }

private:

    bool initialized = false;
    double accumulator = 0;
    std::array<Market, WorldStories::VillageCount> markets;
    std::array<Cargo, CourierCount> cargo;

    static bool Cooperating(int village, const VillageSociety& society)
    {
        const auto* story = WorldStories::At(village);
        if (!story)
        {
            return false;
        }
        const auto* bond = society.bonds.Find(story->giver, story->partner);
        return bond && bond->reconciled;
    }

    unsigned BuyPrice(const VillageSociety& society, int village, VillageTrade::Item item,
                      unsigned stock) const
    {
        const auto& profile = Industry(village);
        const auto index = static_cast<unsigned>(item);
        const auto& local = society.boards[village][village];
        const int target = static_cast<int>(profile.target[index]);
        int percent = 100 + (target - static_cast<int>(stock)) * 35 / target +
                      (50 - local.safety) / 5 + (50 - local.trade) / 10;
        if (item == VillageTrade::Item::Essence)
        {
            percent += (50 - local.arcane) / 10;
        }
        percent = (std::max)(50, (std::min)(160, percent));
        return (std::min)(
            VillageTrade::MaxUnitPrice,
            (std::max)(1u, (profile.basePrice[index] * static_cast<unsigned>(percent) + 99) / 100));
    }

    static unsigned Add(unsigned& stock, unsigned amount, VillageTrade::Item item)
    {
        const unsigned accepted = (std::min)(amount, StorageLimit(item) - stock);
        stock += accepted;
        return accepted;
    }

    void Cycle(int village, unsigned population, const VillageSociety& society)
    {
        auto& market = markets[village];
        market.produced = {};
        market.consumed = {};
        const auto& profile = Industry(village);
        const auto& local = society.boards[village][village];
        const auto& story = *WorldStories::At(village);
        const auto* bond = society.bonds.Find(story.giver, story.partner);
        const bool cooperating = bond && bond->reconciled;
        unsigned herbs = profile.herbOutput + (cooperating ? 2u : 0u);
        unsigned essence =
            profile.essenceOutput + (cooperating ? 1u : 0u) + (local.arcane >= 70 ? 1u : 0u);
        if (local.safety < 45)
        {
            herbs = (herbs + 1) / 2;
            essence = (essence + 1) / 2;
        }
        market.produced[0] = Add(market.stock[0], herbs, VillageTrade::Item::Herb);
        market.produced[1] = Add(market.stock[1], essence, VillageTrade::Item::Essence);
        unsigned brew = (std::min)(profile.brewBatches + (cooperating ? 1u : 0u),
                                   (std::min)(market.stock[0] / 2, market.stock[1]));
        brew = (std::min)(brew, StorageLimit(VillageTrade::Item::Tonic) - market.stock[2]);
        market.stock[0] -= 2 * brew;
        market.stock[1] -= brew;
        market.stock[2] += brew;
        market.produced[2] = brew;
        market.consumed[0] = 2 * brew;
        market.consumed[1] = brew;
        for (unsigned item = 0; item < 3; ++item)
        {
            const unsigned demand = (profile.demand[item] * population + 49) / 50;
            const unsigned used = (std::min)(market.stock[item], demand);
            market.stock[item] -= used;
            market.consumed[item] += used;
        }
    }
};
