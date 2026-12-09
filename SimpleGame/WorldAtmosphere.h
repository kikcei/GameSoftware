#pragma once

#include "GameUi.h"
#include "WorldEnvironment.h"
#include "WorldScenery.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

// Derived entirely from the saved world clock and position; never owns simulation or save state.
namespace WorldAtmosphere
{
    using WorldEnvironment::Evaluate;
    using WorldEnvironment::Fraction;
    using WorldEnvironment::Mix;
    using WorldEnvironment::View;

    inline const char* WeatherName(const View& view)
    {
        return view.indoor         ? "연금원 실내"
               : view.rain >= .25f ? "비"
               : view.mist >= .25f ? "안개"
                                   : "맑음";
    }

    inline std::string Clock(const View& view)
    {
        return std::to_string(100 + view.hour).substr(1) + ":" +
               std::to_string(100 + view.minute).substr(1);
    }

    inline void DrawStatusIcon(Renderer& r, const View& view, float x, float y, Color tint)
    {
        if (view.indoor)
        {
            GameUi::Icon(r, GameUi::Glyph::Crystal, x, y, 5, tint);
        }
        else if (view.rain >= .25f)
        {
            r.Triangle({x, y - 5}, {x - 3, y + 1}, {x + 3, y + 1}, tint);
            r.Ellipse(x, y + 1, 3, 3, tint);
        }
        else if (view.mist >= .25f)
        {
            for (int i = -1; i <= 1; ++i)
            {
                r.Line({x - 5 + (i == 0 ? 0.f : 1.f), y + i * 3}, {x + 5, y + i * 3}, 1, tint);
            }
        }
        else
        {
            GameUi::Icon(r, GameUi::Glyph::Star, x, y, 5, tint);
        }
    }

    inline std::string Advice(const View& view)
    {
        const std::string prefix = "지금은 " + Clock(view) + "입니다. ";
        if (view.indoor)
        {
            return prefix + "연금원에는 먼지가 떠다닙니다. 봉인의 불빛을 살펴보세요.";
        }
        if (view.rain >= .25f)
        {
            return prefix + "이 동네에는 비가 내립니다. 길에서 우체국의 등불을 찾으세요.";
        }
        if (view.mist >= .25f)
        {
            return prefix + "안개가 끼었습니다. 마을길의 등불과 M 경로를 살펴보세요.";
        }
        if (view.daylight < .25f)
        {
            return prefix + "해가 기울었습니다. 등불을 따라 마을의 소식을 살펴보세요.";
        }
        return prefix + "아직 밝은 시간입니다. 가까운 정원과 길을 둘러보세요.";
    }

    inline void Draw(Renderer& r, const View& view, int width, int height, float zoom,
                     bool combatFocus)
    {
        if (width <= 0 || height <= 0)
        {
            return;
        }
        const float w = static_cast<float>(width), h = static_cast<float>(height);
        const float focus = combatFocus ? .35f : 1.f;
        WorldScenery::Sky(r, view, width, height, focus);
        const double time = std::fmod(view.elapsed, 1024.0);
        if (view.indoor)
        {
            r.Rect(0, 0, w, h, Color(.24f, .2f, .32f, .025f * focus));
        }
        else
        {
            if (view.daylight < .999f)
            {
                r.Rect(0, 0, w, h, Color(.1f, .18f, .35f, (1 - view.daylight) * .12f * focus));
            }
            if (view.daylight > .001f)
            {
                r.Rect(0, 0, w, h, Color(.9f, .68f, .35f, view.daylight * .025f * focus));
            }
            const float fog = (view.mist * .08f + view.rain * .02f) * focus;
            if (fog > .001f)
            {
                for (int band = 0; band < 12; ++band)
                {
                    r.Rect(0, band * h / 12, w, h / 12 + 1,
                           Color(.46f, .51f, .56f, fog * (1 - band / 24.f)));
                }
            }
            const int drops = static_cast<int>(64 * view.rain);
            for (int i = 0; i < drops; ++i)
            {
                const float x = static_cast<float>(Fraction((Mix(i + 21) % 65536) / 65536.0 +
                                                            time * (4 + i % 5) / 1024)) *
                                w;
                const float y = static_cast<float>(Fraction((Mix(i + 187) % 65536) / 65536.0 +
                                                            time * (3 + i % 4) / 4)) *
                                h;
                const float length = 8.f + i % 4 * 3;
                r.Line({x, y}, {x - length * .28f, y + length}, 1,
                       Color(.64f, .78f, .9f, .22f * view.rain * focus));
            }
        }
        const float motes = view.indoor ? .24f : (1 - view.daylight) * (1 - view.rain) * .22f;
        if (motes > .025f)
        {
            const double parallaxX = (view.worldX - view.worldY) * 48 * zoom / w;
            const double parallaxY = (view.worldX + view.worldY) * 24 * zoom / h;
            for (int i = 0; i < 20; ++i)
            {
                const float x = static_cast<float>(Fraction((Mix(i + 899) % 65536) / 65536.0 +
                                                            time / 256 - parallaxX)) *
                                w;
                const float y = static_cast<float>(Fraction((Mix(i + 400) % 65536) / 65536.0 -
                                                            time / 1024 - parallaxY)) *
                                h;
                const float glow =
                    static_cast<float>(.5 + .5 * std::sin(time * 6.283185307 / 4 + i));
                r.Ellipse(x, y, 1 + glow, 1 + glow,
                          Color(.84f, .85f, .53f, motes * glow * focus, .4f));
            }
        }
    }
} // namespace WorldAtmosphere
