#pragma once

#include "Renderer.h"
#include "WorldEnvironment.h"
#include <cmath>
#include <cstdint>

// Presentation only: deterministic decoration never changes terrain, resources or collision.
namespace WorldScenery
{
    inline void Ground(Renderer& r, Point p, float scale, std::uint64_t hash,
                       const WorldEnvironment::View& environment, unsigned& budget)
    {
        if (scale < .7f || budget >= 160 || hash % 5 != 0)
        {
            return;
        }
        ++budget;
        const float wind = static_cast<float>(std::sin(
                               std::fmod(environment.elapsed, 2048.0) * 1.7 + hash % 317)) *
                           2;
        const float light = environment.daylight;
        const float sx = p.x + (static_cast<int>((hash >> 8) % 21) - 10) * scale;
        const float sy = p.y + (static_cast<int>((hash >> 16) % 11) - 5) * scale;
        if ((hash >> 24) % 9 == 0)
        {
            r.Ellipse(sx + 3 * scale, sy + 2 * scale, 9 * scale, 3 * scale,
                      Color(.025f, .045f, .05f, .25f));
            r.Triangle({sx - 7 * scale, sy}, {sx - 2 * scale, sy - 9 * scale},
                       {sx + 7 * scale, sy - 2 * scale},
                       Color(.34f + light * .12f, .39f + light * .1f, .39f));
            r.Triangle({sx - 7 * scale, sy}, {sx + 7 * scale, sy - 2 * scale},
                       {sx + 5 * scale, sy + 4 * scale}, Color(.22f, .28f, .29f));
            r.Line({sx - 2 * scale, sy - 8 * scale}, {sx + 5 * scale, sy - 3 * scale}, scale,
                   Color(.58f, .61f, .55f, .6f));
            return;
        }
        const bool flower = (hash >> 24) % 7 == 1;
        for (int blade = 0; blade < 3; ++blade)
        {
            const float x = sx + (blade - 1) * 4 * scale;
            const float h = (5 + (hash >> (blade * 5)) % 6) * scale;
            const Point tip{x + (wind + blade - 1) * scale, sy - h};
            r.Triangle({x - scale, sy + scale}, tip, {x + 2 * scale, sy},
                       Color(.22f + light * .12f, .36f + light * .19f, .21f + light * .06f));
            r.Line({x, sy}, tip, scale * .7f, Color(.55f, .65f, .32f, .6f));
            if (flower)
            {
                const Color petals = blade % 2 ? Color(.81f, .63f, .84f) : Color(.96f, .81f, .57f);
                r.Ellipse(tip.x - 1.5f * scale, tip.y, 2 * scale, 1.5f * scale, petals);
                r.Ellipse(tip.x + 1.5f * scale, tip.y, 2 * scale, 1.5f * scale, petals);
                r.Ellipse(tip.x, tip.y - scale, scale, scale, Color(.98f, .9f, .55f));
            }
        }
    }

    inline void Shadow(Renderer& r, Point p, float scale, float height,
                       const WorldEnvironment::View& view)
    {
        const float day = view.indoor ? .25f : view.daylight;
        const double clock = view.hour + view.minute / 60.0;
        const float direction =
            view.indoor ? .6f : static_cast<float>(std::cos((clock - 6) * 3.141592654 / 12));
        const float length = height * scale * (view.indoor ? .22f : .25f + .55f * (1 - day));
        const float endX = p.x + direction * length, endY = p.y + length * .35f;
        const float width = height * .17f * scale;
        const Color shade(.025f, .035f, .06f, (.18f + day * .12f) * (1 - view.rain * .5f));
        r.Quad({p.x - width, p.y}, {p.x + width, p.y}, {endX + width * .6f, endY},
               {endX - width * .6f, endY}, shade);
        r.Ellipse(p.x, p.y + 2 * scale, width * 1.2f, 4 * scale, Color(.025f, .03f, .04f, .22f));
    }

    inline void Sky(Renderer& r, const WorldEnvironment::View& view, int width, int height,
                    float focus)
    {
        if (view.indoor)
        {
            return;
        }
        const float hour = view.hour + view.minute / 60.f;
        const float sunset =
            (std::max)(0.f, 1 - std::abs(hour - 18.f) / 2.2f) * (1 - view.rain * .8f);
        for (int band = 0; band < 8 && sunset > .001f; ++band)
        {
            const float fraction = band / 7.f;
            r.Rect(0, height * band / 8.f, static_cast<float>(width), height / 8.f + 1,
                   Color(.9f - fraction * .18f, .35f + fraction * .2f, .46f - fraction * .22f,
                         sunset * (.055f + .025f * fraction) * focus));
        }
        if (sunset > .1f)
        {
            for (int ray = 0; ray < 4; ++ray)
            {
                const float x = width * (.15f + ray * .22f);
                r.Quad({x, 0}, {x + width * .025f, 0},
                       {x + width * .25f, static_cast<float>(height)},
                       {x + width * .13f, static_cast<float>(height)},
                       Color(1, .72f, .4f, sunset * .035f * focus));
            }
        }
    }

    inline void Calamity(Renderer& r, const WorldEnvironment::View& view, int width, int height,
                         float danger)
    {
        if (danger <= 0 || view.indoor)
        {
            return;
        }
        const float w = static_cast<float>(width), h = static_cast<float>(height);
        r.Rect(0, 0, w, h, Color(.13f, .025f, .16f, danger * .08f));
        for (int band = 0; band < 5; ++band)
        {
            const float alpha = danger * .025f * (5 - band);
            r.Rect(band * 8.f, 0, 8, h, Color(.6f, .08f, .11f, alpha));
            r.Rect(w - (band + 1) * 8.f, 0, 8, h, Color(.6f, .08f, .11f, alpha));
        }
        const double time = std::fmod(view.elapsed, 2048.0);
        for (unsigned i = 0; i < 20; ++i)
        {
            const auto seed = WorldEnvironment::Mix(i + 9317);
            const float x = static_cast<float>(WorldEnvironment::Fraction((seed % 65536) / 65536.0 +
                                                                          time * .013)) *
                            w;
            const float y = static_cast<float>(WorldEnvironment::Fraction(
                                (seed >> 16) % 65536 / 65536.0 - time * .035)) *
                            h;
            r.Ellipse(x, y, 1.5f, 2.5f, Color(.95f, .34f, .18f, danger * .3f, .6f));
        }
    }
} // namespace WorldScenery
