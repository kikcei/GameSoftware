#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <queue>

class LevelOneMap
{

public:

    static constexpr int Size = 64;

    enum class Terrain
    {
        Ground,
        Path,
        Tree,
        Grave
    };

    explicit LevelOneMap(unsigned seed = 20260914)
    {
        Generate(seed);
    }

    void Generate(unsigned seed)
    {
        std::uint32_t random = seed;

        for (int y = 0; y < Size; ++y)
        {
            for (int x = 0; x < Size; ++x)
            {
                random = random * 1664525u + 1013904223u;
                const unsigned roll = (random >> 16) % 100;
                Terrain terrain = Terrain::Ground;

                if (roll < 15)
                {
                    terrain = Terrain::Tree;
                }
                else if (roll < 19)
                {
                    terrain = Terrain::Grave;
                }

                // Two clear border rows join the surrounding infinite world.
                if (x < 2 || y < 2 || x >= Size - 2 || y >= Size - 2)
                {
                    terrain = Terrain::Path;
                }

                m_Tiles[Index(x, y)] = terrain;
            }
        }

        // Wide connected roads keep the first farming area easy to navigate.
        for (int road = 8; road < Size; road += 16)
        {
            CarveRoad(road, 0, road, Size - 1);
            CarveRoad(0, road + 3, Size - 1, road + 3);
        }

        CarveRoad(8, 11, 52, 52);
        ClearCircle(8, 11, 5);
        ClearCircle(52, 52, 7);

        RepairConnectivity();
    }

    Terrain At(int x, int y) const
    {
        if (!Inside(x, y))
        {
            return Terrain::Ground;
        }

        return m_Tiles[Index(x, y)];
    }

    static bool Contains(double x, double y)
    {
        return x >= -0.5 && y >= -0.5 && x < Size - 0.5 && y < Size - 0.5;
    }

    bool IsWalkable(double x, double y, double radius = 0.24) const
    {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(radius))
        {
            return false;
        }

        radius = (std::max)(0.0, radius);

        // Check the whole body even when its center has crossed the region edge.
        // Exterior terrain is handled by the surrounding world's collision query.
        if (x + radius < -0.5 || y + radius < -0.5 ||
            x - radius >= Size - 0.5 || y - radius >= Size - 0.5)
        {
            return true;
        }

        // Clamp before converting to integers, including queries near distant world coordinates.
        const int firstX = static_cast<int>((std::max)(0.0, std::floor(x - radius + 0.5)));
        const int lastX =
            static_cast<int>((std::min)(static_cast<double>(Size - 1), std::floor(x + radius + 0.5)));
        const int firstY = static_cast<int>((std::max)(0.0, std::floor(y - radius + 0.5)));
        const int lastY =
            static_cast<int>((std::min)(static_cast<double>(Size - 1), std::floor(y + radius + 0.5)));

        for (int tileY = firstY; tileY <= lastY; ++tileY)
        {
            for (int tileX = firstX; tileX <= lastX; ++tileX)
            {
                if (!Blocked(tileX, tileY))
                {
                    continue;
                }

                const double nearestX = (std::max)(tileX - 0.5, (std::min)(x, tileX + 0.5));
                const double nearestY = (std::max)(tileY - 0.5, (std::min)(y, tileY + 0.5));
                const double dx = x - nearestX;
                const double dy = y - nearestY;

                if (dx * dx + dy * dy <= radius * radius)
                {
                    return false;
                }
            }
        }

        return true;
    }

private:

    std::array<Terrain, Size * Size> m_Tiles;

    static bool Inside(int x, int y)
    {
        return x >= 0 && y >= 0 && x < Size && y < Size;
    }

    static int Index(int x, int y)
    {
        return y * Size + x;
    }

    bool Blocked(int x, int y) const
    {
        const Terrain terrain = At(x, y);

        return terrain == Terrain::Tree || terrain == Terrain::Grave;
    }

    void CarvePoint(int x, int y)
    {
        for (int offsetY = -1; offsetY <= 1; ++offsetY)
        {
            for (int offsetX = -1; offsetX <= 1; ++offsetX)
            {
                const int tileX = x + offsetX;
                const int tileY = y + offsetY;

                if (Inside(tileX, tileY))
                {
                    m_Tiles[Index(tileX, tileY)] = Terrain::Path;
                }
            }
        }
    }

    void CarveRoad(int x, int y, int targetX, int targetY)
    {
        CarvePoint(x, y);

        while (x != targetX)
        {
            x += x < targetX ? 1 : -1;
            CarvePoint(x, y);
        }

        while (y != targetY)
        {
            y += y < targetY ? 1 : -1;
            CarvePoint(x, y);
        }
    }

    void ClearCircle(int centerX, int centerY, int radius)
    {
        for (int y = centerY - radius; y <= centerY + radius; ++y)
        {
            for (int x = centerX - radius; x <= centerX + radius; ++x)
            {
                const int dx = x - centerX;
                const int dy = y - centerY;

                if (Inside(x, y) && dx * dx + dy * dy <= radius * radius)
                {
                    m_Tiles[Index(x, y)] = Terrain::Ground;
                }
            }
        }
    }

    void FloodFill(std::array<bool, Size * Size>& reached) const
    {
        reached.fill(false);

        std::queue<int> pending;
        pending.push(Index(8, 11));
        reached[Index(8, 11)] = true;
        const int stepX[4] = {1, -1, 0, 0};
        const int stepY[4] = {0, 0, 1, -1};

        while (!pending.empty())
        {
            const int current = pending.front();
            pending.pop();

            for (int direction = 0; direction < 4; ++direction)
            {
                const int x = current % Size + stepX[direction];
                const int y = current / Size + stepY[direction];

                if (!Inside(x, y) || Blocked(x, y) || reached[Index(x, y)])
                {
                    continue;
                }

                reached[Index(x, y)] = true;
                pending.push(Index(x, y));
            }
        }
    }

    void RepairConnectivity()
    {
        std::array<bool, Size * Size> reached;
        FloodFill(reached);

        for (int y = 0; y < Size; ++y)
        {
            for (int x = 0; x < Size; ++x)
            {
                if (Blocked(x, y) || reached[Index(x, y)])
                {
                    continue;
                }

                // Cardinal open-tile routes give the player's 0.24 radius clearance.
                // Every repair also connects any new floor it carves to the start.
                CarveRoad(x, y, 8, 11);
                FloodFill(reached);
            }
        }
    }
};
