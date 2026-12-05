#pragma once

#include "Renderer.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

// Screen-space ornaments use the existing primitive/font batches, without asset loading.
namespace GameUi
{
    inline Color Ink()
    {
        return Color(.075f, .066f, .084f, .96f);
    }

    inline Color Paper()
    {
        return Color(.91f, .85f, .71f);
    }

    inline Color Muted()
    {
        return Color(.63f, .62f, .57f);
    }

    inline Color Gold()
    {
        return Color(.77f, .59f, .33f);
    }

    inline Color Sage()
    {
        return Color(.49f, .78f, .66f);
    }

    inline Color Violet()
    {
        return Color(.68f, .55f, .83f);
    }

    inline Color Danger()
    {
        return Color(.93f, .49f, .37f);
    }

    enum class Glyph
    {
        Flask,
        Herb,
        Crystal,
        Coin,
        Bolt,
        Shield,
        Reclaim,
        Blade,
        Book,
        Compass,
        Talk,
        Home,
        Star,
        Check,
        Lock
    };

    inline void Text(Renderer& r, float x, float y, const std::string& value, Color tint,
                     float width, float scale = 1.f)
    {
        const auto fitted = r.FitText(value, (std::max)(0.f, width) / scale);
        const auto transform = r.canvasTransform;
        r.canvasTransform.x += x * transform.scale;
        r.canvasTransform.y += y * transform.scale;
        r.canvasTransform.scale *= scale;
        r.Text(0, 0, fitted.c_str(), tint);
        r.canvasTransform = transform;
    }

    inline void Diamond(Renderer& r, float x, float y, float size, Color tint)
    {
        r.Quad({x, y - size}, {x + size, y}, {x, y + size}, {x - size, y}, tint);
    }

    inline void Ring(Renderer& r, float x, float y, float radius, Color tint, int sides = 16)
    {
        for (int i = 0; i < sides; ++i)
        {
            const float a = i * 6.2831853f / sides, b = (i + 1) * 6.2831853f / sides;
            r.Line({x + std::cos(a) * radius, y + std::sin(a) * radius},
                   {x + std::cos(b) * radius, y + std::sin(b) * radius}, 1.f, tint);
        }
    }

    inline void Panel(Renderer& r, float x, float y, float w, float h, Color edge = Gold())
    {
        if (w < 16 || h < 16)
        {
            return;
        }
        r.Rect(x + 4, y + 5, w, h, Color(0, 0, 0, .25f));
        r.Rect(x + 6, y, w - 12, h, Ink());
        r.Rect(x, y + 6, w, h - 12, Ink());
        r.Triangle({x, y + 6}, {x + 6, y + 6}, {x + 6, y}, Ink());
        r.Triangle({x + w - 6, y}, {x + w - 6, y + 6}, {x + w, y + 6}, Ink());
        r.Triangle({x, y + h - 6}, {x + 6, y + h - 6}, {x + 6, y + h}, Ink());
        r.Triangle({x + w - 6, y + h}, {x + w - 6, y + h - 6}, {x + w, y + h - 6}, Ink());
        r.Line({x + 8, y}, {x + w - 8, y}, 1, edge);
        r.Line({x + 8, y + h}, {x + w - 8, y + h}, 1, edge);
        for (float side : {x, x + w})
        {
            r.Line({side, y + 8}, {side, y + 22}, 1, edge);
            r.Line({side, y + h - 22}, {side, y + h - 8}, 1, edge);
        }
        Diamond(r, x + w / 2, y, 3, edge);
    }

    inline void Bar(Renderer& r, float x, float y, float w, float h, float value, Color tint)
    {
        const float fill = (std::max)(0.f, (std::min)(1.f, value));
        r.Rect(x, y, w, h, Color(.17f, .14f, .18f));
        if (fill > 0)
        {
            r.Rect(x, y, w * fill, h, tint);
            r.Rect(x, y, w * fill, 1, Paper());
        }
        Diamond(r, x, y + h / 2, 3, Gold());
    }

    inline void Icon(Renderer& r, Glyph glyph, float x, float y, float size, Color tint)
    {
        const auto p = [=](float a, float b)
        {
            return Point{x + a * size, y + b * size};
        };
        const auto line = [&](float a, float b, float c, float d)
        {
            r.Line(p(a, b), p(c, d), (std::max)(1.f, size * .09f), tint);
        };
        switch (glyph)
        {
        case Glyph::Flask:
            line(-.23f, -.8f, .23f, -.8f);
            line(-.16f, -.8f, -.16f, -.35f);
            line(.16f, -.8f, .16f, -.35f);
            line(-.16f, -.35f, -.6f, .5f);
            line(.16f, -.35f, .6f, .5f);
            line(-.6f, .5f, .6f, .5f);
            line(-.42f, .16f, .42f, .16f);
            break;
        case Glyph::Herb:
            line(-.2f, .7f, .25f, -.65f);
            r.Ellipse(x - size * .22f, y, size * .32f, size * .15f, tint);
            r.Ellipse(x + size * .31f, y - size * .32f, size * .3f, size * .15f, tint);
            break;
        case Glyph::Crystal:
            r.Quad(p(0, -.8f), p(.48f, -.15f), p(0, .75f), p(-.48f, -.15f), tint);
            line(0, -.5f, 0, .4f);
            break;
        case Glyph::Coin:
            Ring(r, x, y, size * .65f, tint);
            line(-.22f, -.3f, .22f, -.3f);
            line(0, -.35f, 0, .35f);
            line(-.22f, .3f, .22f, .3f);
            break;
        case Glyph::Bolt:
            r.Triangle(p(.2f, -.85f), p(-.55f, .05f), p(.22f, .05f), tint);
            r.Triangle(p(-.22f, -.05f), p(.55f, -.05f), p(-.2f, .85f), tint);
            break;
        case Glyph::Shield:
            line(-.6f, -.6f, .6f, -.6f);
            line(-.6f, -.6f, -.4f, .3f);
            line(.6f, -.6f, .4f, .3f);
            line(-.4f, .3f, 0, .75f);
            line(.4f, .3f, 0, .75f);
            line(0, -.35f, 0, .35f);
            break;
        case Glyph::Reclaim:
            Ring(r, x, y, size * .65f, tint, 12);
            line(0, -.4f, 0, .4f);
            line(-.4f, 0, .4f, 0);
            break;
        case Glyph::Blade:
            line(-.5f, .6f, .55f, -.65f);
            line(-.55f, .1f, 0, .55f);
            r.Triangle(p(.55f, -.8f), p(.55f, -.22f), p(.1f, -.55f), tint);
            break;
        case Glyph::Book:
            line(0, -.5f, 0, .65f);
            line(-.7f, -.65f, 0, -.5f);
            line(.7f, -.65f, 0, -.5f);
            line(-.7f, -.65f, -.7f, .5f);
            line(.7f, -.65f, .7f, .5f);
            line(-.7f, .5f, 0, .65f);
            line(.7f, .5f, 0, .65f);
            break;
        case Glyph::Compass:
            Ring(r, x, y, size * .8f, tint);
            r.Triangle(p(.3f, -.6f), p(.18f, .18f), p(-.3f, .6f), tint);
            line(-.18f, -.18f, .3f, -.6f);
            break;
        case Glyph::Talk:
            Ring(r, x, y - size * .1f, size * .65f, tint, 8);
            line(-.3f, .45f, -.5f, .8f);
            line(-.5f, .8f, .15f, .52f);
            for (int i = -1; i <= 1; ++i)
            {
                Diamond(r, x + i * size * .27f, y - size * .1f, 1.5f, tint);
            }
            break;
        case Glyph::Home:
            line(-.7f, -.1f, 0, -.75f);
            line(0, -.75f, .7f, -.1f);
            line(-.5f, -.2f, -.5f, .65f);
            line(.5f, -.2f, .5f, .65f);
            line(-.5f, .65f, .5f, .65f);
            line(0, .1f, 0, .65f);
            break;
        case Glyph::Check:
            line(-.6f, 0, -.15f, .45f);
            line(-.15f, .45f, .65f, -.5f);
            break;
        case Glyph::Lock:
            Ring(r, x, y - size * .3f, size * .35f, tint, 10);
            r.Rect(x - size * .5f, y - size * .05f, size, size * .65f, tint);
            break;
        case Glyph::Star:
            Diamond(r, x, y, size * .8f, tint);
            break;
        }
    }

    inline void Key(Renderer& r, float x, float y, const std::string& key, Color tint = Gold(),
                    float keyWidth = 24)
    {
        r.Rect(x, y, keyWidth, 23, Color(.19f, .16f, .18f));
        r.Line({x, y + 23}, {x + keyWidth, y + 23}, 2, tint);
        Text(r, x + 6, y + 17, key, Paper(), (std::max)(20.f, keyWidth - 8), .85f);
    }

    inline void BossSigil(Renderer& r, float x, float y, float size, int kind, Color tint)
    {
        Ring(r, x, y, size, tint, 6);
        if (kind == 1)
        {
            Icon(r, Glyph::Crystal, x, y, size * .62f, tint);
        }
        else if (kind == 3)
        {
            Icon(r, Glyph::Shield, x, y, size * .65f, tint);
        }
        else if (kind == 0)
        {
            r.Triangle({x - size * .4f, y - size * .18f}, {x + size * .4f, y - size * .18f},
                       {x, y + size * .6f}, tint);
            r.Line({x - size * .3f, y}, {x - size * .65f, y - size * .65f}, 3, tint);
            r.Line({x + size * .3f, y}, {x + size * .65f, y - size * .65f}, 3, tint);
        }
        else
        {
            r.Line({x, y - size * .6f}, {x, y + size * .55f}, 3, tint);
            for (int i : {-1, 1})
            {
                r.Line({x, y - size * .1f}, {x + i * size * .55f, y - size * .45f}, 3, tint);
                r.Line({x, y + size * .15f}, {x + i * size * .6f, y + size * .6f}, 3, tint);
            }
        }
    }

    inline void Pips(Renderer& r, float x, float y, int filled, int count, Color tint)
    {
        for (int i = 0; i < count; ++i)
        {
            Diamond(r, x + i * 13, y, 3, i < filled ? tint : Color(.28f, .24f, .28f));
        }
    }

    inline void Chip(Renderer& r, Glyph glyph, float x, float y, float w, const std::string& value,
                     Color tint = Gold())
    {
        Icon(r, glyph, x + 12, y + 13, 10, tint);
        Text(r, x + 30, y + 19, value, Paper(), w - 32);
    }

    // Keep every UTF-8 byte at glyph boundaries, including unspaced Korean sentences.
    inline std::vector<std::string> Wrap(Renderer& r, const std::string& value, float width)
    {
        std::vector<std::string> lines;
        std::istringstream paragraphs(value);
        std::string paragraph;
        while (std::getline(paragraphs, paragraph))
        {
            std::istringstream words(paragraph);
            std::string word, line;
            while (words >> word)
            {
                const std::string candidate = line.empty() ? word : line + " " + word;
                if (r.FitText(candidate, width) == candidate)
                {
                    line = candidate;
                    continue;
                }
                if (!line.empty())
                {
                    lines.push_back(line);
                    line.clear();
                }
                while (r.FitText(word, width) != word)
                {
                    auto prefix = r.FitText(word, width);
                    const std::string ellipsis = "…";
                    if (prefix.size() >= ellipsis.size() &&
                        prefix.compare(prefix.size() - ellipsis.size(), ellipsis.size(),
                                       ellipsis) == 0)
                    {
                        prefix.resize(prefix.size() - ellipsis.size());
                    }
                    if (prefix.empty())
                    {
                        break;
                    }
                    lines.push_back(prefix);
                    word.erase(0, prefix.size());
                }
                line = word;
            }
            if (!line.empty())
            {
                lines.push_back(line);
            }
            lines.push_back("");
        }
        while (!lines.empty() && lines.back().empty())
        {
            lines.pop_back();
        }
        return lines;
    }
} // namespace GameUi
