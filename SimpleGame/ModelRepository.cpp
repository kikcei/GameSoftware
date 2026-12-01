#include "stdafx.h"
#include "ModelRepository.h"
#include "ModelAnimation.h"
#include "RenderDiagnostics.h"
#pragma warning(push, 0)
#include "Dependencies/ModelIO/json.hpp"
#pragma warning(pop)
#include <fstream>
#include <algorithm>
#include <map>
#include <set>
#include <chrono>

namespace Models
{
    namespace
    {
        using Json = nlohmann::json;

        std::wstring Wide(const std::string& value)
        {
            const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                                  static_cast<int>(value.size()), nullptr, 0);
            if (count <= 0)
            {
                throw std::runtime_error("Invalid UTF-8 asset path");
            }
            std::wstring result(count, L'\0');
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                static_cast<int>(value.size()), &result[0], count);
            return result;
        }

        std::string Utf8(const std::wstring& value)
        {
            const int count =
                WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                                    nullptr, 0, nullptr, nullptr);
            std::string result(count, '\0');
            if (count)
            {
                WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                                    &result[0], count, nullptr, nullptr);
            }
            return result;
        }

        bool Exists(const std::wstring& path)
        {
            return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
        }

        std::wstring Child(const std::wstring& root, const std::string& relative)
        {
            if (relative.empty() || relative.find(':') != std::string::npos ||
                relative.find("..") != std::string::npos || relative[0] == '/' ||
                relative[0] == '\\')
            {
                throw std::runtime_error("Asset path must remain inside its package");
            }
            auto path = Wide(relative);
            std::replace(path.begin(), path.end(), L'/', L'\\');
            return root + L"\\" + path;
        }

        Json ReadJson(const std::wstring& path)
        {
            std::ifstream file(path.c_str(), std::ios::binary | std::ios::ate);
            if (!file || file.tellg() < 0 || file.tellg() > 8 * 1024 * 1024)
            {
                throw std::runtime_error("Missing or excessively large model metadata: " +
                                         Utf8(path));
            }
            file.seekg(0);
            return Json::parse(file);
        }

        int Slot(const std::string& name)
        {
            const auto& names = SlotNames();
            for (std::size_t i = 0; i < names.size(); ++i)
            {
                if (name == names[i])
                {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }
    } // namespace

    struct Repository::Impl
    {
        struct Definition
        {
            std::wstring path;
            std::string rig;
            int slot = -1;
            bool sharedNpcRig = false;
        };

        std::wstring pack;
        std::string version, library;
        bool ready = false;
        float metersPerTile = 2, speedScale = 1;
        std::map<std::string, float> transitions;
        std::map<std::string, Definition> definitions;
        std::map<std::string, Selection> selections;
        std::map<std::wstring, std::shared_ptr<Asset>> assets;
        std::set<std::string> failed, warned;
        std::map<std::string, std::vector<std::string>> roles;
        std::array<std::map<int, std::string>, 10> slots;
        std::vector<Appearance> presets;
        Json rules, rigs;
        std::map<int, std::map<std::string, Vec4>> palettes;
        std::map<std::string, int> materialIds;
        std::size_t revision = 1;
        std::map<std::string, MaterialStyle> styles;
        std::map<std::pair<std::string, std::string>, ClipCue> cues;

        void ApplyClips(Asset& asset, const std::string& rig)
        {
            for (const auto& definition : rigs.value("rigs", Json::array()))
            {
                if (definition.value("rig_id", "") != rig)
                {
                    continue;
                }
                for (const auto& source : definition.value("clips", Json::array()))
                {
                    const auto found = asset.clipNames.find(source.value("clip_id", ""));
                    if (found == asset.clipNames.end())
                    {
                        continue;
                    }
                    auto& clip = asset.clips[found->second];
                    clip.loop = source.value("loop", clip.loop);
                    clip.recommendedSpeed = source.value("recommended_speed_mps", 0.f);
                    clip.entryPhase = source.value("entry_run_cycle_phase", 0.f);
                    clip.exitPhase = source.value("exit_run_cycle_phase", 0.f);
                    if (!std::isfinite(clip.recommendedSpeed) || clip.recommendedSpeed < 0 ||
                        !std::isfinite(clip.entryPhase) || !std::isfinite(clip.exitPhase))
                    {
                        throw std::runtime_error("Invalid animation metadata");
                    }
                }
            }
        }

        std::shared_ptr<Asset> Load(const std::wstring& path, const std::string& rig)
        {
            const auto found = assets.find(path);
            if (found != assets.end())
            {
                if (!found->second)
                {
                    throw std::runtime_error("Asset file previously failed; reload after repair");
                }
                return found->second;
            }
            std::shared_ptr<Asset> asset;
            const auto started = std::chrono::steady_clock::now();
            try
            {
                asset = LoadGlb(path);
                try
                {
                    AddBossAnimations(*asset, rig);
                }
                catch (const std::exception& error)
                {
                    RenderDiagnostics::Get().Event("boss_animation_unavailable rig=" + rig +
                                                   " reason=" + error.what());
                }
                ApplyClips(*asset, rig);
            }
            catch (...)
            {
                assets.emplace(path, nullptr);
                throw;
            }
            std::size_t vertices = 0, indices = 0;
            for (const auto& mesh : asset->meshes)
            {
                vertices += mesh.vertices.size();
                indices += mesh.indices.size();
            }
            RenderDiagnostics::Get().Event(
                "model_cpu_loaded path=" + Utf8(path) +
                " meshes=" + std::to_string(asset->meshes.size()) +
                " vertices=" + std::to_string(vertices) + " indices=" + std::to_string(indices) +
                " skins=" + std::to_string(asset->skins.size()) +
                " clips=" + std::to_string(asset->clips.size()) + " load_ms=" +
                std::to_string(std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - started)
                                   .count()));
            assets.emplace(path, asset);
            return asset;
        }

        void Validate(const Appearance& appearance) const
        {
            for (const auto& required : rules.value("required_slots", Json::array()))
            {
                const int slot = Slot(required.get<std::string>());
                if (slot < 0 || slots[slot].find(appearance.parts[slot]) == slots[slot].end() ||
                    slots[slot].at(appearance.parts[slot]).empty())
                {
                    throw std::runtime_error("Missing required NPC part");
                }
            }
            for (std::size_t i = 0; i < slots.size(); ++i)
            {
                if (slots[i].find(appearance.parts[i]) == slots[i].end())
                {
                    throw std::runtime_error("Unknown NPC slot index: " +
                                             std::string(SlotNames()[i]));
                }
            }
            for (const auto& rule : rules.value("rules", Json::array()))
            {
                bool applies = true;
                for (const auto& item : rule.at("if").items())
                {
                    const int slot = Slot(item.key());
                    if (slot < 0)
                    {
                        throw std::runtime_error("Unknown assembly rule slot");
                    }
                    const auto allowed = item.value().get<std::vector<int>>();
                    applies = applies && std::find(allowed.begin(), allowed.end(),
                                                   appearance.parts[slot]) != allowed.end();
                }
                if (!applies)
                {
                    continue;
                }
                for (const auto& item : rule.at("allowed").items())
                {
                    const int slot = Slot(item.key());
                    if (slot < 0)
                    {
                        throw std::runtime_error("Unknown assembly rule slot");
                    }
                    const auto allowed = item.value().get<std::vector<int>>();
                    if (std::find(allowed.begin(), allowed.end(), appearance.parts[slot]) ==
                        allowed.end())
                    {
                        throw std::runtime_error("NPC assembly rejected: " +
                                                 rule.value("reason_ko", "incompatible parts"));
                    }
                }
            }
        }
    };

    Repository::Repository() : impl(new Impl())
    {
    }

    Repository::~Repository() = default;

    bool Repository::Initialize()
    {
        try
        {
            wchar_t executable[32768] = {};
            const DWORD count = GetModuleFileNameW(nullptr, executable, 32768);
            if (!count || count >= 32768)
            {
                throw std::runtime_error("Cannot resolve executable path");
            }
            std::wstring directory(executable, count);
            directory = directory.substr(0, directory.find_last_of(L"\\/"));
            Json config;
            for (const auto& candidate : {directory + L"\\ModelAssets.json",
                                          directory + L"\\..\\SimpleGame\\ModelAssets.json",
                                          directory + L"\\..\\..\\SimpleGame\\ModelAssets.json"})
            {
                if (Exists(candidate))
                {
                    config = ReadJson(candidate);
                    break;
                }
            }
            if (config.value("schema_version", 0) != 1)
            {
                throw std::runtime_error("Missing ModelAssets.json schema 1");
            }
            const auto findPack = [&](const std::string& folder) -> std::wstring
            {
                for (const auto& root : {directory + L"\\Assets", directory + L"\\..\\Assets",
                                         directory + L"\\..\\..\\Assets"})
                {
                    const auto candidate = Child(root, folder);
                    if (Exists(candidate))
                    {
                        return candidate;
                    }
                }
                return {};
            };
            impl->pack = findPack(config.at("pack").get<std::string>());
            if (impl->pack.empty())
            {
                throw std::runtime_error("Configured asset package not found");
            }
            impl->metersPerTile = config.value("meters_per_tile", 2.f);
            impl->speedScale = config.value("animation_speed_scale", 1.f);
            if (!std::isfinite(impl->metersPerTile) || impl->metersPerTile < .01f ||
                impl->metersPerTile > 100 || !std::isfinite(impl->speedScale) ||
                impl->speedScale <= 0 || impl->speedScale > 10)
            {
                throw std::runtime_error("Invalid model scale/animation speed configuration");
            }
            for (const auto& role : config.at("roles").items())
            {
                impl->roles[role.key()] = role.value().get<std::vector<std::string>>();
            }
            const auto npcCatalog = ReadJson(Child(impl->pack, "Metadata/npc_part_catalog.json"));
            impl->version = npcCatalog.at("catalog_version").get<std::string>();
            impl->library = npcCatalog.value("full_skinned_library", "");
            for (std::size_t slot = 0; slot < SlotNames().size(); ++slot)
            {
                for (const auto& entry : npcCatalog.at("slots").at(SlotNames()[slot]))
                {
                    const int index = entry.at("index").get<int>();
                    const auto& id = entry.at("mesh_id");
                    impl->slots[slot].emplace(index, id.is_null() ? "" : id.get<std::string>());
                }
            }
            // Any metadata catalog containing assets/mobs rows can append new IDs/files.
            WIN32_FIND_DATAW found = {};
            const auto pattern = impl->pack + L"\\Metadata\\*.json";
            HANDLE search = FindFirstFileW(pattern.c_str(), &found);
            if (search != INVALID_HANDLE_VALUE)
            {
                try
                {
                    do
                    {
                        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                        {
                            continue;
                        }
                        const auto catalog =
                            ReadJson(impl->pack + L"\\Metadata\\" + found.cFileName);
                        for (const char* key : {"assets", "mobs"})
                        {
                            if (!catalog.contains(key) || !catalog[key].is_array())
                            {
                                continue;
                            }
                            for (const auto& row : catalog[key])
                            {
                                if (!row.contains("mesh_id") || !row.contains("file"))
                                {
                                    continue;
                                }
                                Impl::Definition definition;
                                definition.path =
                                    Child(impl->pack, row.at("file").get<std::string>());
                                definition.rig = row.value("rig_id", "");
                                definition.slot = Slot(row.value("slot", ""));
                                const auto id = row.at("mesh_id").get<std::string>();
                                const auto old = impl->definitions.find(id);
                                if (old != impl->definitions.end() &&
                                    old->second.path != definition.path)
                                {
                                    throw std::runtime_error("Conflicting model catalog ID: " + id);
                                }
                                impl->definitions[id] = std::move(definition);
                            }
                        }
                    } while (FindNextFileW(search, &found));
                }
                catch (...)
                {
                    FindClose(search);
                    throw;
                }
                FindClose(search);
            }
            if (config.contains("monster_pack"))
            {
                try
                {
                    const auto monsterPack = findPack(config.at("monster_pack").get<std::string>());
                    if (monsterPack.empty())
                    {
                        throw std::runtime_error("Configured monster package not found");
                    }
                    const auto catalog =
                        ReadJson(Child(monsterPack, "Metadata/monster_catalog.json"));
                    std::map<std::string, Impl::Definition> monsters;
                    for (const auto& row : catalog.at("monsters"))
                    {
                        Impl::Definition definition;
                        const auto id = row.at("mesh_id").get<std::string>();
                        definition.path = Child(monsterPack, row.at("file").get<std::string>());
                        definition.rig = row.value("rig_id", "");
                        const auto pose = row.find("compatible_bind_pose");
                        definition.sharedNpcRig = row.value("class", "") == "HUM" &&
                                                  pose != row.end() && pose->is_string() &&
                                                  *pose == "RIG_NPC_Common_v2";
                        if (impl->definitions.count(id) ||
                            !monsters.emplace(id, std::move(definition)).second)
                        {
                            throw std::runtime_error("Conflicting monster catalog ID: " + id);
                        }
                    }
                    impl->definitions.insert(monsters.begin(), monsters.end());
                }
                catch (const std::exception& error)
                {
                    RenderDiagnostics::Get().Event(
                        std::string("monster_catalog_unavailable reason=") + error.what());
                }
            }
            for (const auto& extra : config.value("additional_packs", Json::array()))
            {
                const auto root = findPack(extra.at("pack").get<std::string>());
                if (root.empty())
                {
                    throw std::runtime_error("Additional asset package not found");
                }
                const auto catalog = ReadJson(Child(root, extra.at("catalog").get<std::string>()));
                const auto replacements = extra.value("replace_ids", std::vector<std::string>());
                std::set<std::string> seen;
                for (const auto& row : catalog.at("assets"))
                {
                    const auto id = row.at("mesh_id").get<std::string>();
                    if (!seen.insert(id).second)
                    {
                        throw std::runtime_error("Duplicate additional asset ID");
                    }
                    if (impl->definitions.count(id) &&
                        std::find(replacements.begin(), replacements.end(), id) ==
                            replacements.end())
                    {
                        throw std::runtime_error("Additional asset override must be explicit: " +
                                                 id);
                    }
                    Impl::Definition definition;
                    definition.path = Child(root, row.at("file").get<std::string>());
                    definition.rig = row.value("rig_id", "");
                    impl->definitions[id] = std::move(definition);
                }
                if (extra.contains("combat_clips"))
                {
                    const auto document =
                        ReadJson(Child(root, extra.at("combat_clips").get<std::string>()));
                    for (const auto& humanoid : document.at("humanoids"))
                    {
                        for (const auto& row : humanoid.at("clips"))
                        {
                            ClipCue cue;
                            cue.duration = row.at("duration_seconds").get<double>();
                            for (const auto& event : row.value("events", Json::array()))
                            {
                                const auto name = event.at("name").get<std::string>();
                                if (name == "cast_release" || name == "hit_open")
                                {
                                    cue.release = event.at("normalized_time").get<double>();
                                    break;
                                }
                            }
                            if (!std::isfinite(cue.duration) || cue.duration <= 0 ||
                                !std::isfinite(cue.release) || cue.release < 0 || cue.release > 1)
                            {
                                throw std::runtime_error("Invalid combat visual cue");
                            }
                            impl->cues[{humanoid.at("mesh_id").get<std::string>(),
                                        row.at("clip_id").get<std::string>()}] = cue;
                        }
                    }
                }
            }
            const auto styles = config.value("material_states", Json::object());
            for (auto i = styles.begin(); i != styles.end(); ++i)
            {
                MaterialStyle style;
                style.material = i.value().at("material").get<std::string>();
                style.color = i.value().at("color").get<Vec4>();
                style.emission = i.value().at("emission").get<Vec3>();
                for (float value : style.color)
                {
                    if (!std::isfinite(value) || value < 0)
                    {
                        throw std::runtime_error("Invalid material color");
                    }
                }
                for (float value : style.emission)
                {
                    if (!std::isfinite(value) || value < 0)
                    {
                        throw std::runtime_error("Invalid material emission");
                    }
                }
                impl->styles[i.key()] = style;
            }
            impl->rules = ReadJson(Child(impl->pack, "Metadata/assembly_rules.json"));
            impl->rigs = ReadJson(Child(impl->pack, "Metadata/rigs_and_clips.json"));
            const auto gait = ReadJson(Child(impl->pack, "Metadata/gait_and_blending.json"));
            for (const auto& item : gait.at("suggested_transition_seconds").items())
            {
                const float seconds = item.value().get<float>();
                if (!std::isfinite(seconds) || seconds <= 0 || seconds > 10)
                {
                    throw std::runtime_error("Invalid animation transition duration");
                }
                impl->transitions[item.key()] = seconds;
            }
            const auto presetDocument = ReadJson(Child(impl->pack, "Metadata/npc_presets.json"));
            for (const auto& preset : presetDocument.at("npcs"))
            {
                Appearance appearance;
                appearance.catalogVersion = impl->version;
                appearance.palette = preset.value("palette_index", 0);
                for (std::size_t slot = 0; slot < SlotNames().size(); ++slot)
                {
                    appearance.parts[slot] = preset.at("parts").at(SlotNames()[slot]).get<int>();
                }
                impl->Validate(appearance);
                impl->presets.push_back(std::move(appearance));
            }
            if (impl->presets.empty())
            {
                throw std::runtime_error("No valid NPC authoring presets");
            }
            const auto palettes = ReadJson(Child(impl->pack, "Metadata/palettes.json"));
            if (palettes.value("color_space", "") != "linear RGB")
            {
                throw std::runtime_error("Palette colors must be linear RGB");
            }
            for (const auto& palette : palettes.at("palettes"))
            {
                auto& colors = impl->palettes[palette.at("index").get<int>()];
                for (const auto& color : palette.at("overrides").items())
                {
                    const auto rgb = color.value().get<Vec3>();
                    for (float value : rgb)
                    {
                        if (!std::isfinite(value) || value < 0 || value > 1)
                        {
                            throw std::runtime_error("Invalid linear palette RGB");
                        }
                    }
                    colors[color.key()] = {{rgb[0], rgb[1], rgb[2], 1}};
                }
            }
            if (impl->palettes.size() > 256)
            {
                throw std::runtime_error("Palette count limit exceeded");
            }
            impl->ready = true;
            RenderDiagnostics::Get().Event("model_catalog_ready version=" + impl->version +
                                           " root=" + Utf8(impl->pack) +
                                           " ids=" + std::to_string(impl->definitions.size()) +
                                           " presets=" + std::to_string(impl->presets.size()));
            return true;
        }
        catch (const std::exception& error)
        {
            RenderDiagnostics::Get().Event(std::string("model_catalog_failed reason=") +
                                           error.what());
            return false;
        }
    }

    const Selection* Repository::Resolve(const std::string& id)
    {
        if (!impl->ready || impl->failed.count(id))
        {
            return nullptr;
        }
        const auto existing = impl->selections.find(id);
        if (existing != impl->selections.end())
        {
            return &existing->second;
        }
        try
        {
            const auto found = impl->definitions.find(id);
            if (found == impl->definitions.end())
            {
                throw std::runtime_error("Unknown mesh catalog ID");
            }
            Selection selection;
            const auto& definition = found->second;
            if (definition.slot >= 0 && !impl->library.empty())
            {
                auto library = impl->Load(Child(impl->pack, impl->library), definition.rig);
                const auto mesh = library->meshNames.find(id);
                if (mesh != library->meshNames.end())
                {
                    selection.asset = selection.animationSource = library;
                    selection.meshes.push_back(mesh->second);
                }
                else
                {
                    auto part = impl->Load(definition.path, definition.rig);
                    selection.asset = part;
                    selection.animationSource = library;
                    selection.sharedBinding = BindSharedRig(*part, *library);
                    for (std::size_t i = 0; i < part->meshes.size(); ++i)
                    {
                        selection.meshes.push_back(static_cast<int>(i));
                    }
                }
            }
            else
            {
                auto asset = impl->Load(definition.path, definition.rig);
                selection.asset = selection.animationSource = asset;
                if (definition.sharedNpcRig && !impl->library.empty())
                {
                    try
                    {
                        auto library =
                            impl->Load(Child(impl->pack, impl->library), "RIG_NPC_Common_v2");
                        selection.sharedBinding = BindSharedRig(*asset, *library);
                        selection.animationSource = library;
                    }
                    catch (const std::exception& error)
                    {
                        RenderDiagnostics::Get().Event("monster_shared_rig_unavailable id=" + id +
                                                       " reason=" + error.what());
                    }
                }
                for (std::size_t i = 0; i < asset->meshes.size(); ++i)
                {
                    selection.meshes.push_back(static_cast<int>(i));
                }
            }
            if (selection.meshes.empty())
            {
                throw std::runtime_error("No meshes for catalog selection");
            }
            return &impl->selections.emplace(id, std::move(selection)).first->second;
        }
        catch (const std::exception& error)
        {
            impl->failed.insert(id);
            RenderDiagnostics::Get().Event("model_load_failed id=" + id +
                                           " reason=" + error.what());
            return nullptr;
        }
    }

    std::vector<const Selection*> Repository::Assemble(const Appearance& appearance)
    {
        if (!impl->ready)
        {
            return {};
        }
        try
        {
            impl->Validate(appearance);
            std::vector<const Selection*> result;
            for (std::size_t slot = 0; slot < appearance.parts.size(); ++slot)
            {
                const auto& id = impl->slots[slot].at(appearance.parts[slot]);
                if (id.empty())
                {
                    continue;
                }
                const auto* selection = Resolve(id);
                if (!selection)
                {
                    return {};
                }
                result.push_back(selection);
            }
            return result;
        }
        catch (const std::exception& error)
        {
            if (impl->warned.insert(error.what()).second)
            {
                RenderDiagnostics::Get().Event(std::string("npc_assembly_failed reason=") +
                                               error.what());
            }
            return {};
        }
    }

    Appearance Repository::DefaultAppearance(const std::string& id) const
    {
        if (impl->presets.empty())
        {
            return Appearance();
        }
        std::uint64_t hash = 14695981039346656037ULL;
        for (unsigned char byte : id)
        {
            hash = (hash ^ byte) * 1099511628211ULL;
        }
        return impl->presets[hash % impl->presets.size()];
    }

    std::string Repository::Role(const std::string& role, unsigned variant) const
    {
        const auto found = impl->roles.find(role);
        return found == impl->roles.end() || found->second.empty()
                   ? ""
                   : found->second[variant % found->second.size()];
    }

    std::vector<std::string> Repository::RoleMeshIds() const
    {
        std::set<std::string> unique;
        for (const auto& role : impl->roles)
        {
            unique.insert(role.second.begin(), role.second.end());
        }
        return {unique.begin(), unique.end()};
    }

    int Repository::MaterialIndex(const std::string& name)
    {
        const auto found = impl->materialIds.find(name);
        if (found != impl->materialIds.end())
        {
            return found->second;
        }
        const int index = static_cast<int>(impl->materialIds.size());
        impl->materialIds.emplace(name, index);
        ++impl->revision;
        return index;
    }

    int Repository::MaterialCount() const
    {
        return static_cast<int>(impl->materialIds.size());
    }

    int Repository::PaletteRow(int index) const
    {
        const auto found = impl->palettes.find(index);
        return found == impl->palettes.end()
                   ? -1
                   : static_cast<int>(std::distance(impl->palettes.begin(), found));
    }

    std::vector<Vec4> Repository::PalettePixels() const
    {
        std::vector<Vec4> result;
        for (const auto& palette : impl->palettes)
        {
            const auto base = result.size();
            result.resize(base + impl->materialIds.size(), Vec4{{0, 0, 0, -1}});
            for (const auto& material : impl->materialIds)
            {
                const auto found = palette.second.find(material.first);
                if (found != palette.second.end())
                {
                    result[base + material.second] = found->second;
                }
            }
        }
        if (result.empty())
        {
            result.push_back({{0, 0, 0, -1}});
        }
        return result;
    }

    bool Repository::Ready() const
    {
        return impl->ready;
    }

    std::size_t Repository::Revision() const
    {
        return impl->revision;
    }

    float Repository::MetersPerTile() const
    {
        return impl->metersPerTile;
    }

    float Repository::AnimationSpeedScale() const
    {
        return impl->speedScale;
    }

    float Repository::TransitionSeconds(const std::string& name) const
    {
        const auto found = impl->transitions.find(name);
        return found == impl->transitions.end() ? .15f : found->second;
    }

    MaterialStyle Repository::Style(const std::string& name) const
    {
        const auto found = impl->styles.find(name);
        return found == impl->styles.end() ? MaterialStyle() : found->second;
    }

    ClipCue Repository::Cue(const std::string& mesh, const std::string& clip) const
    {
        const auto found = impl->cues.find({mesh, clip});
        return found == impl->cues.end() ? ClipCue() : found->second;
    }

    const std::wstring& Repository::PackPath() const
    {
        return impl->pack;
    }
} // namespace Models
