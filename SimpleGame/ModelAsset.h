#pragma once

#include "ModelMath.h"
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Models
{
    struct Vertex
    {
        Vec3 position, normal;
        Vec4 color = {{1, 1, 1, 1}};
        Vec4 tint = {{1, 1, 1, 1}};
        Vec4 emission = {{0, 0, 0, 0}}; // w: 1 for an unlit material
        Vec4 joints = {{0, 0, 0, 0}}, weights = {{1, 0, 0, 0}};
        Vec4 jointsExtra = {{0, 0, 0, 0}}, weightsExtra = {{0, 0, 0, 0}};
        std::array<float, 2> uv = {{0, 0}};
        Vec4 surface = {{0, .5f, 0, 1}}; // material ID, alpha cutoff, mask flag, roughness
    };

    struct Material
    {
        std::string name;
        Vec4 color = {{1, 1, 1, 1}};
        Vec3 emission = {{0, 0, 0}};
        float metallic = 0, roughness = 1, alphaCutoff = .5f;
        bool doubleSided = false, unlit = false;
        std::string alphaMode = "OPAQUE";
    };

    struct Node
    {
        std::string name;
        int parent = -1;
        Transform bind;
    };

    struct Skin
    {
        std::string name;
        std::vector<int> joints;
        std::vector<Matrix> inverseBind;
    };

    struct Mesh
    {
        std::string name;
        int node = -1, skin = -1;
        int transformOffset = 0;
        std::vector<Vertex> vertices;
        std::vector<std::uint32_t> indices;
        Vec3 minimum = {{0, 0, 0}}, maximum = {{0, 0, 0}};
    };

    enum class ChannelPath
    {
        Translation,
        Rotation,
        Scale
    };
    enum class Interpolation
    {
        Linear,
        Step,
        CubicSpline
    };

    struct Channel
    {
        int node = -1;
        ChannelPath path = ChannelPath::Translation;
        Interpolation interpolation = Interpolation::Linear;
        std::vector<float> times;
        std::vector<Vec4> values;
    };

    struct Clip
    {
        std::string name;
        float duration = 0, recommendedSpeed = 0;
        bool loop = false;
        float entryPhase = 0, exitPhase = 0;
        std::vector<Channel> channels;
    };

    struct Asset
    {
        std::wstring path;
        std::vector<Node> nodes;
        std::vector<int> hierarchyOrder;
        std::vector<Matrix> bindGlobals;
        std::vector<int> rigidNodes, skinOffsets;
        std::size_t matrixCount = 0;
        std::vector<Skin> skins;
        std::vector<Mesh> meshes;
        std::vector<Material> materials;
        std::vector<Clip> clips;
        std::unordered_map<std::string, int> nodeNames;
        std::unordered_map<std::string, int> meshNames;
        std::unordered_map<std::string, int> clipNames;
    };

    // Returns owned CPU data; no GL context, Blender installation or cgltf pointers escape.
    std::shared_ptr<Asset> LoadGlb(const std::wstring& path);
} // namespace Models
