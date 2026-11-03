#include "stdafx.h"
#include "ModelAsset.h"
#define CGLTF_IMPLEMENTATION
#pragma warning(push)
#pragma warning(disable : 4996)
#include "Dependencies/ModelIO/cgltf.h"
#pragma warning(pop)
#include <fstream>
#include <functional>
#include <limits>
#include <set>

namespace Models
{
    namespace
    {
        void Require(bool condition, const char* message)
        {
            if (!condition)
            {
                throw std::runtime_error(message);
            }
        }

        std::string Name(const char* name, const std::string& fallback)
        {
            return name && *name ? name : fallback;
        }

        struct Accessors
        {
            std::unordered_map<const cgltf_accessor*, std::vector<float>> values;
            std::size_t total = 0;

            const std::vector<float>& Read(const cgltf_accessor* accessor)
            {
                Require(accessor != nullptr, "Missing accessor");
                auto found = values.find(accessor);
                if (found != values.end())
                {
                    return found->second;
                }
                const auto components = cgltf_num_components(accessor->type);
                Require(components > 0 && accessor->count <= 2000000, "Accessor limit exceeded");
                const auto count = accessor->count * components;
                Require(count <= 16000000 && total + count <= 64000000,
                        "Decoded asset limit exceeded");
                std::vector<float> decoded(count);
                Require(cgltf_accessor_unpack_floats(accessor, decoded.data(), count) == count,
                        "Cannot decode accessor (including sparse/normalized data)");
                for (const auto value : decoded)
                {
                    Require(std::isfinite(value), "Non-finite asset data");
                }
                total += count;
                return values.emplace(accessor, std::move(decoded)).first->second;
            }

            template <std::size_t N>
            std::array<float, N> Element(const cgltf_accessor* accessor, std::size_t index)
            {
                Require(accessor && cgltf_num_components(accessor->type) == N &&
                            index < accessor->count,
                        "Accessor shape mismatch");
                const auto& data = Read(accessor);
                std::array<float, N> result;
                std::copy_n(data.data() + index * N, N, result.begin());
                return result;
            }
        };

        const cgltf_accessor* Attribute(const cgltf_primitive& primitive, cgltf_attribute_type type,
                                        int set = 0)
        {
            for (cgltf_size i = 0; i < primitive.attributes_count; ++i)
            {
                const auto& attribute = primitive.attributes[i];
                if (attribute.type == type && attribute.index == set)
                {
                    return attribute.data;
                }
            }
            return nullptr;
        }

        void Hierarchy(Asset& asset)
        {
            std::vector<int> visited(asset.nodes.size(), 0);
            std::function<void(int, int)> visit = [&](int index, int depth)
            {
                Require(depth < 256 && visited[index] != 1,
                        "Cyclic or excessively deep node hierarchy");
                if (visited[index] == 2)
                {
                    return;
                }
                visited[index] = 1;
                const int parent = asset.nodes[index].parent;
                if (parent >= 0)
                {
                    visit(parent, depth + 1);
                }
                visited[index] = 2;
                asset.hierarchyOrder.push_back(index);
            };
            for (std::size_t i = 0; i < asset.nodes.size(); ++i)
            {
                visit(static_cast<int>(i), 0);
            }
            asset.bindGlobals.resize(asset.nodes.size());
            for (const int index : asset.hierarchyOrder)
            {
                const auto& node = asset.nodes[index];
                const auto local = node.bind.Local();
                asset.bindGlobals[index] =
                    node.parent >= 0 ? asset.bindGlobals[node.parent] * local : local;
            }
        }
    } // namespace

    std::shared_ptr<Asset> LoadGlb(const std::wstring& path)
    {
        std::ifstream file(path.c_str(), std::ios::binary | std::ios::ate);
        Require(static_cast<bool>(file), "Cannot open GLB");
        const auto length = file.tellg();
        Require(length >= 20 && length <= 64 * 1024 * 1024, "Invalid GLB file size");
        std::vector<char> bytes(static_cast<std::size_t>(length));
        file.seekg(0);
        Require(
            static_cast<bool>(file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))),
            "Cannot read GLB");
        cgltf_options options = {};
        options.type = cgltf_file_type_glb;
        cgltf_data* raw = nullptr;
        const auto parse = cgltf_parse(&options, bytes.data(), bytes.size(), &raw);
        std::unique_ptr<cgltf_data, decltype(&cgltf_free)> document(raw, cgltf_free);
        Require(parse == cgltf_result_success && raw, "Invalid glTF 2.0 GLB container");
        for (cgltf_size i = 0; i < raw->buffers_count; ++i)
        {
            Require(!raw->buffers[i].uri,
                    "External/data-URI buffers are outside the self-contained GLB profile");
        }
        Require(cgltf_load_buffers(&options, raw, nullptr) == cgltf_result_success,
                "Cannot load embedded GLB buffers");
        Require(cgltf_validate(raw) == cgltf_result_success, "glTF validation failed");
        Require(raw->nodes_count <= 8192 && raw->skins_count <= 128 && raw->animations_count <= 512,
                "Node/skin/clip limit exceeded");
        for (cgltf_size i = 0; i < raw->extensions_required_count; ++i)
        {
            const std::string extension = raw->extensions_required[i];
            Require(extension == "KHR_materials_unlit" ||
                        extension == "KHR_materials_emissive_strength" ||
                        extension == "KHR_mesh_quantization",
                    "Unsupported required glTF extension");
        }
        for (cgltf_size i = 0; i < raw->buffer_views_count; ++i)
        {
            Require(!raw->buffer_views[i].has_meshopt_compression,
                    "Meshopt-compressed buffers are not supported");
        }
        auto asset = std::make_shared<Asset>();
        asset->path = path;
        Accessors accessors;
        for (cgltf_size i = 0; i < raw->nodes_count; ++i)
        {
            const auto& source = raw->nodes[i];
            Node node;
            node.name = Name(source.name, "$node/" + std::to_string(i));
            node.parent =
                source.parent ? static_cast<int>(cgltf_node_index(raw, source.parent)) : -1;
            std::copy_n(source.translation, 3, node.bind.position.begin());
            std::copy_n(source.rotation, 4, node.bind.rotation.begin());
            node.bind.rotation = NormalizeRotation(node.bind.rotation);
            std::copy_n(source.scale, 3, node.bind.scale.begin());
            std::copy_n(source.matrix, 16, node.bind.matrix.v.begin());
            node.bind.hasMatrix = source.has_matrix != 0;
            for (float value : node.bind.Local().v)
            {
                Require(std::isfinite(value), "Invalid node transform");
            }
            asset->nodeNames.emplace(node.name, static_cast<int>(i));
            asset->nodes.push_back(std::move(node));
        }
        Hierarchy(*asset);
        for (cgltf_size i = 0; i < raw->skins_count; ++i)
        {
            const auto& source = raw->skins[i];
            Require(source.joints_count > 0 && source.joints_count <= 256,
                    "Skin joint limit exceeded");
            Require(!source.inverse_bind_matrices ||
                        source.inverse_bind_matrices->count == source.joints_count,
                    "Inverse bind matrix count mismatch");
            Skin skin;
            skin.name = Name(source.name, "$skin/" + std::to_string(i));
            std::set<std::string> jointNames;
            for (cgltf_size j = 0; j < source.joints_count; ++j)
            {
                const int node = static_cast<int>(cgltf_node_index(raw, source.joints[j]));
                Require(jointNames.insert(asset->nodes[node].name).second, "Ambiguous joint names");
                skin.joints.push_back(node);
                Matrix inverseBind;
                if (source.inverse_bind_matrices)
                {
                    inverseBind.v = accessors.Element<16>(source.inverse_bind_matrices, j);
                }
                skin.inverseBind.push_back(inverseBind);
            }
            asset->skins.push_back(std::move(skin));
        }
        for (cgltf_size i = 0; i < raw->materials_count; ++i)
        {
            const auto& source = raw->materials[i];
            Require(!source.pbr_metallic_roughness.base_color_texture.texture &&
                        !source.normal_texture.texture && !source.emissive_texture.texture &&
                        !source.occlusion_texture.texture &&
                        !source.pbr_metallic_roughness.metallic_roughness_texture.texture,
                    "Textured materials require a texture renderer; current package uses material "
                    "colors");
            Require(source.alpha_mode != cgltf_alpha_mode_blend,
                    "Alpha-blended meshes require a transparent model pass");
            Material material;
            material.name = Name(source.name, "$material/" + std::to_string(i));
            std::copy_n(source.pbr_metallic_roughness.base_color_factor, 4, material.color.begin());
            std::copy_n(source.emissive_factor, 3, material.emission.begin());
            if (source.has_emissive_strength)
            {
                for (float& value : material.emission)
                {
                    value *= source.emissive_strength.emissive_strength;
                }
            }
            material.metallic = source.pbr_metallic_roughness.metallic_factor;
            material.roughness = source.pbr_metallic_roughness.roughness_factor;
            material.doubleSided = source.double_sided != 0;
            material.unlit = source.unlit != 0;
            material.alphaMode = source.alpha_mode == cgltf_alpha_mode_mask ? "MASK" : "OPAQUE";
            material.alphaCutoff = source.alpha_cutoff;
            for (const float value : material.color)
            {
                Require(std::isfinite(value) && value >= 0, "Invalid material color");
            }
            for (const float value : material.emission)
            {
                Require(std::isfinite(value) && value >= 0, "Invalid emission");
            }
            asset->materials.push_back(std::move(material));
        }
        asset->materials.push_back(Material()); // glTF default material, when a primitive has none.
        std::vector<bool> active(raw->nodes_count, false);
        std::function<void(cgltf_node*)> activate = [&](cgltf_node* node)
        {
            const auto index = cgltf_node_index(raw, node);
            if (active[index])
            {
                return;
            }
            active[index] = true;
            for (cgltf_size c = 0; c < node->children_count; ++c)
            {
                activate(node->children[c]);
            }
        };
        auto* scene = raw->scene ? raw->scene : (raw->scenes_count ? &raw->scenes[0] : nullptr);
        if (scene)
        {
            for (cgltf_size i = 0; i < scene->nodes_count; ++i)
            {
                activate(scene->nodes[i]);
            }
        }
        else
        {
            std::fill(active.begin(), active.end(), true);
        }
        for (cgltf_size n = 0; n < raw->nodes_count; ++n)
        {
            const auto& node = raw->nodes[n];
            if (!active[n] || !node.mesh)
            {
                continue;
            }
            Require(!node.has_mesh_gpu_instancing, "EXT_mesh_gpu_instancing is not implemented");
            Mesh mesh;
            mesh.name = Name(node.mesh->name, asset->nodes[n].name);
            mesh.node = static_cast<int>(n);
            mesh.skin = node.skin ? static_cast<int>(cgltf_skin_index(raw, node.skin)) : -1;
            mesh.minimum.fill((std::numeric_limits<float>::max)());
            mesh.maximum.fill(-(std::numeric_limits<float>::max)());
            for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p)
            {
                const auto& primitive = node.mesh->primitives[p];
                Require(primitive.type == cgltf_primitive_type_triangles &&
                            !primitive.has_draco_mesh_compression && primitive.targets_count == 0,
                        "Only uncompressed triangles without morph targets are supported");
                const auto* positions = Attribute(primitive, cgltf_attribute_type_position);
                const auto* normals = Attribute(primitive, cgltf_attribute_type_normal);
                const auto* uv = Attribute(primitive, cgltf_attribute_type_texcoord);
                const auto* colors = Attribute(primitive, cgltf_attribute_type_color);
                const auto* joints = Attribute(primitive, cgltf_attribute_type_joints);
                const auto* weights = Attribute(primitive, cgltf_attribute_type_weights);
                const auto* extraJoints = Attribute(primitive, cgltf_attribute_type_joints, 1);
                const auto* extraWeights = Attribute(primitive, cgltf_attribute_type_weights, 1);
                Require(positions && positions->count > 0 &&
                            positions->count + mesh.vertices.size() <= 2000000,
                        "Position/vertex count limit exceeded");
                Require(normals != nullptr, "Export mesh normals from Blender");
                Require(mesh.skin < 0 || (joints && weights),
                        "Skinned mesh is missing joints/weights");
                Require((extraJoints != nullptr) == (extraWeights != nullptr) &&
                            !Attribute(primitive, cgltf_attribute_type_joints, 2),
                        "Unsupported skin influence sets");
                const int materialIndex =
                    primitive.material
                        ? static_cast<int>(cgltf_material_index(raw, primitive.material))
                        : static_cast<int>(asset->materials.size() - 1);
                const auto& material = asset->materials[materialIndex];
                const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
                for (cgltf_size v = 0; v < positions->count; ++v)
                {
                    Vertex vertex;
                    vertex.position = accessors.Element<3>(positions, v);
                    vertex.normal = accessors.Element<3>(normals, v);
                    Require(vertex.normal[0] * vertex.normal[0] +
                                    vertex.normal[1] * vertex.normal[1] +
                                    vertex.normal[2] * vertex.normal[2] >
                                1e-12f,
                            "Zero-length mesh normal");
                    if (uv)
                    {
                        vertex.uv = accessors.Element<2>(uv, v);
                    }
                    vertex.color = material.color;
                    if (colors)
                    {
                        const int count = static_cast<int>(cgltf_num_components(colors->type));
                        Require((count == 3 || count == 4) && v < colors->count,
                                "Invalid vertex colors");
                        const auto& values = accessors.Read(colors);
                        for (int c = 0; c < count; ++c)
                        {
                            vertex.tint[c] = values[v * count + c];
                        }
                    }
                    for (int c = 0; c < 3; ++c)
                    {
                        vertex.emission[c] = material.emission[c];
                    }
                    vertex.emission[3] = static_cast<float>((material.unlit ? 1 : 0) +
                                                            (material.doubleSided ? 2 : 0));
                    vertex.surface = {{static_cast<float>(materialIndex), material.alphaCutoff,
                                       material.alphaMode == "MASK" ? 1.f : 0.f,
                                       material.roughness}};
                    if (mesh.skin >= 0)
                    {
                        vertex.joints = accessors.Element<4>(joints, v);
                        vertex.weights = accessors.Element<4>(weights, v);
                        if (extraJoints)
                        {
                            vertex.jointsExtra = accessors.Element<4>(extraJoints, v);
                            vertex.weightsExtra = accessors.Element<4>(extraWeights, v);
                        }
                        float sum = 0;
                        for (int j = 0; j < 8; ++j)
                        {
                            const float joint =
                                j < 4 ? vertex.joints[j] : vertex.jointsExtra[j - 4];
                            const float weight =
                                j < 4 ? vertex.weights[j] : vertex.weightsExtra[j - 4];
                            Require(joint >= 0 && std::floor(joint) == joint &&
                                        joint < asset->skins[mesh.skin].joints.size() &&
                                        weight >= 0,
                                    "Invalid skin joint index/weight");
                            sum += weight;
                        }
                        Require(std::isfinite(sum) && sum > 1e-8f, "Invalid skin weight sum");
                        for (float& weight : vertex.weights)
                        {
                            weight /= sum;
                        }
                        for (float& weight : vertex.weightsExtra)
                        {
                            weight /= sum;
                        }
                    }
                    const auto point = asset->bindGlobals[n].Point(vertex.position);
                    for (int c = 0; c < 3; ++c)
                    {
                        mesh.minimum[c] = (std::min)(mesh.minimum[c], point[c]);
                        mesh.maximum[c] = (std::max)(mesh.maximum[c], point[c]);
                    }
                    mesh.vertices.push_back(vertex);
                }
                const std::size_t count =
                    primitive.indices ? primitive.indices->count : positions->count;
                Require(!primitive.indices || primitive.indices->type == cgltf_type_scalar,
                        "Indices must be scalar");
                Require(count % 3 == 0 && mesh.indices.size() + count <= 6000000,
                        "Invalid triangle index count");
                const std::vector<float>* indices =
                    primitive.indices ? &accessors.Read(primitive.indices) : nullptr;
                for (std::size_t i = 0; i < count; ++i)
                {
                    const float index = indices ? (*indices)[i] : static_cast<float>(i);
                    Require(index >= 0 && std::floor(index) == index && index < positions->count,
                            "Index outside vertex buffer");
                    mesh.indices.push_back(base + static_cast<std::uint32_t>(index));
                }
            }
            asset->meshNames.emplace(mesh.name, static_cast<int>(asset->meshes.size()));
            asset->meshes.push_back(std::move(mesh));
        }
        for (cgltf_size a = 0; a < raw->animations_count; ++a)
        {
            const auto& source = raw->animations[a];
            Clip clip;
            clip.name = Name(source.name, "$clip/" + std::to_string(a));
            clip.loop = clip.name == "Idle" || clip.name == "Walk" || clip.name == "Run";
            for (cgltf_size c = 0; c < source.channels_count; ++c)
            {
                const auto& channel = source.channels[c];
                if (!channel.target_node)
                {
                    continue;
                }
                Require(channel.target_path != cgltf_animation_path_type_weights,
                        "Morph animation is not a skeletal animation channel");
                Channel target;
                target.node = static_cast<int>(cgltf_node_index(raw, channel.target_node));
                Require(!asset->nodes[target.node].bind.hasMatrix,
                        "Animated TRS node cannot have a matrix");
                target.path = channel.target_path == cgltf_animation_path_type_rotation
                                  ? ChannelPath::Rotation
                                  : (channel.target_path == cgltf_animation_path_type_scale
                                         ? ChannelPath::Scale
                                         : ChannelPath::Translation);
                const auto& sampler = *channel.sampler;
                target.interpolation =
                    sampler.interpolation == cgltf_interpolation_type_step
                        ? Interpolation::Step
                        : (sampler.interpolation == cgltf_interpolation_type_cubic_spline
                               ? Interpolation::CubicSpline
                               : Interpolation::Linear);
                Require(sampler.input->type == cgltf_type_scalar && sampler.input->count > 0 &&
                            sampler.input->count <= 100000,
                        "Invalid animation time accessor");
                target.times = accessors.Read(sampler.input);
                for (std::size_t t = 0; t < target.times.size(); ++t)
                {
                    Require(target.times[t] >= 0 &&
                                (t == 0 || target.times[t] > target.times[t - 1]),
                            "Animation times must increase strictly");
                }
                const int multiplier = target.interpolation == Interpolation::CubicSpline ? 3 : 1;
                Require(sampler.output->count == sampler.input->count * multiplier,
                        "Animation output count mismatch");
                for (cgltf_size k = 0; k < sampler.output->count; ++k)
                {
                    Vec4 value = {{0, 0, 0, 0}};
                    if (target.path == ChannelPath::Rotation)
                    {
                        value = accessors.Element<4>(sampler.output, k);
                    }
                    else
                    {
                        const auto xyz = accessors.Element<3>(sampler.output, k);
                        std::copy(xyz.begin(), xyz.end(), value.begin());
                    }
                    if (target.path == ChannelPath::Rotation && (multiplier == 1 || k % 3 == 1))
                    {
                        value = NormalizeRotation(value);
                    }
                    target.values.push_back(value);
                }
                clip.duration = (std::max)(clip.duration, target.times.back());
                clip.channels.push_back(std::move(target));
            }
            Require(
                asset->clipNames.emplace(clip.name, static_cast<int>(asset->clips.size())).second,
                "Duplicate animation clip name");
            asset->clips.push_back(std::move(clip));
        }
        Require(!asset->meshes.empty(), "GLB has no active meshes");
        for (auto& mesh : asset->meshes)
        {
            if (mesh.skin < 0)
            {
                mesh.transformOffset = static_cast<int>(asset->rigidNodes.size());
                asset->rigidNodes.push_back(mesh.node);
            }
        }
        asset->matrixCount = asset->rigidNodes.size();
        for (const auto& skin : asset->skins)
        {
            asset->skinOffsets.push_back(static_cast<int>(asset->matrixCount));
            asset->matrixCount += skin.joints.size();
        }
        for (auto& mesh : asset->meshes)
        {
            if (mesh.skin >= 0)
            {
                mesh.transformOffset = asset->skinOffsets[mesh.skin];
            }
        }
        return asset;
    }
} // namespace Models
