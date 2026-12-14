#pragma once

#include "WorldServices.h"
#include <cmath>
#include <string>

// A session-only destination derived from the society's live position, never a second NPC owner.
namespace NpcGuide
{
    struct View
    {
        bool active = false, target = false, inTalkRange = false, leavingRuins = false;
        double x = 0, y = 0;
        std::string title, activity, direction;
    };

    inline View Evaluate(const WorldServices& services, int residentId)
    {
        View view;
        if (residentId < 0)
        {
            return view;
        }
        const auto& state = services.State();
        const auto* resident = state.society.FindResident(static_cast<unsigned>(residentId));
        if (!resident)
        {
            return view;
        }
        view.active = view.target = true;
        view.title = VillageSociety::ResidentName(*resident);
        view.activity = std::string(state.society.ActivityLabel(*resident)) + " · " +
                        VillageSociety::Name(resident->village);
        view.leavingRuins = state.journey.StageTwo();
        view.x = view.leavingRuins ? state.journey.OriginX() + 8 : resident->position.x;
        view.y = view.leavingRuins ? state.journey.OriginY() + 11 : resident->position.y;
        const double distance = std::hypot(view.x - services.WorldX(), view.y - services.WorldY());
        view.inTalkRange = !view.leavingRuins && distance < 2.4;
        view.direction = view.leavingRuins ? "입구 포털 E로 나간 뒤 주민에게 이동"
                         : view.inTalkRange
                             ? "E 대화 · 추적 인물 우선"
                             : "(" + std::to_string(std::llround(view.x)) + ", " +
                                   std::to_string(std::llround(view.y)) + ") · 직선 " +
                                   std::to_string(static_cast<long long>(std::ceil(distance))) +
                                   "타일";
        return view;
    }
} // namespace NpcGuide
