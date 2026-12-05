#pragma once

#include "VillageEconomy.h"
#include <string>

// Requests are views of persisted stocks, shipments and cooperation, never a second inventory.
namespace VillageSupply
{
    struct Request
    {
        int village = -1;
        bool unlocked = false;
        unsigned item = 0, quantity = 0, need = 0, incoming = 0, target = 0;
        VillageTrade::Quote quote;

        bool Available() const
        {
            return unlocked && quantity != 0;
        }
    };

    inline unsigned Incoming(const VillageEconomy& economy, int village, unsigned item)
    {
        unsigned incoming = 0;
        const auto& shipments = economy.Shipments();
        for (std::size_t slot = 0; slot < shipments.size(); ++slot)
        {
            const auto& cargo = shipments[slot];
            if (static_cast<unsigned>(cargo.item) == item &&
                ((cargo.state == VillageEconomy::CargoState::Outbound &&
                  VillageEconomy::CargoDestination(slot) == village) ||
                 (cargo.state == VillageEconomy::CargoState::Returning &&
                  VillageEconomy::CargoSource(slot) == village)))
            {
                incoming += cargo.quantity;
            }
        }
        return incoming;
    }

    inline Request Current(const VillageEconomy& economy, const RpgProgress& player,
                           const VillageSociety& society, int village)
    {
        Request request;
        request.village = village;
        const auto* story = WorldStories::At(village);
        const auto* market = economy.At(village);
        if (!story || !market)
        {
            return request;
        }
        const auto* bond = society.bonds.Find(story->giver, story->partner);
        request.unlocked = player.Journal().Phase(story->id) == Quests::Phase::Completed && bond &&
                           bond->reconciled;
        if (!request.unlocked)
        {
            return request;
        }
        unsigned priority = 0;
        for (unsigned item = 0; item < 3; ++item)
        {
            const auto target = VillageEconomy::Industry(village).target[item];
            const auto incoming = Incoming(economy, village, item);
            const auto supply = market->stock[item] + incoming;
            if (supply >= target)
            {
                continue;
            }
            const auto need = target - supply;
            const auto score = need * 100 / target;
            if (!request.quantity || score > priority)
            {
                priority = score;
                request.item = item;
                request.need = need;
                request.incoming = incoming;
                request.target = target;
                request.quantity = need >= 5 ? 5u : 1u;
            }
        }
        if (request.Available())
        {
            request.quote =
                economy.GetQuote(player, society, village, request.item + 3, request.quantity);
        }
        return request;
    }

    inline std::string SourceHint(const Request& request, const VillageEconomy& economy,
                                  const RpgProgress& player, const VillageSociety& society)
    {
        int supplier = -1;
        unsigned total = 0;
        for (int village = 0; village < WorldStories::VillageCount; ++village)
        {
            if (village == request.village)
            {
                continue;
            }
            const auto quote =
                economy.GetQuote(player, society, village, request.item, request.quantity);
            if (quote.stock >= request.quantity && (supplier < 0 || quote.total < total))
            {
                supplier = village;
                total = quote.total;
            }
        }
        std::string hint = request.item == 0   ? "야외 약초 채집 · 3분 뒤 재생"
                           : request.item == 1 ? "수정에서 정수 채집 · 6분 뒤 재생"
                                               : "C 작업대에서 회복 영약 제작";
        if (supplier >= 0)
        {
            const auto post = VillageSociety::PostOffice(supplier);
            hint += "\n공급처: " + std::string(VillageSociety::Name(supplier)) + " 우체국 (" +
                    std::to_string(static_cast<int>(post.x)) + "," +
                    std::to_string(static_cast<int>(post.y)) + ") / " +
                    std::to_string(request.quantity) + "개 구매 표시가 " + std::to_string(total) +
                    "동전. 도착 시 재고·시세를 다시 확인하세요.";
        }
        return hint;
    }

    inline std::string Describe(const Request& request, const VillageEconomy& economy,
                                const RpgProgress& player, const VillageSociety& society)
    {
        if (!request.unlocked)
        {
            return "이 마을의 지역 의뢰를 보고하고 두 주민의 협력을 마치면 보급 요청을 확인할 수 "
                   "있습니다.";
        }
        if (!request.Available())
        {
            return "현재 창고와 도착 예정 물자로 필요한 보급이 확보됐습니다. 생산·소비와 실제 "
                   "배송에 따라 다음 요청이 생깁니다. M에서 다른 마을의 보급 표식을 살펴보세요.";
        }
        const auto post = VillageSociety::PostOffice(request.village);
        return std::string(VillageTrade::Name(static_cast<VillageTrade::Item>(request.item))) +
               " " + std::to_string(request.quantity) + "개 보급 요청\n창고 " +
               std::to_string(request.quote.stock) + " / 목표 " + std::to_string(request.target) +
               " · 도착 예정 " + std::to_string(request.incoming) + " · 미충족 " +
               std::to_string(request.need) + "개\n납품: " + VillageSociety::Name(request.village) +
               " 우체국 (" + std::to_string(static_cast<int>(post.x)) + "," +
               std::to_string(static_cast<int>(post.y)) + ") 교역 창구\n" +
               SourceHint(request, economy, player, society) +
               "\n납품은 현재 판매 시세로 정산하며 추가 경험치·의뢰 보상은 없습니다. "
               "창고가 채워지면 요청이 줄거나 다른 품목으로 바뀝니다. " +
               VillageTrade::Message(request.quote.status);
    }

    inline VillageTrade::Status Deliver(VillageEconomy& economy, RpgProgress& player,
                                        const VillageSociety& society, int actualVillage,
                                        const Request& displayed)
    {
        if (actualVillage < 0)
        {
            return VillageTrade::Status::NotAtShop;
        }
        if (!displayed.Available())
        {
            return VillageTrade::Status::PriceChanged;
        }
        if (actualVillage != displayed.village)
        {
            return VillageTrade::Status::NotAtShop;
        }
        const auto current = Current(economy, player, society, actualVillage);
        if (!current.Available() || current.item != displayed.item ||
            current.quantity != displayed.quantity || current.need != displayed.need ||
            current.incoming != displayed.incoming || displayed.quote.village != current.village ||
            displayed.quote.offer != current.quote.offer ||
            displayed.quote.quantity != current.quantity)
        {
            return VillageTrade::Status::PriceChanged;
        }
        // The existing transaction checks the shown price, inventory, wallet and storage again.
        return economy.Trade(player, society, actualVillage, displayed.quote);
    }
} // namespace VillageSupply
