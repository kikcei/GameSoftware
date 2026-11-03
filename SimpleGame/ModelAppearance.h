#pragma once

#include <array>
#include <string>

namespace Models
{
    inline const std::array<const char*, 10>& SlotNames()
    {
        static const std::array<const char*, 10> names = {
            {"body", "face", "hair", "headgear", "top", "bottom", "boots", "belt", "back", "hand"}};
        return names;
    }

    struct Appearance
    {
        // Required slots use index zero as a real mesh. Only optional zero means none.
        std::array<int, 10> parts = {{0, 0, 1, 0, 0, 0, 0, 1, 0, 0}};
        int palette = 0;
        std::string catalogVersion = "2.0.0";
    };
} // namespace Models
