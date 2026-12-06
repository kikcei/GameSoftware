#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Shared saved-clock environment math, independent of rendering and live simulation.
namespace WorldEnvironment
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

} // namespace WorldEnvironment
