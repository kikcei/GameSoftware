#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <queue>

class LevelOneMap
{

public:

    static constexpr unsigned StageTwoSeed = 1394606082u;
    static constexpr int Size = 80;
    static constexpr int PlazaX = 8, PlazaY = 11;
    static constexpr int VillageEast = 51, VillageSouth = 39;
    static constexpr int EastGateY = PlazaY, SouthGateX = 16;
    static constexpr int HuntEast = 55, HuntSouth = 43;
    static constexpr int WardLots = 30, EastWardLots = 21;
    static constexpr int BossArenaCount = 3;
    static constexpr int SentinelArena = 1;
    static constexpr float BossArenaRadius = 7.5f;

    struct Arena
    {
        int x;
        int y;
        const char* name;
    };

    static const Arena& BossArena(int index)
    {
        static constexpr Arena arenas[] = {
            {66, 24, "잿엄니 멧돼지"},
            {52, 52, "룬석 파수꾼"},
            {67, 67, "뿌리 수호목"},
        };
        return arenas[index];
    }

    static bool InBossArena(int index, double x, double y, double margin = 0)
    {
        const auto arena = BossArena(index);
        const double dx = x - arena.x;
        const double dy = y - arena.y;
        const double radius = BossArenaRadius + margin;
        return dx * dx + dy * dy <= radius * radius;
    }

    static int BossArenaAt(double x, double y, double margin = 0)
    {
        for (int i = 0; i < BossArenaCount; ++i)
        {
            if (InBossArena(i, x, y, margin))
            {
                return i;
            }
        }
        return -1;
    }

    static int WardHouseX(int lot)
    {
        const int southColumns[] = {4, 7, 10, 13, 20, 24, 28, 32, 36};
        return lot < EastWardLots ? 41 + (lot % 3) * 4 : southColumns[lot - EastWardLots];
    }

    static int WardHouseY(int lot)
    {
        const int eastRows[] = {4, 16, 20, 24, 28, 32, 36};
        return lot < EastWardLots ? eastRows[lot / 3] : 35;
    }

    static double WardSpineX(int lot)
    {
        return lot < EastWardLots ? 39.5 : SouthGateX;
    }

    enum class Terrain
    {
        Ground,
        Path,
        Tree,
        Grave,
        Plaza,
        Market,
        Garden,
        House,
        Shop,
        Board,
        Lantern,
        Barrel,
        Flowers,
        FenceX,
        FenceY
    };

    explicit LevelOneMap(unsigned seed = 20260914, bool wilderness = false)
    {
        Generate(seed, wilderness);
    }

    void Generate(unsigned seed, bool wilderness = false)
    {
        m_RoadEncounter = false;
        m_StageTwo = seed == StageTwoSeed;
        m_Wilderness = wilderness;
        if (m_StageTwo)
        {
            m_Wilderness = true;
            for (int y = 0; y < Size; ++y)
            {
                for (int x = 0; x < Size; ++x)
                {
                    const bool edge = x < 2 || y < 2 || x >= Size - 2 || y >= Size - 2;
                    const bool wall =
                        ((x == 28 || x == 44) && y > 18 && y < 70 && std::abs(y - 28) > 3 &&
                         std::abs(y - 48) > 3 && std::abs(y - 64) > 3);
                    m_Tiles[Index(x, y)] = edge || wall ? Terrain::FenceY : Terrain::Path;
                }
            }
            return;
        }
        std::uint32_t random = seed;

        for (int y = 0; y < Size; ++y)
        {
            for (int x = 0; x < Size; ++x)
            {
                random = random * 1664525u + 1013904223u;
                const unsigned roll = (random >> 16) % 100;
                Terrain terrain = Terrain::Ground;

                // Larger patches give the hunting area a forest edge and open glades.
                const unsigned grove = (seed ^ (x / 7 * 73856093u) ^ (y / 7 * 19349663u)) % 5;
                const unsigned density = 8 + grove * 5;
                if (roll < density)
                {
                    terrain = Terrain::Tree;
                }
                else if (roll < density + 2)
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

        for (int i = 0; i < BossArenaCount; ++i)
        {
            const auto arena = BossArena(i);
            ClearCircle(arena.x, arena.y, 9);
        }

        // The forest roads connect both gates to all three boss clearings.
        CarveRoad(VillageEast, EastGateY, 65, 52);
        CarveRoad(65, 52, 52, 52);
        CarveRoad(65, 52, 67, 67);
        CarveRoad(SouthGateX, VillageSouth, SouthGateX, 48);
        CarveRoad(SouthGateX, 48, 52, 52);
        if (wilderness)
        {
            CarveRoad(0, 40, 79, 40);
            CarveRoad(40, 0, 40, 79);
            CarveRoad(40, 40, 52, 52);
        }
        else
        {
            BuildVillage();
        }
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

    static bool IsVillage(double x, double y)
    {
        return Contains(x, y) && x < VillageEast + .5 && y < VillageSouth + .5;
    }

    static bool IsMarket(double x, double y)
    {
        return x >= 19.5 && x < 32.5 && y >= 7.5 && y < 14.5;
    }

    static bool IsGarden(double x, double y)
    {
        return x >= 25.5 && x < 35.5 && y >= 22.5 && y < 29.5;
    }

    static bool IsHunting(double x, double y, double margin = 0)
    {
        return Contains(x, y) && (x >= HuntEast - .5 + margin || y >= HuntSouth - .5 + margin);
    }

    static bool IsSolid(Terrain terrain)
    {
        return terrain == Terrain::Tree || terrain == Terrain::Grave || terrain == Terrain::House ||
               terrain == Terrain::Shop || terrain == Terrain::Board ||
               terrain == Terrain::FenceX || terrain == Terrain::FenceY ||
               terrain == Terrain::Lantern || terrain == Terrain::Barrel;
    }

    // A temporary local view of the existing three-tile inter-village road.
    // It never replaces authored terrain or a journey archive.
    void GenerateRoadEncounter()
    {
        m_RoadEncounter = m_Wilderness = true;
        m_StageTwo = false;
        m_Tiles.fill(Terrain::FenceY);
        for (int y = 39; y <= 41; ++y)
        {
            for (int x = 20; x <= 60; ++x)
            {
                m_Tiles[Index(x, y)] = Terrain::Path;
            }
        }
    }

    bool CombatArea(double x, double y, double margin = 0) const
    {
        if (m_RoadEncounter)
        {
            return x >= 20 + margin && x <= 60 - margin && y >= 38.5 + margin && y <= 41.5 - margin;
        }
        if (m_StageTwo)
        {
            return x >= 2 + margin && y >= 2 + margin && x < Size - 2 - margin &&
                   y < Size - 2 - margin && !(x < 15 && y < 17);
        }
        return m_Wilderness ? Contains(x, y) : IsHunting(x, y, margin);
    }

    bool StageTwo() const
    {
        return m_StageTwo;
    }

    const char* ArenaName(int index) const
    {
        static const char* names[] = {"약탈자 우두머리", "봉인술사", "빈 갑옷 기사대장"};
        return m_StageTwo ? names[index] : BossArena(index).name;
    }

    bool Wilderness() const
    {
        return m_Wilderness;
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
        if (x + radius < -0.5 || y + radius < -0.5 || x - radius >= Size - 0.5 ||
            y - radius >= Size - 0.5)
        {
            return true;
        }

        // Clamp before converting to integers, including queries near distant world coordinates.
        const int firstX = static_cast<int>((std::max)(0.0, std::floor(x - radius + 0.5)));
        const int lastX = static_cast<int>(
            (std::min)(static_cast<double>(Size - 1), std::floor(x + radius + 0.5)));
        const int firstY = static_cast<int>((std::max)(0.0, std::floor(y - radius + 0.5)));
        const int lastY = static_cast<int>(
            (std::min)(static_cast<double>(Size - 1), std::floor(y + radius + 0.5)));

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

    bool m_Wilderness = false, m_StageTwo = false, m_RoadEncounter = false;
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
        return IsSolid(At(x, y));
    }

    void BuildVillage()
    {
        for (int y = 0; y <= VillageSouth; ++y)
        {
            for (int x = 0; x <= VillageEast; ++x)
            {
                auto& tile = m_Tiles[Index(x, y)];
                tile = Terrain::Ground;
                if (y == 0 || y == VillageSouth)
                {
                    const int gate = y == 0 ? PlazaX : SouthGateX;
                    tile = std::abs(x - gate) <= 1 ? Terrain::Path : Terrain::FenceX;
                }
                else if (x == 0 || x == VillageEast)
                {
                    tile = x == VillageEast && std::abs(y - EastGateY) <= 1 ? Terrain::Path
                                                                            : Terrain::FenceY;
                }
                else if (std::abs(y - PlazaY) <= 1 || (std::abs(x - PlazaX) <= 1 && y <= PlazaY) ||
                         (std::abs(x - SouthGateX) <= 1 && y >= PlazaY) ||
                         ((y == 6 || y == 19 || y == 28) && x >= 3 && x <= 36) ||
                         (std::abs(x - 24) <= 1 && y >= 11 && y <= 27) ||
                         ((x == 39 || x == 40) && y >= 6 && y <= 38) ||
                         (y == 37 && x >= 3 && x <= 37))
                {
                    tile = Terrain::Path;
                }
                if (x >= 4 && x <= 12 && y >= 8 && y <= 14)
                {
                    tile = Terrain::Plaza;
                }
                else if (x >= 41 && x <= 49 && ((y >= 8 && y <= 9) || (y >= 13 && y <= 14)))
                {
                    tile = Terrain::Plaza;
                }
                else if (IsMarket(x, y))
                {
                    tile = Terrain::Market;
                }
                else if (IsGarden(x, y) && y != 28)
                {
                    tile = Terrain::Garden;
                }
                else if (x >= 19 && x <= 35 && y >= 31 && y <= 32)
                {
                    tile = Terrain::Path;
                }
            }
        }
        const int houses[][2] = {{4, 5},  {13, 5},  {20, 4},  {26, 4},  {33, 5},  {36, 5},
                                 {4, 17}, {12, 17}, {20, 17}, {27, 18}, {33, 17}, {37, 17},
                                 {6, 22}, {11, 23}, {20, 23}, {4, 29},  {10, 29}, {37, 29}};
        for (const auto& house : houses)
        {
            m_Tiles[Index(house[0], house[1])] = Terrain::House;
        }
        for (int lot = 0; lot < WardLots; ++lot)
        {
            const int x = WardHouseX(lot), y = WardHouseY(lot);
            m_Tiles[Index(x, y)] = Terrain::House;
            const int gateX = SouthGateX;
            const int first = lot < EastWardLots ? 39 : (std::min)(x, gateX);
            const int last = lot < EastWardLots ? 49 : (std::max)(x, gateX);
            for (int laneX = first; laneX <= last; ++laneX)
            {
                m_Tiles[Index(laneX, y + 2)] = Terrain::Path;
            }
        }
        m_Tiles[Index(23, 7)] = Terrain::Shop;
        m_Tiles[Index(30, 7)] = Terrain::Shop;
        m_Tiles[Index(21, 9)] = Terrain::Barrel;
        m_Tiles[Index(31, 14)] = Terrain::Barrel;
        const int lamps[][2] = {{4, 8},   {12, 14}, {20, 8},  {32, 14}, {50, 9},
                                {50, 13}, {14, 38}, {18, 38}, {25, 24}, {35, 28},
                                {38, 19}, {38, 31}, {50, 27}};
        for (const auto& lamp : lamps)
        {
            m_Tiles[Index(lamp[0], lamp[1])] = Terrain::Lantern;
        }
        for (int x = 27; x <= 34; x += 2)
        {
            m_Tiles[Index(x, 23)] = Terrain::Flowers;
            m_Tiles[Index(x + 1, 29)] = Terrain::Flowers;
        }
        const int trees[][2] = {{2, 3},   {2, 20},  {2, 33},  {18, 3},  {34, 3},  {48, 2},
                                {35, 9},  {34, 15}, {29, 21}, {36, 24}, {34, 30}, {5, 32},
                                {11, 32}, {22, 34}, {33, 33}, {47, 15}, {50, 34}};
        for (const auto& tree : trees)
        {
            m_Tiles[Index(tree[0], tree[1])] = Terrain::Tree;
        }
        m_Tiles[Index(10, 13)] = Terrain::Board;
        // Clear the approach through the safety buffer without extending the town wall.
        CarveRoad(VillageEast + 2, EastGateY, HuntEast + 1, EastGateY);
        CarveRoad(SouthGateX, VillageSouth + 2, SouthGateX, HuntSouth + 1);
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

    void FloodFill(std::array<bool, Size * Size>& reached, int startX, int startY,
                   bool huntingOnly) const
    {
        reached.fill(false);

        std::queue<int> pending;
        pending.push(Index(startX, startY));
        reached[Index(startX, startY)] = true;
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

                if (!Inside(x, y) || (huntingOnly && !CombatArea(x, y, .24)) || Blocked(x, y) ||
                    reached[Index(x, y)])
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
        const auto clearing = BossArena(SentinelArena);
        std::array<bool, Size * Size> reached;
        FloodFill(reached, m_Wilderness ? clearing.x : PlazaX, m_Wilderness ? clearing.y : PlazaY,
                  false);
        std::array<bool, Size * Size> connectedHunt;
        FloodFill(connectedHunt, clearing.x, clearing.y, true);

        for (int y = 0; y < Size; ++y)
        {
            for (int x = 0; x < Size; ++x)
            {
                const int tile = Index(x, y);
                if (Blocked(x, y) ||
                    (reached[tile] && (!CombatArea(x, y, .24) || connectedHunt[tile])))
                {
                    continue;
                }

                // Close isolated pockets instead of carving through the authored village.
                m_Tiles[tile] = Terrain::Tree;
            }
        }
    }
};
