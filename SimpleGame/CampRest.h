#pragma once

#include "CampTravel.h"
#include <algorithm>
#include <string>

// Rest unlocks come from existing safe towns and settled camp records; no saved rest state.
namespace CampRest
{
    constexpr float Duration = 4.f;

    struct Place
    {
        bool ready = false;
        int village = -1;
        std::string reason;
    };

    inline Place Evaluate(const WorldServices& services)
    {
        Place place;
        const auto& state = services.State();
        if (!state.CanSave() || state.combat.PlayerDead())
        {
            place.reason = "생존 상태와 저장 상태를 확인한 뒤 휴식하세요.";
            return place;
        }
        if (state.journey.StageTwo())
        {
            place.reason = "연금원에서는 휴식할 수 없습니다. R로 광장에 귀환하세요.";
            return place;
        }
        if (state.combat.HurtFlash() > 0)
        {
            place.reason = "최근 피해를 받았습니다. 안전을 확보한 뒤 휴식하세요.";
            return place;
        }
        const int village = VillageSociety::At(services.WorldX(), services.WorldY());
        if (village >= 0 && !services.InHunting())
        {
            place.ready = true;
            place.village = village;
            return place;
        }
        if (!services.NearCamp())
        {
            place.reason = "마을의 비전투 구역이나 정착한 야영지에서 5로 휴식하세요.";
            return place;
        }
        const auto& memories = state.journey.Memories();
        const auto* record = memories.At(memories.IndexOf(state.journey.ActiveRegion()));
        if (!record || record->phase != RegionMemories::Phase::Settled)
        {
            place.reason = "먼저 야영지 재방문 요청과 연결 마을의 결과 전달을 마치세요.";
            return place;
        }
        const auto& raid = state.livingWorld.calamity;
        const double now = state.regrowth.Elapsed();
        if ((raid.active && raid.until > now && raid.region == state.journey.ActiveRegion()) ||
            (!raid.active && raid.due > 0 && raid.due - now <= 10))
        {
            place.reason = "재앙 출현·침공 중인 야영지는 위험합니다. R로 광장에 귀환하세요.";
            return place;
        }
        const double distance = (std::max)(8.0, state.combat.AttackRange() + 2.0);
        if (!CampTravel::Clear(state.combat, services.CombatX(), services.CombatY(), distance))
        {
            place.reason = "적이나 적대 투사체가 가깝습니다. 주변을 정리한 뒤 휴식하세요.";
            return place;
        }
        place.ready = true;
        return place;
    }
} // namespace CampRest
