#pragma once

#include "CampTravel.h"
#include "VillageSupply.h"

// A settled beacon is another counter for its linked village's existing stock and sale rules.
namespace CampSupply
{
    struct Offer
    {
        RegionMemories::Key region{0, 0};
        unsigned visits = 0, bosses = 0, kind = 0;
        bool settled = false, counter = false;
        VillageSupply::Request request;
        std::string access;

        bool Ready() const
        {
            return counter && request.Available() &&
                   request.quote.status == VillageTrade::Status::Ready;
        }
    };

    inline const char* Role(unsigned kind)
    {
        return kind == 0 ? "씨앗 보관소 관리인" : kind == 1 ? "숲 기록 학자" : "교류 전령";
    }

    inline Offer Current(const WorldServices& services, const RegionMemories::Key& region)
    {
        Offer offer;
        offer.region = region;
        const auto& state = services.State();
        const auto& memories = state.journey.Memories();
        const auto* record = memories.Find(region);
        if (!record || record->phase != RegionMemories::Phase::Settled)
        {
            offer.access =
                "신호대의 후속 요청을 돕고 지정 마을에 결과를 전달하면 보급 창구가 열립니다.";
            return offer;
        }
        offer.settled = true;
        offer.visits = record->visits;
        offer.bosses = record->bosses;
        offer.kind = memories.Kind(region);
        offer.request = VillageSupply::Current(state.economy, state.rpg, state.society,
                                               memories.Destination(region));
        if (state.journey.ActiveRegion() != region || !services.NearCamp())
        {
            offer.access = "이 지역의 신호대 2.6타일 안에서 방문객과 보급함을 이용하세요.";
        }
        else if (!state.CanSave() || state.combat.PlayerDead())
        {
            offer.access = "저장 상태와 생존 상태를 확인한 뒤 보급함을 이용하세요.";
        }
        else if (!CampTravel::Clear(state.combat, services.CombatX(), services.CombatY(), 8))
        {
            offer.access = "주변 8타일의 적·적대 발사체/위험물을 먼저 정리하세요.";
        }
        else
        {
            offer.counter = true;
            offer.access =
                "신호대 보급함에서 연결 마을 창고로 즉시 납품합니다. 마을 판매 시세로 정산합니다.";
        }
        return offer;
    }

    inline std::string Briefing(const Offer& offer)
    {
        if (!offer.settled)
        {
            return offer.access;
        }
        unsigned defeated = 0;
        for (int arena = 0; arena < LevelOneMap::BossArenaCount; ++arena)
        {
            defeated += (offer.bosses & (1u << arena)) != 0;
        }
        const auto* story = WorldStories::At(offer.request.village);
        std::string text =
            std::string(Role(offer.kind)) + ": 이곳을 " + std::to_string(offer.visits) +
            "번 찾았군요. 당신이 남긴 보스 " + std::to_string(defeated) +
            "/3 처치 기록과 우리가 세운 야영지는 남아 있어요. " +
            VillageSociety::Name(offer.request.village) + "의 보급을 함께 살펴봅시다. ";
        if (!offer.request.unlocked && story)
        {
            return text + story->giverName + "와(과) " + story->partnerName +
                   "의 지역 의뢰를 보고하고 두 사람의 협력을 먼저 이어 주세요. 마을에서도 같은 "
                   "보급 창고를 씁니다.";
        }
        if (!offer.request.Available())
        {
            return text + "창고와 도착 예정 물자로 지금 필요한 보급이 확보됐어요. 마을이 물자를 "
                          "쓰거나 배송이 끝나면 다시 찾아주세요.";
        }
        return text + VillageTrade::Name(static_cast<VillageTrade::Item>(offer.request.item)) +
               " " + std::to_string(offer.request.quantity) + "개가 필요해요. 이미 오는 물자는 " +
               std::to_string(offer.request.incoming) +
               "개로 계산했어요. 아래 납품 항목에서 재료와 정산액을 확인하세요.";
    }

    inline std::string Describe(const Offer& offer, const VillageEconomy& economy,
                                const RpgProgress& player, const VillageSociety& society)
    {
        if (!offer.settled)
        {
            return offer.access;
        }
        if (!offer.request.Available())
        {
            return Briefing(offer) + "\n" + offer.access;
        }
        const auto& request = offer.request;
        return std::string(VillageSociety::Name(request.village)) + " 연결 보급\n" +
               VillageTrade::Name(static_cast<VillageTrade::Item>(request.item)) + " " +
               std::to_string(request.quantity) + "개 / 정산 +" +
               std::to_string(request.quote.total) + "동전\n창고 " +
               std::to_string(request.quote.stock) + " / 목표 " + std::to_string(request.target) +
               " / 도착 예정 " + std::to_string(request.incoming) + " / 미충족 " +
               std::to_string(request.need) + "개\n" + offer.access + "\n" +
               VillageSupply::SourceHint(request, economy, player, society) +
               "\n다른 야영지·마을 창구도 같은 재고와 도착 예정 물자를 사용합니다. 추가 "
               "경험치·의뢰 보상은 없습니다. " +
               VillageTrade::Message(request.quote.status);
    }

    inline VillageTrade::Status Deliver(VillageEconomy& economy, RpgProgress& player,
                                        const VillageSociety& society, const Offer& current,
                                        const Offer& displayed)
    {
        if (!current.counter || !current.settled)
        {
            return VillageTrade::Status::NotAtShop;
        }
        if (!displayed.counter || current.region != displayed.region ||
            current.request.village != displayed.request.village)
        {
            return VillageTrade::Status::PriceChanged;
        }
        return VillageSupply::Deliver(economy, player, society, current.request.village,
                                      displayed.request);
    }
} // namespace CampSupply
