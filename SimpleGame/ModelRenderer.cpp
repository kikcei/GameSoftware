#include "stdafx.h"
#include "ModelRenderer.h"
#include "ShaderLoader.h"
#include "RenderDiagnostics.h"
#include "BoundedCache.h"
#include <cstddef>
#include <map>
#include <set>
#include <tuple>

namespace Models
{
    struct ModelRenderer::Impl
    {
        struct Instance
        {
            Vec4 anchor;  // screen x/y, authored uniform scale, yaw radians
            Vec4 options; // zoom, camera-relative depth, transform matrix base, palette row/base
            Vec4 styleColor, styleEmission; // emission.w is the global material ID, -1 disables
        };

        static_assert(sizeof(Instance) == 4 * sizeof(Vec4),
                      "Model instance shader layout must match four vec4 attributes");

        struct GpuMesh
        {
            GLuint vao = 0, vertices = 0, indices = 0;
            GLsizei indexCount = 0;

            ~GpuMesh()
            {
                if (vao)
                {
                    glDeleteVertexArrays(1, &vao);
                }
                if (vertices)
                {
                    glDeleteBuffers(1, &vertices);
                }
                if (indices)
                {
                    glDeleteBuffers(1, &indices);
                }
            }
        };

        using MeshKey = std::pair<std::uintptr_t, int>;
        using PoseKey = std::tuple<std::uintptr_t, std::uintptr_t, std::string, long long,
                                   std::string, long long, int, bool, bool, bool, bool>;
        Repository assets;
        GLuint program = 0, instances = 0, poseBuffer = 0, poseTexture = 0, colorBuffer = 0,
               colorTexture = 0;
        GLint viewport = -1, linear = -1, meterScale = -1;
        GLint maximumTexels = 0;
        std::size_t colorRevision = 0, instanceCapacity = 0;
        std::map<MeshKey, std::unique_ptr<GpuMesh>> gpuMeshes;
        std::map<MeshKey, std::vector<Instance>> batches;
        BoundedCache<PoseKey, Pose> sourcePoses{256, 8 * 1024 * 1024};
        BoundedCache<PoseKey, std::vector<Matrix>> palettes{512, 8 * 1024 * 1024};
        std::map<PoseKey, int> poseOffsets;
        std::vector<Matrix> matrices;
        std::vector<Instance> upload;
        std::vector<std::pair<MeshKey, Instance>> pending;
        std::set<std::string> warned;
        RenderStats stats;
        bool ready = false;

        ~Impl()
        {
            gpuMeshes.clear();
            if (instances)
            {
                glDeleteBuffers(1, &instances);
            }
            if (poseBuffer)
            {
                glDeleteBuffers(1, &poseBuffer);
            }
            if (colorBuffer)
            {
                glDeleteBuffers(1, &colorBuffer);
            }
            if (poseTexture)
            {
                glDeleteTextures(1, &poseTexture);
            }
            if (colorTexture)
            {
                glDeleteTextures(1, &colorTexture);
            }
            if (program)
            {
                glDeleteProgram(program);
            }
        }

        void Warn(const std::string& message)
        {
            if (warned.insert(message).second)
            {
                RenderDiagnostics::Get().Event("model_render_fallback reason=" + message);
            }
        }

        GpuMesh& MeshBuffer(const Selection& selection, int meshIndex)
        {
            const MeshKey key(reinterpret_cast<std::uintptr_t>(selection.asset.get()), meshIndex);
            auto found = gpuMeshes.find(key);
            if (found != gpuMeshes.end())
            {
                return *found->second;
            }
            const auto& mesh = selection.asset->meshes.at(meshIndex);
            auto gpu = std::unique_ptr<GpuMesh>(new GpuMesh());
            auto vertices = mesh.vertices; // One-time remap; never regenerate geometry per frame.
            std::vector<int> materialMap;
            for (const auto& material : selection.asset->materials)
            {
                materialMap.push_back(assets.MaterialIndex(material.name));
            }
            for (auto& vertex : vertices)
            {
                vertex.surface[0] =
                    static_cast<float>(materialMap.at(static_cast<std::size_t>(vertex.surface[0])));
            }
            glGenVertexArrays(1, &gpu->vao);
            glGenBuffers(1, &gpu->vertices);
            glGenBuffers(1, &gpu->indices);
            glBindVertexArray(gpu->vao);
            glBindBuffer(GL_ARRAY_BUFFER, gpu->vertices);
            glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(),
                         GL_STATIC_DRAW);
            const std::size_t offsets[] = {
                offsetof(Vertex, position),    offsetof(Vertex, normal),
                offsetof(Vertex, color),       offsetof(Vertex, emission),
                offsetof(Vertex, joints),      offsetof(Vertex, weights),
                offsetof(Vertex, jointsExtra), offsetof(Vertex, weightsExtra),
                offsetof(Vertex, surface),     offsetof(Vertex, tint)};
            const GLint sizes[] = {3, 3, 4, 4, 4, 4, 4, 4, 4, 4};
            for (GLuint i = 0; i < 10; ++i)
            {
                glEnableVertexAttribArray(i);
                glVertexAttribPointer(i, sizes[i], GL_FLOAT, GL_FALSE, sizeof(Vertex),
                                      reinterpret_cast<void*>(offsets[i]));
                glVertexAttribDivisor(i, 0);
            }
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->indices);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, mesh.indices.size() * sizeof(std::uint32_t),
                         mesh.indices.data(), GL_STATIC_DRAW);
            glBindVertexArray(0);
            gpu->indexCount = static_cast<GLsizei>(mesh.indices.size());
            stats.uploadBytes +=
                vertices.size() * sizeof(Vertex) + mesh.indices.size() * sizeof(std::uint32_t);
            ++stats.meshUploads;
            RenderDiagnostics::Get().Event("model_gpu_cached mesh=" + mesh.name +
                                           " vertices=" + std::to_string(vertices.size()) +
                                           " triangles=" + std::to_string(mesh.indices.size() / 3));
            return *gpuMeshes.emplace(key, std::move(gpu)).first->second;
        }

        int PoseOffset(const Selection& selection, AnimationSample sample)
        {
            // The supplied clips are baked at 30 fps. Share matching samples across NPCs/parts.
            if (selection.animationSource->clips.empty())
            {
                sample = AnimationSample();
                sample.clip.clear();
            }
            if (sample.previousClip.empty())
            {
                sample.previousTime = 0;
                sample.previousLoop = true;
                sample.blend = 1;
            }
            if (!std::isfinite(sample.time) || !std::isfinite(sample.previousTime) ||
                !std::isfinite(sample.blend))
            {
                throw std::runtime_error("Non-finite animation sample");
            }
            const auto wrap = [&](const std::string& name, double seconds, bool loop)
            {
                const auto found = selection.animationSource->clipNames.find(name);
                if (found == selection.animationSource->clipNames.end())
                {
                    return 0.0;
                }
                const double duration = selection.animationSource->clips[found->second].duration;
                seconds = (std::max)(0.0, seconds);
                return loop && duration > 0 ? std::fmod(seconds, duration)
                                            : (std::min)(seconds, duration);
            };
            sample.time = wrap(sample.clip, sample.time, sample.loop);
            sample.previousTime =
                wrap(sample.previousClip, sample.previousTime, sample.previousLoop);
            const auto frame = [](double time)
            {
                return static_cast<long long>(
                    std::floor((std::min)(time, 100000000.0) * 30.0 + .0001));
            };
            const int blend =
                static_cast<int>((std::max)(0.f, (std::min)(1.f, sample.blend)) * 30.f);
            const PoseKey key(reinterpret_cast<std::uintptr_t>(selection.asset.get()),
                              reinterpret_cast<std::uintptr_t>(selection.animationSource.get()),
                              sample.clip, frame(sample.time), sample.previousClip,
                              frame(sample.previousTime), blend, sample.loop, sample.previousLoop,
                              sample.keepRootRotation, sample.keepBakedJumpHeight);
            const auto found = poseOffsets.find(key);
            if (found != poseOffsets.end())
            {
                ++stats.poseCacheHits;
                return found->second;
            }
            const auto* palette = palettes.Find(key);
            if (palette)
            {
                ++stats.persistentPoseHits;
                ++stats.poseCacheHits;
            }
            else
            {
                auto sourceKey = key;
                std::get<0>(sourceKey) = std::get<1>(sourceKey);
                const auto* source = sourcePoses.Find(sourceKey);
                if (!source)
                {
                    sample.time = frame(sample.time) / 30.0;
                    sample.previousTime = frame(sample.previousTime) / 30.0;
                    sample.blend = blend / 30.f;
                    auto pose = Evaluate(*selection.animationSource, sample);
                    const auto bytes = pose.globals.capacity() * sizeof(Matrix);
                    source = &sourcePoses.Store(sourceKey, std::move(pose), bytes);
                    ++stats.poseEvaluations;
                }
                auto calculated = Palette(*selection.asset, *source, selection.sharedBinding);
                const auto bytes = calculated.capacity() * sizeof(Matrix);
                palette = &palettes.Store(key, std::move(calculated), bytes);
                ++stats.paletteBuilds;
            }
            if ((matrices.size() + palette->size()) * 4 > static_cast<std::size_t>(maximumTexels))
            {
                throw std::runtime_error("Per-frame joint texture buffer capacity exceeded");
            }
            const int offset = static_cast<int>(matrices.size());
            matrices.insert(matrices.end(), palette->begin(), palette->end());
            poseOffsets.emplace(key, offset);
            return offset;
        }

        void Observe(Component& component, double x, double y, double clock)
        {
            const double elapsed =
                component.observedTime >= 0 ? (std::max)(0.0, clock - component.observedTime) : 0;
            const double dx = x - component.lastX, dy = y - component.lastY;
            const double distance = std::hypot(dx, dy);
            if (elapsed > 0 && elapsed < 1 && distance > .00001)
            {
                component.motionSpeed = static_cast<float>(distance / elapsed);
                component.lastMotionTime = clock;
            }
            else if (component.lastMotionTime < 0 || elapsed >= 1)
            {
                component.motionSpeed = 0;
                component.lastMotionTime = clock;
            }
            const float speed = clock - component.lastMotionTime <= component.movementHoldSeconds
                                    ? component.motionSpeed
                                    : 0;
            const auto& source = *component.selections.front().animationSource;
            float rate = component.playbackRate;
            const bool action =
                !component.actionClip.empty() && source.clipNames.count(component.actionClip) != 0;
            if (action)
            {
                component.animation.Play(component.actionClip, component.actionLoop,
                                         component.observedTime < 0 || elapsed >= 1 ? 0.f : .1f,
                                         component.actionTime);
            }
            else if (component.autoLocomotion && !source.clips.empty())
            {
                const float pace = speed * assets.MetersPerTile() * assets.AnimationSpeedScale();
                const auto speedOf = [&](const std::string& name, float fallback)
                {
                    const auto found = source.clipNames.find(name);
                    return found != source.clipNames.end() &&
                                   source.clips[found->second].recommendedSpeed > 0
                               ? source.clips[found->second].recommendedSpeed
                               : fallback;
                };
                const bool moving = speed > .03f;
                const bool running = !component.civilianWalk &&
                                     pace > (speedOf("Walk", .72f) + speedOf("Run", 1.75f)) * .5f;
                const std::string clip =
                    moving ? (running ? "Run" : "Walk")
                           : (component.combatant && source.clipNames.count("Combat_Idle")
                                  ? "Combat_Idle"
                                  : "Idle");
                component.animation.Play(
                    clip, true,
                    assets.TransitionSeconds(clip == "Idle" ||
                                                     component.animation.CurrentClip() == "Idle"
                                                 ? "idle_walk"
                                                 : "walk_run"));
                rate =
                    moving
                        ? (std::max)(.1f,
                                     (std::min)(32.f, pace / speedOf(clip, running ? 1.75f : .72f)))
                        : 1.f;
                if (moving && component.civilianWalk)
                {
                    // Road travel is measured in tiles; keep civilian walking cadence readable.
                    rate = (std::max)(.65f, (std::min)(1.8f, rate * .4f));
                }
            }
            if (component.autoLocomotion && !component.manualHeading && distance > .00001 &&
                speed > .03f && elapsed < 1)
            {
                component.targetHeading = static_cast<float>(std::atan2(dx, dy));
            }
            if (component.autoLocomotion && (component.manualHeading || speed > .03f) &&
                elapsed < 1)
            {
                const float delta =
                    std::remainder(component.targetHeading - component.heading, 6.283185307f);
                component.heading +=
                    delta * (std::min)(1.f, static_cast<float>(elapsed / assets.TransitionSeconds(
                                                                             "direction_turn")));
            }
            component.animation.Advance(elapsed, rate);
            if (action)
            {
                component.animation.Seek(component.actionTime);
            }
            component.lastX = x;
            component.lastY = y;
            component.observedTime = clock;
        }
    };

    ModelRenderer::ModelRenderer() : impl(new Impl())
    {
    }

    ModelRenderer::~ModelRenderer() = default;

    bool ModelRenderer::Initialize()
    {
        if (!impl->assets.Initialize())
        {
            return false;
        }
        impl->program = ShaderLoader::LoadProgram(L"Model.vs", L"Model.fs");
        if (!impl->program)
        {
            return false;
        }
        impl->viewport = glGetUniformLocation(impl->program, "viewport");
        impl->linear = glGetUniformLocation(impl->program, "linearScene");
        impl->meterScale = glGetUniformLocation(impl->program, "metersPerTile");
        glUseProgram(impl->program);
        glUniform1i(glGetUniformLocation(impl->program, "jointMatrices"), 0);
        glUniform1i(glGetUniformLocation(impl->program, "materialPalettes"), 1);
        glUseProgram(0);
        glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &impl->maximumTexels);
        glGenBuffers(1, &impl->instances);
        glGenBuffers(1, &impl->poseBuffer);
        glGenBuffers(1, &impl->colorBuffer);
        glGenTextures(1, &impl->poseTexture);
        glGenTextures(1, &impl->colorTexture);
        impl->ready = impl->instances && impl->poseBuffer && impl->colorBuffer &&
                      impl->poseTexture && impl->colorTexture && impl->maximumTexels >= 4096;
        return impl->ready;
    }

    void ModelRenderer::Warmup(const std::vector<Appearance>& appearances)
    {
        if (!impl->ready)
        {
            return;
        }
        const auto started = std::chrono::steady_clock::now();
        const auto prepare = [this](const Selection& selection)
        {
            for (const int mesh : selection.meshes)
            {
                impl->MeshBuffer(selection, mesh);
            }
        };
        try
        {
            for (const auto& id : impl->assets.RoleMeshIds())
            {
                if (const auto* selection = impl->assets.Resolve(id))
                {
                    prepare(*selection);
                }
            }
            for (const auto& appearance : appearances)
            {
                for (const auto* selection : impl->assets.Assemble(appearance))
                {
                    prepare(*selection);
                }
            }
            RenderDiagnostics::Get().Event(
                "model_warmup_ms=" +
                std::to_string(std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - started)
                                   .count()) +
                " cached_meshes=" + std::to_string(impl->gpuMeshes.size()));
        }
        catch (const std::exception& error)
        {
            impl->Warn(std::string("Model warmup: ") + error.what());
        }
    }

    Repository& ModelRenderer::Assets()
    {
        return impl->assets;
    }

    bool ModelRenderer::Ready() const
    {
        return impl->ready;
    }

    RenderStats ModelRenderer::Stats() const
    {
        auto result = impl->stats;
        result.poseCacheBytes = impl->sourcePoses.Bytes() + impl->palettes.Bytes();
        return result;
    }

    void ModelRenderer::Begin()
    {
        impl->stats = RenderStats();
        for (auto& batch : impl->batches)
        {
            batch.second.clear();
        }
        impl->poseOffsets.clear();
        impl->matrices.clear();
        impl->upload.clear();
    }

    bool ModelRenderer::Queue(Component& component, Placement placement, double worldX,
                              double worldY, double clock)
    {
        if (!enabled || !impl->ready)
        {
            return false;
        }
        try
        {
            if (!component.resolved)
            {
                if (component.npc)
                {
                    for (const auto* selection : impl->assets.Assemble(component.appearance))
                    {
                        component.selections.push_back(*selection);
                    }
                }
                else if (const auto* selection = impl->assets.Resolve(component.meshId))
                {
                    component.selections.push_back(*selection);
                }
                component.resolved = true;
            }
            if (component.selections.empty())
            {
                return false;
            }
            impl->Observe(component, worldX, worldY, clock);
            const auto sample = component.animation.Sample();
            auto& pending = impl->pending;
            pending.clear();
            // Validate the complete outfit before submitting any of its parts.
            for (const auto& selection : component.selections)
            {
                const int base = impl->PoseOffset(selection, sample);
                for (const int meshIndex : selection.meshes)
                {
                    impl->MeshBuffer(selection, meshIndex);
                    const auto& mesh = selection.asset->meshes[meshIndex];
                    const Impl::MeshKey key(reinterpret_cast<std::uintptr_t>(selection.asset.get()),
                                            meshIndex);
                    Impl::Instance instance;
                    instance.anchor = {{placement.x, placement.y, placement.scale * component.scale,
                                        component.heading}};
                    instance.options = {{placement.zoom, placement.depth,
                                         static_cast<float>(base + mesh.transformOffset),
                                         component.npc ? static_cast<float>(impl->assets.PaletteRow(
                                                             component.appearance.palette))
                                                       : -1.f}};
                    instance.styleColor = component.materialStyle.color;
                    instance.styleEmission = {
                        {component.materialStyle.emission[0], component.materialStyle.emission[1],
                         component.materialStyle.emission[2],
                         component.materialStyle.material.empty()
                             ? -1.f
                             : static_cast<float>(
                                   impl->assets.MaterialIndex(component.materialStyle.material))}};
                    pending.emplace_back(key, instance);
                }
            }
            for (const auto& item : pending)
            {
                impl->batches[item.first].push_back(item.second);
            }
            return true;
        }
        catch (const std::exception& error)
        {
            impl->Warn(error.what());
            return false;
        }
    }

    void ModelRenderer::Flush(int width, int height, bool hdr)
    {
        std::size_t count = 0;
        for (const auto& batch : impl->batches)
        {
            count += batch.second.size();
        }
        if (!impl->ready || count == 0)
        {
            return;
        }
        if (impl->colorRevision != impl->assets.Revision())
        {
            const auto colors = impl->assets.PalettePixels();
            if (colors.size() > static_cast<std::size_t>(impl->maximumTexels))
            {
                impl->Warn("Material palette texture buffer capacity exceeded");
                return;
            }
            glBindBuffer(GL_TEXTURE_BUFFER, impl->colorBuffer);
            glBufferData(GL_TEXTURE_BUFFER, colors.size() * sizeof(Vec4), colors.data(),
                         GL_STATIC_DRAW);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_BUFFER, impl->colorTexture);
            glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, impl->colorBuffer);
            impl->colorRevision = impl->assets.Revision();
            impl->stats.uploadBytes += colors.size() * sizeof(Vec4);
        }
        glBindBuffer(GL_TEXTURE_BUFFER, impl->poseBuffer);
        glBufferData(GL_TEXTURE_BUFFER, impl->matrices.size() * sizeof(Matrix),
                     impl->matrices.data(), GL_STREAM_DRAW);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_BUFFER, impl->poseTexture);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, impl->poseBuffer);
        for (const auto& batch : impl->batches)
        {
            for (auto instance : batch.second)
            {
                if (instance.options[3] >= 0)
                {
                    instance.options[3] *= impl->assets.MaterialCount();
                }
                impl->upload.push_back(instance);
            }
        }
        glBindBuffer(GL_ARRAY_BUFFER, impl->instances);
        if (count > impl->instanceCapacity)
        {
            impl->instanceCapacity =
                (std::max)(count,
                           impl->instanceCapacity ? impl->instanceCapacity * 2 : std::size_t(1024));
        }
        glBufferData(GL_ARRAY_BUFFER, impl->instanceCapacity * sizeof(Impl::Instance), nullptr,
                     GL_STREAM_DRAW);
        glBufferSubData(GL_ARRAY_BUFFER, 0, impl->upload.size() * sizeof(Impl::Instance),
                        impl->upload.data());
        impl->stats.uploadBytes +=
            impl->matrices.size() * sizeof(Matrix) + impl->upload.size() * sizeof(Impl::Instance);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE); // Per-material sidedness is handled in the fragment shader.
        glDisable(GL_BLEND);     // Supported model profile is opaque/alpha-mask.
        glUseProgram(impl->program);
        glUniform2f(impl->viewport, static_cast<float>(width), static_cast<float>(height));
        glUniform1i(impl->linear, hdr ? 1 : 0);
        glUniform1f(impl->meterScale, impl->assets.MetersPerTile());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_BUFFER, impl->colorTexture);
        std::size_t first = 0;
        for (const auto& batch : impl->batches)
        {
            if (batch.second.empty())
            {
                continue;
            }
            const auto& mesh = *impl->gpuMeshes.at(batch.first);
            glBindVertexArray(mesh.vao);
            glBindBuffer(GL_ARRAY_BUFFER, impl->instances);
            for (GLuint i = 0; i < 4; ++i)
            {
                glEnableVertexAttribArray(10 + i);
                glVertexAttribPointer(
                    10 + i, 4, GL_FLOAT, GL_FALSE, sizeof(Impl::Instance),
                    reinterpret_cast<void*>(first * sizeof(Impl::Instance) + i * sizeof(Vec4)));
                glVertexAttribDivisor(10 + i, 1);
            }
            glDrawElementsInstanced(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr,
                                    static_cast<GLsizei>(batch.second.size()));
            ++impl->stats.drawCalls;
            impl->stats.instances += batch.second.size();
            impl->stats.triangles +=
                static_cast<std::size_t>(mesh.indexCount / 3) * batch.second.size();
            first += batch.second.size();
        }
        glBindVertexArray(0);
        glUseProgram(0);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_BUFFER, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_BUFFER, 0);
        for (auto& batch : impl->batches)
        {
            batch.second.clear();
        }
        impl->upload.clear();
    }
} // namespace Models
