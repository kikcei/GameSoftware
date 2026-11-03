#pragma once

#include "RenderDiagnostics.h"
#include <array>
#include <cstdint>
#include <cstring>

// Explicit binary schema: magic[8], version u32, vertexCount u32, hash u32, 12 float32.
// Windows little-endian float32. Bump version when mesh topology/interpretation changes.
inline std::array<float, 12> LoadPrimitiveMesh()
{
    const std::array<float, 12> canonical = {{0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1}};
    static_assert(sizeof(float) == 4, "Mesh cache requires float32");
    const char magic[8] = {'S', 'G', 'Q', 'U', 'A', 'D', '2', '\0'};
    const std::uint32_t version = 2, vertexCount = 6;
    auto hash = [](const std::array<float, 12>& points)
    {
        std::uint32_t value = 2166136261u;
        const auto* bytes = reinterpret_cast<const unsigned char*>(points.data());
        for (std::size_t i = 0; i < sizeof(float) * points.size(); ++i)
        {
            value = (value ^ bytes[i]) * 16777619u;
        }
        return value;
    };
    auto& log = RenderDiagnostics::Get();
    const auto directory = RenderArtifactDirectory(L"MeshCache");
    if (directory.empty())
    {
        log.Event("mesh_cache status=directory_unavailable source=generated vertices=6");
        return canonical;
    }
    const auto path = directory + L"\\primitives-v2.mesh";
    std::ifstream input(path.c_str(), std::ios::binary);
    const bool existed = input.is_open();
    char storedMagic[8] = {};
    std::uint32_t storedVersion = 0, storedCount = 0, storedHash = 0;
    std::array<float, 12> points = {};
    input.read(storedMagic, sizeof(storedMagic));
    input.read(reinterpret_cast<char*>(&storedVersion), sizeof(storedVersion));
    input.read(reinterpret_cast<char*>(&storedCount), sizeof(storedCount));
    input.read(reinterpret_cast<char*>(&storedHash), sizeof(storedHash));
    input.read(reinterpret_cast<char*>(points.data()), sizeof(float) * points.size());
    const bool valid = input && input.peek() == std::char_traits<char>::eof() &&
                       std::memcmp(magic, storedMagic, sizeof(magic)) == 0 &&
                       storedVersion == version && storedCount == vertexCount &&
                       storedHash == hash(points) && points == canonical;
    input.close();
    if (valid)
    {
        log.Event(
            "mesh_cache status=hit version=2 bytes=68 vertices=6 aliases=triangle,quad,ellipse");
        return points;
    }
    log.Event(std::string("mesh_cache status=") + (existed ? "invalid" : "miss") +
              " action=regenerate version=2 vertices=6");
    const auto temporary = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream output(temporary.c_str(), std::ios::binary | std::ios::trunc);
    const auto checksum = hash(canonical);
    output.write(magic, sizeof(magic));
    output.write(reinterpret_cast<const char*>(&version), sizeof(version));
    output.write(reinterpret_cast<const char*>(&vertexCount), sizeof(vertexCount));
    output.write(reinterpret_cast<const char*>(&checksum), sizeof(checksum));
    output.write(reinterpret_cast<const char*>(canonical.data()), sizeof(float) * canonical.size());
    output.close();
    if (output && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
    {
        log.Event("mesh_cache status=saved bytes=68");
    }
    else
    {
        DeleteFileW(temporary.c_str());
        log.Event("mesh_cache status=save_failed source=memory rendering_continues");
    }
    return canonical;
}
