#pragma once

#include "WorldServices.h"
#include "VillageSupply.h"
#include <cmath>
#include <cstdint>
#include <string>

// Session-only guidance. The existing request, inventory and crafting rules remain authoritative.
namespace SupplyGuide
{
    struct Goal
    {
        bool active = false, camp = false;
        int village = -1;
        RegionMemories::Key region{0, 0};

        bool Matches(bool fromCamp, int town, const RegionMemories::Key& key = {0, 0}) const
        {
            return active && camp == fromCamp && village == town && (!camp || region == key);
        }
    };

    enum class Step
    {
        None,
        Locked,
        Secured,
        Herb,
        Essence,
        Craft,
        Deliver,
        LeaveRuins
    };

    struct View
    {
        Step step = Step::None;
        VillageSupply::Request request;
        unsigned owned = 0, required = 0;
        bool target = false;
        double x = 0, y = 0;
        std::string title, task, direction;

        bool Gathering() const
        {
            return step == Step::Herb || step == Step::Essence;
        }
    };

    struct Node
    {
        bool valid = false, ready = false;
        std::int64_t cx = 0, cy = 0;
        int index = 0;
        double x = 0, y = 0, distance = 0, remaining = 0;
    };

    inline void Locate(View& view, const WorldServices& services)
    {
        if (view.target)
        {
            view.direction =
                "(" + std::to_string(static_cast<long long>(std::llround(view.x))) + "," +
                std::to_string(static_cast<long long>(std::llround(view.y))) + ") · " +
                std::to_string(static_cast<long long>(std::ceil(
                    std::hypot(view.x - services.WorldX(), view.y - services.WorldY())))) +
                "타일";
        }
    }

    inline View Evaluate(const WorldServices& services, const Goal& goal)
    {
        View view;
        if (!goal.active)
        {
            return view;
        }
        const auto& state = services.State();
        const auto& player = state.rpg;
        view.title = std::string(VillageSociety::Name(goal.village)) + " 보급 길잡이";
        view.request = VillageSupply::Current(state.economy, player, state.society, goal.village);
        if (!view.request.unlocked)
        {
            view.step = Step::Locked;
            view.task = "이 마을의 지역 의뢰와 두 주민의 협력이 필요합니다.";
            view.direction = "L 지역 의뢰 · U 길잡이 해제";
            return view;
        }
        if (!view.request.Available())
        {
            view.step = Step::Secured;
            view.task = "현재 창고·도착 예정 물자로 보급이 확보됐습니다.";
            view.direction = "다음 부족 물자가 생기면 안내를 갱신합니다.";
            return view;
        }
        view.required = view.request.quantity;
        view.owned = player.ItemCount(static_cast<VillageTrade::Item>(view.request.item));
        if (state.journey.StageTwo())
        {
            view.step = Step::LeaveRuins;
            view.task = "입구 포털 E로 마을에 돌아온 뒤 보급을 준비하세요.";
            view.target = true;
            view.x = state.journey.OriginX() + 8;
            view.y = state.journey.OriginY() + 11;
        }
        else if (view.owned >= view.required)
        {
            view.step = Step::Deliver;
            view.task =
                std::string(
                    VillageTrade::Name(static_cast<VillageTrade::Item>(view.request.item))) +
                " 준비 완료 · " + (goal.camp ? "신호대 E에서 납품" : "우체국 L의 마을 보급");
            view.target = true;
            if (goal.camp)
            {
                view.x = static_cast<double>(goal.region.first * LevelOneMap::Size) + 40;
                view.y = static_cast<double>(goal.region.second * LevelOneMap::Size) + 40;
            }
            else
            {
                const auto post = VillageSociety::PostOffice(goal.village);
                view.x = post.x;
                view.y = post.y;
            }
        }
        else
        {
            view.step = view.request.item == 0 ? Step::Herb : Step::Essence;
            if (view.request.item == 2)
            {
                const unsigned missing = view.required - view.owned;
                const auto cost = RpgProgress::RecipeMaterials(RpgProgress::Recipe::Tonic);
                if (player.Herbs() < missing * cost.herbs)
                {
                    view.step = Step::Herb;
                    view.required = missing * cost.herbs;
                    view.owned = player.Herbs();
                }
                else if (player.Essence() < missing * cost.essence)
                {
                    view.step = Step::Essence;
                    view.required = missing * cost.essence;
                    view.owned = player.Essence();
                }
                else
                {
                    view.step = Step::Craft;
                    view.target = true;
                    view.x = std::hypot(services.WorldX() - 23, services.WorldY() - 7) <=
                                     std::hypot(services.WorldX() - 30, services.WorldY() - 7)
                                 ? 23
                                 : 30;
                    view.y = 7;
                    view.task = "C 작업대에서 회복 영약 " + std::to_string(missing) + "개 제작";
                }
            }
            if (view.Gathering())
            {
                view.task = std::string(view.step == Step::Herb ? "약초 " : "정수 ") +
                            std::to_string(view.owned) + "/" + std::to_string(view.required) +
                            " · 가까이서 E 채집";
                view.direction = "주변 지형을 이동하며 채집 지점을 찾아보세요.";
            }
        }
        Locate(view, services);
        return view;
    }

    inline void Consider(Node& best, const Node& candidate)
    {
        if (candidate.valid &&
            (!best.valid || (candidate.ready && !best.ready) ||
             (candidate.ready == best.ready && candidate.distance < best.distance)))
        {
            best = candidate;
        }
    }

    inline void AttachResource(View& view, const Node& node, const WorldServices& services)
    {
        if (!node.valid || !view.Gathering())
        {
            return;
        }
        view.target = true;
        view.x = node.x;
        view.y = node.y;
        Locate(view, services);
        if (!node.ready)
        {
            view.direction = "근처 재생 대기 " +
                             std::to_string(static_cast<int>(std::ceil(node.remaining))) +
                             "초 · 이동하며 다른 곳도 탐색";
        }
    }
} // namespace SupplyGuide
