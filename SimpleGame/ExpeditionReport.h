#pragma once

#include "WorldServices.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

// One session-only outing and one result. Observing a report never grants or collects loot.
class ExpeditionReport
{
public:

    enum class Reason
    {
        Return,
        Defeat,
        Walk,
        Travel
    };

    struct Stats
    {
        int level = 1, weapon = 0, kills = 0;
        std::array<unsigned, 4> items{{0, 0, 0, 0}}; // Coins, herbs, essence, tonics.
    };

    struct Summary
    {
        bool valid = false;
        Reason reason = Reason::Return;
        Stats before, after;
        int regularKills = 0;
        std::array<std::int64_t, 4> changes{{0, 0, 0, 0}};
    };

    void BeginIfExploring(const WorldServices& services)
    {
        const auto& state = services.State();
        if (active || !state.CanSave() || state.combat.PlayerDead() ||
            (!services.InHunting() && !state.journey.Away()))
        {
            return;
        }
        start = Capture(services);
        active = true;
        remaining = 0;
        pinned = false;
    }

    void Finish(const WorldServices& services, Reason reason)
    {
        if (!active)
        {
            return;
        }
        summary.valid = true;
        summary.reason = reason;
        summary.before = start;
        summary.after = Capture(services);
        summary.regularKills = (std::max)(0, summary.after.kills - start.kills);
        for (std::size_t i = 0; i < summary.changes.size(); ++i)
        {
            // Cast before subtracting so consuming the last tonic cannot wrap unsigned values.
            summary.changes[i] = static_cast<std::int64_t>(summary.after.items[i]) -
                                 static_cast<std::int64_t>(start.items[i]);
        }
        active = false;
        remaining = 12;
        pinned = false;
    }

    void FinishIfTown(const WorldServices& services, Reason reason)
    {
        if (active && !services.State().journey.Away() && !services.InHunting() &&
            VillageSociety::At(services.WorldX(), services.WorldY()) >= 0)
        {
            Finish(services, reason);
        }
    }

    void Update(float dt)
    {
        if (std::isfinite(dt) && dt > 0)
        {
            remaining = (std::max)(0.f, remaining - (std::min)(dt, .05f));
        }
    }

    const Summary* Visible() const
    {
        return summary.valid && (pinned || remaining > 0) ? &summary : nullptr;
    }

    bool HasSummary() const
    {
        return summary.valid;
    }

    bool Toggle()
    {
        if (!summary.valid)
        {
            return false;
        }
        pinned = !Visible();
        remaining = 0;
        return true;
    }

    static std::string Change(std::int64_t value)
    {
        return (value > 0 ? "+" : "") + std::to_string(value);
    }

private:

    bool active = false, pinned = false;
    float remaining = 0;
    Stats start;
    Summary summary;

    static Stats Capture(const WorldServices& services)
    {
        const auto& state = services.State();
        return {state.combat.level,
                state.combat.weaponRank,
                state.combat.kills,
                {{state.rpg.Coins(), state.rpg.Herbs(), state.rpg.Essence(), state.rpg.Tonics()}}};
    }
};
