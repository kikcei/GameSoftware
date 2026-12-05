#pragma once

#include "GameUi.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

// Derived entirely from the saved world clock and position; never owns simulation or save state.
namespace WorldAtmosphere
{
    struct View
    {
        std::uint64_t day = 1;
        int hour = 8, minute = 0;
        double elapsed = 0, worldX = 0, worldY = 0;
        float daylight = .5f, rain = 0, mist = 0;
        bool indoor = false;
    };

    inline float Smooth(float value)
    {
        value = (std::max)(0.f, (std::min)(1.f, value));
        return value * value * (3 - 2 * value);
    }

    inline double Fraction(double value)
    {
        return value - std::floor(value);
    }

    inline std::uint64_t Mix(std::uint64_t value)
    {
        value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
        return value ^ (value >> 31);
    }

    struct Weather
    {
        float rain = 0, mist = 0;
    };

    inline Weather Sample(double x, double y, std::uint64_t epoch)
    {
        if (epoch == 0)
        {
            return {};
        }
        const double gx = x / 128, gy = y / 128;
        const auto cx = static_cast<std::int64_t>(std::floor(gx));
        const auto cy = static_cast<std::int64_t>(std::floor(gy));
        const float fx = Smooth(static_cast<float>(Fraction(gx)));
        const float fy = Smooth(static_cast<float>(Fraction(gy)));
        Weather result;
        for (int dy = 0; dy < 2; ++dy)
        {
            for (int dx = 0; dx < 2; ++dx)
            {
                const auto hash = Mix(static_cast<std::uint64_t>(cx + dx) * 0x9e3779b97f4a7c15ULL ^
                                      static_cast<std::uint64_t>(cy + dy) * 0xbf58476d1ce4e5b9ULL ^
                                      epoch * 0x94d049bb133111ebULL ^ 20260908ULL);
                const float weight = (dx ? fx : 1 - fx) * (dy ? fy : 1 - fy);
                if (hash % 4 == 2)
                {
                    result.mist += weight;
                }
                if (hash % 4 == 3)
                {
                    result.rain += weight;
                }
            }
        }
        return result;
    }

    inline View Evaluate(double elapsed, double x, double y, bool indoor)
    {
        View view;
        view.indoor = indoor;
        if (!std::isfinite(elapsed) || !std::isfinite(x) || !std::isfinite(y))
        {
            return view;
        }
        elapsed = (std::max)(0.0, (std::min)(1e12, elapsed));
        x = (std::max)(-1e15, (std::min)(1e15, x));
        y = (std::max)(-1e15, (std::min)(1e15, y));
        view.elapsed = elapsed;
        view.worldX = x;
        view.worldY = y;
        // One day lasts 720 world seconds; the shared saved clock's epoch is 08:00.
        const double calendar = elapsed + 240;
        view.day = static_cast<std::uint64_t>(std::floor(calendar / 720)) + 1;
        const int minute = static_cast<int>(std::floor(std::fmod(calendar, 720.0) * 2));
        view.hour = minute / 60;
        view.minute = minute % 60;
        view.daylight = Smooth(static_cast<float>(
            (std::max)(0.0, std::sin((std::fmod(calendar, 720.0) / 30 - 6) * 6.283185307 / 24))));
        if (!indoor)
        {
            const auto epoch = static_cast<std::uint64_t>(std::floor(elapsed / 180));
            const auto previous = Sample(x, y, epoch > 0 ? epoch - 1 : 0);
            const auto current = Sample(x, y, epoch);
            const float blend = Smooth(static_cast<float>(std::fmod(elapsed, 180.0) / 18));
            view.rain = (std::max)(
                0.f,
                (std::min)(1.f, (previous.rain + (current.rain - previous.rain) * blend) * 1.7f));
            view.mist = (std::max)(
                0.f,
                (std::min)(1.f, (previous.mist + (current.mist - previous.mist) * blend) * 1.6f));
        }
        return view;
    }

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
