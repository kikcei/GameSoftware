#pragma once

#include "GameUi.h"
#include "RegionMemories.h"
#include "VillageSociety.h"
#include <array>
#include <cstdlib>

// Read-only regional chart: bounded visible cells, never terrain generation or save mutation.
namespace ExpeditionAtlas
{
    using Key = RegionMemories::Key;

    inline Key Bound(Key key)
    {
        const std::int64_t limit = 200000000000LL;
        key.first = (std::max)(-limit, (std::min)(limit, key.first));
        key.second = (std::max)(-limit, (std::min)(limit, key.second));
        return key;
    }

    struct Grid
    {
        float left = 0, top = 0, cell = 0;
        int columns = 0, rows = 0;
        Key focus{0, 0};

        bool Pick(float x, float y, Key& key) const
        {
            if (!std::isfinite(x) || !std::isfinite(y) || cell <= 0 || x < left || y < top ||
                x >= left + columns * cell || y >= top + rows * cell)
            {
                return false;
            }
            const int column = static_cast<int>((x - left) / cell);
            const int row = static_cast<int>((y - top) / cell);
            if (column < 0 || column >= columns || row < 0 || row >= rows)
            {
                return false;
            }
            key = {focus.first + column - columns / 2, focus.second + row - rows / 2};
            return key == Bound(key);
        }
    };

    inline Key RegionAt(double x, double y)
    {
        if (!std::isfinite(x) || !std::isfinite(y))
        {
            return {0, 0};
        }
        const double limit = 200000000000.0;
        return {static_cast<std::int64_t>(
                    (std::max)(-limit, (std::min)(limit, std::floor(x / LevelOneMap::Size)))),
                static_cast<std::int64_t>(
                    (std::max)(-limit, (std::min)(limit, std::floor(y / LevelOneMap::Size))))};
    }

    inline Point Offset(const Key& key, const Key& focus, float x, float y, float cell)
    {
        return {x + static_cast<float>(key.first - focus.first) * cell,
                y + static_cast<float>(key.second - focus.second) * cell};
    }

    inline GameUi::Glyph Symbol(RegionMemories::Phase phase)
    {
        using G = GameUi::Glyph;
        return phase == RegionMemories::Phase::Settled      ? G::Home
               : phase == RegionMemories::Phase::Beacon     ? G::Crystal
               : phase == RegionMemories::Phase::Unrestored ? G::Compass
                                                            : G::Book;
    }

    inline std::string LandmarkName(const Key& key)
    {
        if (key == Key{0, 0})
        {
            return "첫 여정 · 잿빛 광장과 첫 사냥터";
        }
        if (key == Key{0, 1000000})
        {
            return "연금원 · 입구 포털로 오가는 별도 공간";
        }
        std::string names;
        for (int village = 0; village < VillageSociety::VillageCount; ++village)
        {
            const auto post = VillageSociety::PostOffice(village);
            const auto center = VillageSociety::Center(village);
            if (RegionAt(post.x, post.y) == key || RegionAt(center.x, center.y) == key)
            {
                names += (names.empty() ? "" : " / ");
                names += VillageSociety::Name(village);
            }
        }
        if (!names.empty())
        {
            return names + " · 우체국/교역로";
        }
        return key.second == -1 || key.second == 0
                   ? "마을 지대의 외곽 · 외부 원정 기록 없음"
                   : "미탐험 · 직접 걸어서 찾아가면 기록이 남습니다.";
    }

    inline Grid Draw(Renderer& r, int width, int height, const RegionMemories& memories,
                     const Key& focus, int zoom, double worldX, double worldY, bool indoor,
                     const std::string& feedback)
    {
        using namespace GameUi;
        const float w = (std::min)(1040.f, width - 32.f), h = (std::min)(760.f, height - 32.f);
        const float x = (width - w) / 2, y = (height - h) / 2;
        Panel(r, x, y, w, h, Sage());
        Icon(r, Glyph::Compass, x + 34, y + 34, 15, Gold());
        Text(r, x + 60, y + 42, "원정 지도", Paper(), w - 160, 1.2f);
        Text(r, x + w - 76, y + 40, "N ↑", Gold(), 52);
        Text(r, x + 24, y + 68,
             "한 칸 80타일 · 기록 " + std::to_string(memories.Count()) +
                 (indoor ? "곳 · 연금원 실내는 포털로 귀환" : "곳 · 화살표로 주변 살펴보기"),
             Muted(), w - 48, .85f);
        const char* legend[] = {"현재", "추적", "정착", "마을", "미탐험"};
        for (int i = 0; i < 5; ++i)
        {
            const float lx = x + 30 + i * (w - 48) / 5;
            if (i == 0)
            {
                r.Triangle({lx, y + 81}, {lx - 4, y + 91}, {lx + 4, y + 91}, Sage());
            }
            else if (i == 1)
            {
                Ring(r, lx, y + 87, 5, Violet(), 8);
            }
            else
            {
                Icon(r,
                     i == 2   ? Glyph::Home
                     : i == 3 ? Glyph::Coin
                              : Glyph::Lock,
                     lx, y + 87, 5, i == 4 ? Muted() : Gold());
            }
            Text(r, lx + 10, y + 92, legend[i], Muted(), (w - 48) / 5 - 15, .75f);
        }
        const float availableW = w - 48, availableH = h - 266;
        const float desired = zoom == 0 ? 36.f : zoom == 2 ? 76.f : 52.f;
        const int columns =
            (std::max)(3, (std::min)(13, static_cast<int>(availableW / desired) | 1));
        const int rows = (std::max)(3, (std::min)(9, static_cast<int>(availableH / desired) | 1));
        const float cell = (std::min)(availableW / columns, availableH / rows);
        const float centerX = x + w / 2, centerY = y + 112 + availableH / 2;
        const float left = centerX - columns * cell / 2, top = centerY - rows * cell / 2;
        std::array<const RegionMemories::Record*, 117> visible{};
        const auto* tracked = memories.Tracked();
        for (int row = 0; row < rows; ++row)
        {
            for (int column = 0; column < columns; ++column)
            {
                const Key key{focus.first + column - columns / 2, focus.second + row - rows / 2};
                if (key == Bound(key) && RegionMemories::External(key))
                {
                    visible[row * columns + column] = memories.Find(key);
                }
                const bool belt = key.second == -1 || key.second == 0;
                r.Rect(left + column * cell + 1, top + row * cell + 1, cell - 2, cell - 2,
                       visible[row * columns + column] ? Color(.16f, .23f, .21f, .85f)
                       : belt                          ? Color(.23f, .19f, .15f, .7f)
                                                       : Color(.11f, .11f, .15f, .8f));
            }
        }
        for (int row = 0; row < rows; ++row)
        {
            for (int column = 0; column < columns; ++column)
            {
                const Key key{focus.first + column - columns / 2, focus.second + row - rows / 2};
                const auto* record = visible[row * columns + column];
                const float cx = left + (column + .5f) * cell, cy = top + (row + .5f) * cell;
                const bool belt = key.second == -1 || key.second == 0;
                if (key != Bound(key))
                {
                    continue;
                }
                if (key.second == -1)
                {
                    const double origin = static_cast<double>(key.first) * LevelOneMap::Size;
                    const double from =
                        (std::max)(origin, VillageSociety::Center(0).x - VillageSociety::HalfSize);
                    const double to =
                        (std::min)(origin + LevelOneMap::Size,
                                   VillageSociety::Center(VillageSociety::VillageCount - 1).x +
                                       VillageSociety::HalfSize);
                    if (from < to)
                    {
                        const float roadY =
                            cy + (1.f * VillageSociety::StreetY / LevelOneMap::Size + .5f) * cell;
                        r.Line(
                            {cx + static_cast<float>((from - origin) / LevelOneMap::Size - .5) *
                                      cell,
                             roadY},
                            {cx + static_cast<float>((to - origin) / LevelOneMap::Size - .5) * cell,
                             roadY},
                            1, Gold());
                    }
                }
                if (record)
                {
                    if (column + 1 < columns && visible[row * columns + column + 1])
                    {
                        r.Line({cx, cy}, {cx + cell, cy}, 1, Sage());
                    }
                    if (row + 1 < rows && visible[(row + 1) * columns + column])
                    {
                        r.Line({cx, cy}, {cx, cy + cell}, 1, Sage());
                    }
                    Icon(r, Symbol(record->phase), cx, cy, cell * .19f,
                         record->phase == RegionMemories::Phase::Delivery ? Danger() : Gold());
                    for (int arena = 0; arena < 3; ++arena)
                    {
                        Diamond(r, cx + (arena - 1) * 7, cy + cell * .32f, 2,
                                record->bosses & (1u << arena) ? Sage() : Muted());
                    }
                }
                else if (key == Key{0, 0})
                {
                    Icon(r, Glyph::Star, cx, cy, cell * .18f, Gold());
                }
                else if (!belt)
                {
                    Icon(r, Glyph::Lock, cx, cy, cell * .12f, Muted());
                }
                if (tracked && tracked->region == key)
                {
                    Ring(r, cx, cy, cell * .36f, Violet(), 12);
                }
            }
        }
        // Village positions are authored landmarks; unknown external terrain stays concealed.
        for (int village = 0; village < VillageSociety::VillageCount; ++village)
        {
            const auto villagePosition = VillageSociety::Center(village);
            const auto region = RegionAt(villagePosition.x, villagePosition.y);
            const auto p = Offset(region, focus, centerX, centerY, cell);
            const float px = p.x + static_cast<float>(villagePosition.x / LevelOneMap::Size -
                                                      region.first - .5) *
                                       cell;
            const float py = p.y + static_cast<float>(villagePosition.y / LevelOneMap::Size -
                                                      region.second - .5) *
                                       cell;
            if (px > left + 8 && px < left + columns * cell - 8 && py > top + 8 &&
                py < top + rows * cell - 8)
            {
                Icon(r, Glyph::Coin, px, py, 6, Gold());
            }
        }
        const auto player = RegionAt(worldX, worldY);
        const bool playerVisible = !indoor && std::abs(player.first - focus.first) <= columns / 2 &&
                                   std::abs(player.second - focus.second) <= rows / 2;
        if (playerVisible)
        {
            const auto p = Offset(player, focus, centerX, centerY, cell);
            const float px = (std::max)(
                left + 6, (std::min)(left + columns * cell - 6,
                                     p.x + static_cast<float>(worldX / LevelOneMap::Size -
                                                              player.first - .5) *
                                               cell));
            const float py =
                (std::max)(top + 8, (std::min)(top + rows * cell - 6,
                                               p.y + static_cast<float>(worldY / LevelOneMap::Size -
                                                                        player.second - .5) *
                                                         cell));
            r.Triangle({px, py - 8}, {px - 5, py + 5}, {px + 5, py + 5}, Sage());
        }
        Ring(r, centerX, centerY, cell * .43f, Gold(), 4);
        const auto* record = memories.Find(focus);
        Text(r, x + 24, y + h - 130,
             "지역 (" + std::to_string(focus.first) + "," + std::to_string(focus.second) + ")" +
                 (indoor          ? " · 실내는 마을 포털로 귀환"
                  : playerVisible ? " · 현재 위치 표시 중"
                                  : " · Home 현재 위치 찾기"),
             Gold(), w - 48, .9f);
        Text(r, x + 24, y + h - 108,
             record ? std::string(memories.EventName(focus)) + " · " +
                          RegionMemories::PhaseName(record->phase)
                    : LandmarkName(focus),
             Paper(), w - 48, .9f);
        Text(r, x + 24, y + h - 86,
             record ? memories.Objective(*record)
                    : "Enter는 방문 기록만 엽니다. 미탐험 지역은 이동 목적지로 해금되지 않습니다.",
             Muted(), w - 48, .8f);
        Text(r, x + 24, y + h - 64,
             feedback.empty() ? "Enter 기록 열기 · 거점 이동은 수첩에서 별도로 선택" : feedback,
             Sage(), w - 48, .8f);
        Text(r, x + 24, y + h - 38, "칸 클릭/화살표 탐색 · 휠/PgUp/PgDn 확대·축소", Paper(), w - 48,
             .85f);
        Text(r, x + 24, y + h - 16, "Home 현재 · End 선택 · T 보고 · Tab/Esc/우클릭 수첩", Muted(),
             w - 48, .8f);
        return {left, top, cell, columns, rows, focus};
    }
} // namespace ExpeditionAtlas
