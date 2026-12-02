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
        out << "VILLAGE_ECONOMY_V1 " << markets.size() << ' ' << accumulator << '\n';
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
    }

    bool Read(std::istream& in)
    {
        VillageEconomy loaded;
        std::string marker;
        std::size_t count = 0;
        if (!(in >> marker >> count >> loaded.accumulator) || marker != "VILLAGE_ECONOMY_V1" ||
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
        loaded.initialized = true;
        *this = std::move(loaded);
        return true;
    }

private:

    bool initialized = false;
    double accumulator = 0;
    std::array<Market, WorldStories::VillageCount> markets;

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
