#pragma once

#include "WorldServices.h"
#include <cmath>
#include <string>

// Travel unlocks come only from existing settlement records. No new saved state or rewards.
namespace CampTravel
{
    struct Plan
    {
        RegionMemories::Key region{0, 0};
        bool village = false, ready = false;
        double x = 40, y = 40;
        std::string name, reason;
    };

    inline bool Clear(const LevelOneCombat& combat, double x, double y, double distance)
    {
        for (const auto& enemy : combat.enemies)
        {
            if (enemy.health > 0 && (!enemy.boss || enemy.worldBoss || combat.bossAwakened) &&
                std::hypot(enemy.x - x, enemy.y - y) <= distance)
            {
                return false;
            }
        }
        for (const auto& projectile : combat.projectiles)
        {
            if (projectile.hostile && projectile.remaining > 0 &&
                std::hypot(projectile.x - x, projectile.y - y) <= distance + projectile.radius)
            {
                return false;
            }
        }
        return true;
    }

    inline Plan Evaluate(const WorldServices& services, std::size_t index, bool village)
    {
        Plan plan;
        plan.village = village;
        const auto& state = services.State();
        const auto& memories = state.journey.Memories();
        const auto* record = memories.At(index);
        if (!record)
        {
            plan.reason = "먼저 외부 지역을 탐험하고 공동 야영지를 정착시키세요.";
            return plan;
        }
        plan.region = village ? RegionMemories::Key{0, 0} : record->region;
        if (village)
        {
            const int destination = memories.Destination(record->region);
            const auto post = VillageSociety::PostOffice(destination);
            plan.x = post.x;
            plan.y = VillageSociety::StreetY - 1.65;
            plan.name = std::string(VillageSociety::Name(destination)) + " 우체국 앞";
        }
        else
        {
            plan.name = std::string(memories.EventName(record->region)) + " (" +
                        std::to_string(record->region.first) + "," +
                        std::to_string(record->region.second) + ")";
        }
        if (record->phase != RegionMemories::Phase::Settled)
        {
            plan.reason = "신호대 복구 → 재방문 요청 → 지정 마을에 결과 전달을 마치면 해금됩니다.";
        }
        else if (!state.CanSave() || state.combat.PlayerDead())
        {
            plan.reason = "저장 상태와 생존 상태를 확인하세요.";
        }
        else if (state.journey.StageTwo())
        {
            plan.reason = "연금원에서는 이용할 수 없습니다. 입구 포털로 마을에 돌아오세요.";
        }
        else if (village && record->region != state.journey.ActiveRegion())
        {
            plan.reason = "이 야영지의 신호대에서 연결 마을로 출발할 수 있습니다.";
        }
        else if (!village && record->region == state.journey.ActiveRegion())
        {
            plan.reason = "이미 이 지역에 있습니다. 걸어서 신호대로 이동하세요.";
        }
        else
        {
            const auto* origin = memories.Find(state.journey.ActiveRegion());
            const bool camp =
                origin && origin->phase == RegionMemories::Phase::Settled && services.NearCamp();
            const bool station = !state.journey.Away() && !services.InHunting() &&
                                 services.RegionalQuestVillage() >= 0;
            if (!camp && !station)
            {
                plan.reason = "마을 우체국/잿빛 게시판 또는 정착한 야영지 신호대에서 출발하세요.";
            }
            else if (!Clear(state.combat, services.CombatX(), services.CombatY(), 8))
            {
                plan.reason = "주변 8타일의 적과 적대 발사체/위험물을 먼저 정리하세요.";
            }
            else
            {
                plan.ready = true;
                plan.reason = "무료 · 체력/마력 회복·추가 보상 없음. 보호막·회피 효과 해제. 도착지 "
                              "안전 재확인.";
            }
        }
        return plan;
    }

    inline bool Landing(const LevelOneMap& map, const LevelOneCombat& combat, Plan& plan)
    {
        if (plan.village)
        {
            return map.IsWalkable(plan.x, plan.y) && Clear(combat, plan.x, plan.y, 8);
        }
        // Search the beacon and its four carved approach roads; never move or remove enemies.
        for (int radius = 0; radius <= 8; radius += 2)
        {
            const int dx[] = {radius, -radius, 0, 0};
            const int dy[] = {0, 0, radius, -radius};
            for (int direction = 0; direction < (radius ? 4 : 1); ++direction)
            {
                const double x = 40 + dx[direction], y = 40 + dy[direction];
                if (map.IsWalkable(x, y) && LevelOneMap::BossArenaAt(x, y) < 0 &&
                    Clear(combat, x, y, 8))
                {
                    plan.x = x;
                    plan.y = y;
                    return true;
                }
            }
        }
        return false;
    }
} // namespace CampTravel
