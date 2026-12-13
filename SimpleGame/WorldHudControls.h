#pragma once

#include "PlayerSkills.h"
#include <algorithm>
#include <cmath>

// One layout contract for drawing and hit testing. No gameplay or save state lives here.
class WorldHudControls
{
public:

    enum
    {
        SkillCount = static_cast<int>(PlayerSkills::Id::Count),
        Tonic = SkillCount,
        Rest,
        Report,
        Talk,
        Harvest,
        Count
    };

    struct Rect
    {
        float x = 0, y = 0, w = 0, h = 0;

        bool Contains(float px, float py) const
        {
            return px >= x && py >= y && px < x + w && py < y + h;
        }
    };

    struct Hotbar
    {
        float x, y, w, slot;
    };

    static Hotbar Bar(int width, int height)
    {
        const float slot = (std::max)(48.f, (std::min)(92.f, (width - 56.f) / SkillCount));
        const float w = slot * SkillCount + 6 * (SkillCount - 1);
        return {(width - w) / 2, height - 112.f, w, slot};
    }

    static Rect Button(int action, int width, int height)
    {
        if (action >= 0 && action < SkillCount)
        {
            const auto bar = Bar(width, height);
            return {bar.x + action * (bar.slot + 6), bar.y, bar.slot, 86};
        }
        if (action == Tonic)
        {
            return {228, 163, 88, 28};
        }
        if (action == Rest)
        {
            return {248, 30, 24, 25};
        }
        if (action == Report)
        {
            return {282, 30, 24, 25};
        }
        if (action == Talk)
        {
            const float w = (std::min)(660.f, width - 40.f);
            return {(width - w) / 2, height - (height < 620 ? 198.f : 218.f), w, 28};
        }
        if (action == Harvest)
        {
            return Button(Talk, width, height);
        }
        return {};
    }

    static Rect SaveWarning(int width)
    {
        const float w = (std::min)(720.f, width - 24.f);
        return {(width - w) / 2, 8, w, 42};
    }

    static Rect Tooltip(int action, int width, int height)
    {
        const auto button = Button(action, width, height);
        const float w = (std::min)(300.f, width - 24.f), h = 124;
        const float x =
            (std::max)(12.f, (std::min)(width - w - 12, button.x + button.w / 2 - w / 2));
        const float top = button.y >= h + 22 ? button.y - h - 10 : button.y + button.h + 10;
        return {x, (std::max)(12.f, (std::min)(height - h - 12, top)), w, h};
    }

    void Prepare(int width, int height, bool enabled, bool warning)
    {
        if (width != paintedWidth || height != paintedHeight || !enabled)
        {
            hovered = -1;
        }
        paintedWidth = width;
        paintedHeight = height;
        eligible = enabled && width >= 480 && height >= 480;
        saveWarning = warning;
        painted = false;
        drawn = false;
        talkAvailable = false;
        harvestAvailable = false;
        if (warning && SaveWarning(width).Contains(mouseX, mouseY))
        {
            hovered = -1;
        }
    }

    void MarkDrawn()
    {
        drawn = true;
    }

    void SetTalkAvailable(bool available)
    {
        talkAvailable = available;
        if (!available && hovered == Talk)
        {
            hovered = -1;
        }
    }

    void SetHarvestAvailable(bool available)
    {
        harvestAvailable = available;
        if (!available && hovered == Harvest)
        {
            hovered = -1;
        }
    }

    void Complete()
    {
        painted = eligible && drawn;
    }

    void Invalidate()
    {
        painted = false;
        hovered = -1;
        mouseX = mouseY = -1;
    }

    void Leave()
    {
        hovered = -1;
        mouseX = mouseY = -1;
    }

    int Hovered() const
    {
        return hovered;
    }

    void Hover(float x, float y, int width, int height)
    {
        const int action = Hit(x, y, width, height);
        mouseX = x;
        mouseY = y;
        hovered = action;
    }

    int Hit(float x, float y, int width, int height) const
    {
        if (!painted || !eligible || width != paintedWidth || height != paintedHeight ||
            !std::isfinite(x) || !std::isfinite(y) || x < 0 || y < 0 || x >= width || y >= height ||
            (saveWarning && SaveWarning(width).Contains(x, y)) ||
            (hovered >= 0 && Tooltip(hovered, width, height).Contains(x, y)))
        {
            return -1;
        }
        for (int i = 0; i < Count; ++i)
        {
            if (i == Talk && !talkAvailable)
            {
                continue;
            }
            if (i == Harvest && !harvestAvailable)
            {
                continue;
            }
            if (Button(i, width, height).Contains(x, y))
            {
                return i;
            }
        }
        return -1;
    }

private:

    bool painted = false, eligible = false, drawn = false, saveWarning = false;
    bool talkAvailable = false;
    bool harvestAvailable = false;
    int paintedWidth = 0, paintedHeight = 0, hovered = -1;
    float mouseX = -1, mouseY = -1;
};
