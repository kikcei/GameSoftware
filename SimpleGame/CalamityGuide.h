#pragma once

#include "WorldServices.h"
#include <algorithm>
#include <cmath>
#include <string>

// Read-only guidance derived from the existing raid clock and actual combat area.
namespace CalamityGuide
{
    enum class Phase
    {
        None,
        Imminent,
        Exposed,
        Sheltered,
        Elsewhere
    };

    struct View
    {
        Phase phase = Phase::None;
        bool urgent = false, target = false;
        double x = 0, y = 0;
        long long seconds = 0, stormSeconds = 0;
        std::string title, task, direction;
    };

    inline View Evaluate(const WorldServices& services)
    {
        View view;
        const auto& state = services.State();
        const auto& raid = state.livingWorld.calamity;
        const double now = state.regrowth.Elapsed();
        if (state.journey.StageTwo())
        {
            return view;
        }
        if (!raid.active)
        {
            // A due raid can still be waiting for a valid outdoor spawn; do not promise a spawn.
            if (raid.due <= 0 || raid.due - now > 60)
            {
                return view;
            }
            view.phase = Phase::Imminent;
            view.seconds = static_cast<long long>(std::ceil((std::max)(0.0, raid.due - now)));
            view.urgent = services.InHunting();
            view.title = "재앙 출현 임박";
            view.task = view.seconds > 0 ? "침공 예정까지 약 " + std::to_string(view.seconds) + "초"
                                         : "야외 출현 대기 · 탐험 시 주의";
            view.direction = "R 광장 귀환 · 야영지는 재앙 대피소가 아닙니다";
            return view;
        }
        if (raid.until <= now)
        {
            return view;
        }
        view.seconds = static_cast<long long>(std::ceil(raid.until - now));
        if (raid.region != state.journey.ActiveRegion())
        {
            view.phase = Phase::Elsewhere;
            view.title = "다른 지역에 마왕 침공 중";
            view.task = "퇴각까지 약 " + std::to_string(view.seconds) + "초 · Y 위치 확인";
            return view;
        }
        if (!services.InHunting())
        {
            view.phase = Phase::Sheltered;
            view.title = "재앙 영향권 밖";
            view.task = "퇴각까지 약 " + std::to_string(view.seconds) + "초 · 야외 진입 주의";
            return view;
        }
        view.phase = Phase::Exposed;
        view.urgent = true;
        view.title = "재앙의 마왕 · 대피 권고";
        view.task = "퇴각까지 약 " + std::to_string(view.seconds) + "초 · R 광장 귀환";
        view.stormSeconds =
            static_cast<long long>(std::ceil((std::max)(0.0, raid.nextStorm - now)));
        view.direction = "외부 원정에는 안전 성문이 없습니다. R로 귀환하세요";
        if (!state.journey.Away())
        {
            const double ex = LevelOneMap::VillageEast - 1., ey = LevelOneMap::EastGateY;
            const double sx = LevelOneMap::SouthGateX, sy = LevelOneMap::VillageSouth - 1.;
            const bool east = std::hypot(services.WorldX() - ex, services.WorldY() - ey) <=
                              std::hypot(services.WorldX() - sx, services.WorldY() - sy);
            view.target = true;
            view.x = east ? ex : sx;
            view.y = east ? ey : sy;
            view.direction = std::string(east ? "동문 안쪽" : "남문 안쪽") + " 방향 · " +
                             std::to_string(static_cast<long long>(std::ceil(std::hypot(
                                 services.WorldX() - view.x, services.WorldY() - view.y)))) +
                             "타일";
        }
        return view;
    }
} // namespace CalamityGuide
