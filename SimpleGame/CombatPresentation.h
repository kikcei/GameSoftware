#pragma once

#include "GameUi.h"
#include "LevelOneCombat.h"
#include <cmath>

// Bounded procedural effects reuse the primitive renderer; no texture loads during combat.
namespace CombatPresentation
{
    template <typename Project>
    void Circle(Renderer& r, Project project, double x, double y, double radius, Color tint)
    {
        constexpr int segments = 32;
        for (int i = 0; i < segments; ++i)
        {
            const double a = i * 6.283185307 / segments, b = (i + 1) * 6.283185307 / segments;
            r.Line(project(x + std::cos(a) * radius, y + std::sin(a) * radius),
                   project(x + std::cos(b) * radius, y + std::sin(b) * radius), 2, tint);
        }
    }

    template <typename Project>
    void Telegraph(Renderer& r, const LevelOneCombat::Enemy& enemy, const LevelOneMap& map,
                   Project project)
    {
        using Pattern = BossTactics::Pattern;
        const Color danger(1, .29f, .16f, .85f, .65f);
        const float progress = 1 - enemy.telegraph / BossAttackTiming::Windup;
        const double dx = enemy.aimX - enemy.x, dy = enemy.aimY - enemy.y;
        const double length = std::hypot(dx, dy), angle = std::atan2(dy, dx);
        if (enemy.pattern == Pattern::Charge && length > .01)
        {
            const double distance = (std::min)(length, 3.15);
            const double nx = dx / length, ny = dy / length;
            const auto a = project(enemy.x - ny * .8, enemy.y + nx * .8);
            const auto b = project(enemy.x + ny * .8, enemy.y - nx * .8);
            const auto c =
                project(enemy.x + nx * distance + ny * .8, enemy.y + ny * distance - nx * .8);
            const auto d =
                project(enemy.x + nx * distance - ny * .8, enemy.y + ny * distance + nx * .8);
            r.Quad(a, b, c, d, Color(1, .22f, .1f, .12f + progress * .12f));
            r.Line(a, d, 2, danger);
            r.Line(b, c, 2, danger);
            r.Line(c, d, 3, danger);
        }
        else if (enemy.pattern == Pattern::Volley || enemy.pattern == Pattern::Ring)
        {
            const bool ring = enemy.pattern == Pattern::Ring;
            for (int i = 0; i < (ring ? 12 : 5); ++i)
            {
                const double direction =
                    ring ? angle + i * 6.283185307 / 12 : angle + (i - 2) * .18;
                r.Line(
                    project(enemy.x + std::cos(direction) * .7, enemy.y + std::sin(direction) * .7),
                    project(enemy.x + std::cos(direction) * (ring ? 2.8 : 8),
                            enemy.y + std::sin(direction) * (ring ? 2.8 : 8)),
                    2, danger);
            }
            Circle(r, project, enemy.x, enemy.y, .7 + progress, danger);
        }
        else
        {
            const bool sweep = enemy.pattern == Pattern::Sweep;
            const double ox[] = {0, -1.6, 1.6}, oy[] = {0, 1.2, -1.2};
            for (int i = 0; i < (sweep ? 1 : 3); ++i)
            {
                const double x = sweep ? enemy.x : enemy.aimX + ox[i],
                             y = sweep ? enemy.y : enemy.aimY + oy[i];
                if (!map.CombatArea(x, y, .24) ||
                    (enemy.bossArena >= 0 ? !LevelOneMap::InBossArena(enemy.bossArena, x, y)
                                          : LevelOneMap::BossArenaAt(x, y) >= 0) ||
                    !map.IsWalkable(x, y, .24))
                {
                    continue;
                }
                const double radius = sweep ? 2.1 : .85;
                Circle(r, project, x, y, radius, danger);
                Circle(r, project, x, y, radius * (.15 + progress * .85), Color(1, .7f, .3f, .6f));
            }
        }
    }

    template <typename Project>
    void Skill(Renderer& r, PlayerSkills::Id id, Project project, double x, double y, double fromX,
               double fromY, float remaining)
    {
        const float alpha = (std::min)(1.f, remaining / .45f);
        const float age = 1 - alpha;
        const Color tint = id == PlayerSkills::Id::Dash ? Color(.35f, .9f, 1, alpha, 1.4f)
                                                        : Color(.78f, .6f, 1, alpha, 1.5f);
        if (id == PlayerSkills::Id::Dash)
        {
            r.Line(project(fromX, fromY), project(x, y), 4, tint);
            for (int i = 0; i < 5; ++i)
            {
                const double t = i / 4.0;
                const auto p = project(fromX + (x - fromX) * t, fromY + (y - fromY) * t);
                r.Ellipse(p.x, p.y - 20, 6 + i, 13 + i,
                          Color(tint.r, tint.g, tint.b, alpha * .14f, .4f));
            }
        }
        else
        {
            Circle(r, project, x, y, .3 + age * 2.7, tint);
            Circle(r, project, x, y, .2 + age * 1.7, Color(1, .9f, .65f, alpha));
            for (int i = 0; i < 8; ++i)
            {
                const double angle = i * 6.283185307 / 8;
                r.Line(project(x + std::cos(angle) * age * 2, y + std::sin(angle) * age * 2),
                       project(x + std::cos(angle) * age * 3, y + std::sin(angle) * age * 3), 3,
                       tint);
            }
        }
    }
} // namespace CombatPresentation
