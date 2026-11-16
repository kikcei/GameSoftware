#include "stdafx.h"
#include "ModelAnimation.h"
#include "BossAttackTiming.h"

namespace Models
{
    namespace
    {
        constexpr float Tau = 6.283185307f;
        const Vec3 Pitch = {{1, 0, 0}}, Yaw = {{0, 1, 0}}, Roll = {{0, 0, 1}};

        Vec3 Difference(const Vec3& a, const Vec3& b)
        {
            return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}};
        }

        float Dot(const Vec3& a, const Vec3& b)
        {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        }

        Vec3 Cross(const Vec3& a, const Vec3& b)
        {
            return {
                {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}};
        }

        Vec3 Unit(Vec3 value)
        {
            const float length = std::sqrt(Dot(value, value));
            if (length < .00001f)
            {
                throw std::runtime_error("Degenerate boss animation limb");
            }
            for (float& component : value)
            {
                component /= length;
            }
            return value;
        }

        Vec4 Product(const Vec4& a, const Vec4& b)
        {
            return NormalizeRotation({{a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
                                       a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                                       a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
                                       a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]}});
        }

        Vec4 Inverse(const Vec4& q)
        {
            return {{-q[0], -q[1], -q[2], q[3]}};
        }

        Vec4 Between(Vec3 from, Vec3 to)
        {
            from = Unit(from);
            to = Unit(to);
            const float dot = Dot(from, to);
            if (dot < -.9999f)
            {
                const Vec3 axis = Unit(Cross(from, std::abs(from[0]) < .8f ? Pitch : Yaw));
                return {{axis[0], axis[1], axis[2], 0}};
            }
            return NormalizeRotation(
                {{from[1] * to[2] - from[2] * to[1], from[2] * to[0] - from[0] * to[2],
                  from[0] * to[1] - from[1] * to[0], 1 + dot}});
        }

        float Smooth(float value)
        {
            value = (std::max)(0.f, (std::min)(1.f, value));
            return value * value * (3 - 2 * value);
        }

        struct Profile
        {
            bool quadruped = false, tree = false;
            float walkDuration = 1.4f, runDuration = .9f;
            float walkSpeed = 1.2f, runSpeed = 2.4f;
        };

        struct Leg
        {
            int hip, knee, ankle;
            Vec3 ankleBind;
            Vec3 poleNormal;
            Vec4 footRotation;
            float phase, upperLength, lowerLength;
        };

        // Bake curves once into the repository's ordinary clip cache. Runtime sampling,
        // blending, skinning and instancing use the same path as GLB-authored clips.
        class Baker
        {
        public:

            Baker(const Asset& asset, Profile profile) : asset(asset), profile(profile)
            {
                for (const auto& node : asset.nodes)
                {
                    if (node.bind.hasMatrix)
                    {
                        throw std::runtime_error("Boss animation requires a TRS skeleton");
                    }
                    locals.push_back(node.bind);
                }
                globals.resize(asset.nodes.size());
                rotations.resize(asset.nodes.size());
                Rebuild();
                const auto addLeg = [&](const std::string& hip, const std::string& knee,
                                        const std::string& ankle, float phase)
                {
                    const int h = NodeIndex(hip), k = NodeIndex(knee), a = NodeIndex(ankle);
                    if (asset.nodes[k].parent != h || asset.nodes[a].parent != k)
                    {
                        throw std::runtime_error("Unexpected boss leg hierarchy");
                    }
                    const auto hipPosition = Position(h), kneePosition = Position(k),
                               anklePosition = Position(a);
                    const auto upper = Difference(kneePosition, hipPosition);
                    const auto lower = Difference(anklePosition, kneePosition);
                    const auto normal = Unit(Cross(Difference(anklePosition, hipPosition), upper));
                    legs.push_back({h, k, a, anklePosition, normal, rotations[a], phase,
                                    std::sqrt(Dot(upper, upper)), std::sqrt(Dot(lower, lower))});
                };
                if (profile.quadruped)
                {
                    addLeg("upper_F.L", "lower_F.L", "pastern_F.L", 0);
                    addLeg("upper_F.R", "lower_F.R", "pastern_F.R", .5f);
                    addLeg("upper_H.L", "lower_H.L", "pastern_H.L", .5f);
                    addLeg("upper_H.R", "lower_H.R", "pastern_H.R", 0);
                }
                else
                {
                    addLeg("thigh.L", "shin.L", "foot.L", 0);
                    addLeg("thigh.R", "shin.R", "foot.R", .5f);
                }
            }

            Clip Bake(const std::string& name)
            {
                const bool walking = name == "Walk", running = name == "Run";
                const bool moving = walking || running, attacking = name == "Attack";
                Clip clip;
                clip.name = name;
                clip.loop = !attacking;
                clip.duration = attacking ? BossAttackTiming::Windup + BossAttackTiming::Recovery
                                : running ? profile.runDuration
                                : walking ? profile.walkDuration
                                          : 3.f;
                clip.recommendedSpeed = running   ? profile.runSpeed
                                        : walking ? profile.walkSpeed
                                                  : 0;
                // A frame at the exact strike time keeps the pose aligned with projectile release.
                const int frames = static_cast<int>(std::round(clip.duration * 30));
                for (std::size_t i = 0; i < asset.nodes.size(); ++i)
                {
                    if (asset.nodes[i].name == "pelvis")
                    {
                        Channel translation;
                        translation.node = static_cast<int>(i);
                        clip.channels.push_back(std::move(translation));
                    }
                    Channel rotation;
                    rotation.node = static_cast<int>(i);
                    rotation.path = ChannelPath::Rotation;
                    clip.channels.push_back(std::move(rotation));
                }
                std::vector<Vec3> targets(legs.size());
                for (int frame = 0; frame <= frames; ++frame)
                {
                    const float time = clip.duration * frame / frames;
                    const float phase = frame == frames ? 0.f : static_cast<float>(frame) / frames;
                    Reset();
                    AnimateBody(phase, moving, attacking, time);
                    Rebuild();
                    float settle = 0;
                    for (std::size_t i = 0; i < legs.size(); ++i)
                    {
                        const auto& leg = legs[i];
                        Vec3 target = leg.ankleBind;
                        if (moving)
                        {
                            // Four-beat walking changes to diagonal pairs when the boar runs.
                            const float offset = profile.quadruped && !running && i >= 2 ? .25f : 0;
                            const float cycle = std::fmod(phase + leg.phase + offset, 1.f);
                            const float stance = running ? .55f : .65f;
                            const float stride = clip.recommendedSpeed * clip.duration * stance;
                            if (cycle < stance)
                            {
                                target[2] += stride * (.5f - cycle / stance);
                            }
                            else
                            {
                                const float swing = (cycle - stance) / (1 - stance);
                                // Match ground-contact velocity at lift-off and landing.
                                const float tangent = -(1 - stance) / stance;
                                const float travel =
                                    Smooth(swing) + tangent * swing * (1 - swing) * (1 - 2 * swing);
                                target[2] += stride * (travel - .5f);
                                const float lift = std::sin(3.141592654f * swing);
                                target[1] += (running ? .23f : .14f) * lift * lift;
                            }
                        }
                        targets[i] = target;
                        const auto hip = Position(leg.hip);
                        const float dx = hip[0] - target[0], dz = hip[2] - target[2];
                        const float reach = leg.upperLength + leg.lowerLength - .01f;
                        const float height =
                            std::sqrt((std::max)(0.f, reach * reach - dx * dx - dz * dz));
                        settle = (std::max)(settle, hip[1] - target[1] - height);
                    }
                    // Lower the body instead of stretching a leg or lifting a planted foot.
                    locals[NodeIndex("pelvis")].position[1] -= settle;
                    Rebuild();
                    for (std::size_t i = 0; i < legs.size(); ++i)
                    {
                        PlantFoot(legs[i], targets[i]);
                    }
                    for (auto& channel : clip.channels)
                    {
                        channel.times.push_back(time);
                        const auto& local = locals[channel.node];
                        Vec4 value = local.rotation;
                        if (channel.path == ChannelPath::Translation)
                        {
                            value = {{local.position[0], local.position[1], local.position[2], 0}};
                        }
                        channel.values.push_back(value);
                    }
                }
                return clip;
            }

        private:

            const Asset& asset;
            Profile profile;
            std::vector<Leg> legs;
            std::vector<Transform> locals;
            std::vector<Matrix> globals;
            std::vector<Vec4> rotations;

            int NodeIndex(const std::string& name) const
            {
                return asset.nodeNames.at(name);
            }

            Vec3 Position(int node) const
            {
                return {{globals[node].v[12], globals[node].v[13], globals[node].v[14]}};
            }

            void Reset()
            {
                for (std::size_t i = 0; i < locals.size(); ++i)
                {
                    locals[i] = asset.nodes[i].bind;
                }
                Rebuild();
            }

            void Rebuild()
            {
                for (const int node : asset.hierarchyOrder)
                {
                    const int parent = asset.nodes[node].parent;
                    const auto local = locals[node].Local();
                    globals[node] = parent >= 0 ? globals[parent] * local : local;
                    rotations[node] = parent >= 0
                                          ? Product(rotations[parent], locals[node].rotation)
                                          : locals[node].rotation;
                }
            }

            void RotateWorld(int node, const Vec4& delta)
            {
                const int parent = asset.nodes[node].parent;
                const Vec4 parentRotation = parent >= 0 ? rotations[parent] : Vec4{{0, 0, 0, 1}};
                locals[node].rotation =
                    Product(Product(Product(Inverse(parentRotation), delta), parentRotation),
                            locals[node].rotation);
                Rebuild();
            }

            void Rotate(const std::string& name, const Vec3& axis, float angle)
            {
                const float sine = std::sin(angle * .5f);
                RotateWorld(NodeIndex(name), {{axis[0] * sine, axis[1] * sine, axis[2] * sine,
                                               std::cos(angle * .5f)}});
            }

            void PlantFoot(const Leg& leg, const Vec3& target)
            {
                const Vec3 hip = Position(leg.hip);
                const float a = leg.upperLength, b = leg.lowerLength;
                const Vec3 offset = Difference(target, hip);
                const float distance =
                    (std::max)(std::abs(a - b) + .001f,
                               (std::min)(a + b - .001f, std::sqrt(Dot(offset, offset))));
                const Vec3 direction = Unit(offset);
                const float projection = (a * a - b * b + distance * distance) / (2 * distance);
                const float bend = std::sqrt((std::max)(0.f, a * a - projection * projection));
                // Preserve each rig's own knee bend plane, including the boar's hind legs.
                const Vec3 pole = Unit(Cross(leg.poleNormal, direction));
                Vec3 knee;
                for (int axis = 0; axis < 3; ++axis)
                {
                    knee[axis] = hip[axis] + direction[axis] * projection + pole[axis] * bend;
                }
                RotateWorld(leg.hip,
                            Between(Difference(Position(leg.knee), hip), Difference(knee, hip)));
                RotateWorld(leg.knee, Between(Difference(Position(leg.ankle), Position(leg.knee)),
                                              Difference(target, Position(leg.knee))));
                RotateWorld(leg.ankle, Product(leg.footRotation, Inverse(rotations[leg.ankle])));
            }

            void AnimateBody(float phase, bool moving, bool attacking, float time)
            {
                const float wave = std::sin(Tau * phase);
                const float step = moving ? wave : 0;
                float windup = 0, strike = 0;
                if (attacking)
                {
                    const float swing = Smooth((time / BossAttackTiming::Windup - .83f) / .17f);
                    windup = Smooth(time / (BossAttackTiming::Windup * .72f)) * (1 - swing);
                    strike = swing * (1 - Smooth((time - BossAttackTiming::Windup) /
                                                 BossAttackTiming::Recovery));
                }
                auto& pelvis = locals[NodeIndex("pelvis")].position;
                pelvis[1] -= moving ? .025f + .025f * std::cos(Tau * phase * 2)
                                    : .008f * (1 - std::cos(Tau * phase));
                pelvis[1] -= .10f * windup + .035f * strike;
                pelvis[0] += profile.quadruped ? .012f * step : .035f * step;
                Rebuild();
                Rotate("spine", Pitch,
                       (moving ? .035f : .008f) * wave - .10f * windup + .18f * strike);
                Rotate("chest", Yaw, .025f * step);
                if (profile.quadruped)
                {
                    Rotate("neck", Pitch, .025f * wave + .28f * windup - .30f * strike);
                    Rotate("head", Pitch, .018f * wave + .12f * windup - .16f * strike);
                    Rotate("jaw", Pitch, -.035f - .38f * strike);
                    Rotate("tail", Yaw, .09f * wave);
                    Rotate("tail_tip", Yaw, .06f * std::sin(Tau * phase + .5f));
                    Rotate("ear.L", Roll, .035f * wave);
                    Rotate("ear.R", Roll, -.035f * wave);
                }
                else
                {
                    const float sway = profile.tree ? .045f : .018f;
                    Rotate("chest", Roll, sway * wave);
                    Rotate("head", Pitch, -.04f * windup + .07f * strike);
                    for (const auto& side : {std::string("L"), std::string("R")})
                    {
                        const float sign = side == "L" ? 1.f : -1.f;
                        Rotate("upper_arm." + side, Pitch,
                               -.10f + sign * .18f * step - (profile.tree ? .8f : 1.8f) * windup -
                                   .9f * strike);
                        Rotate("upper_arm." + side, Roll,
                               sign * (profile.tree ? .18f * windup : .04f * windup));
                        Rotate("forearm." + side, Pitch, -.08f * windup - .25f * strike);
                        Rotate("hand." + side, Pitch, .10f * windup - .13f * strike);
                    }
                    if (profile.tree)
                    {
                        Rotate("crown.L", Roll, .055f * wave + .12f * strike);
                        Rotate("crown.R", Roll, -.055f * wave - .12f * strike);
                    }
                }
            }
        };
    } // namespace

    void AddBossAnimations(Asset& asset, const std::string& rig)
    {
        Profile profile;
        if (rig == "RIG_BOSS_AshTuskBoar")
        {
            profile.quadruped = true;
            profile.walkDuration = 1.1f;
            profile.runDuration = .7f;
            profile.walkSpeed = 1.5f;
            profile.runSpeed = 3.f;
        }
        else if (rig == "RIG_BOSS_RunestoneSentinel")
        {
            profile.walkDuration = 1.5f;
            profile.runDuration = 1.f;
        }
        else if (rig == "RIG_BOSS_RootboundWarden")
        {
            profile.tree = true;
            profile.walkDuration = 1.8f;
            profile.runDuration = 1.1f;
        }
        else
        {
            return;
        }
        if (asset.clipNames.count("Idle") && asset.clipNames.count("Walk") &&
            asset.clipNames.count("Run") && asset.clipNames.count("Attack"))
        {
            return;
        }
        Baker baker(asset, profile);
        std::vector<Clip> generated;
        for (const char* name : {"Idle", "Walk", "Run", "Attack"})
        {
            if (asset.clipNames.count(name))
            {
                continue;
            }
            generated.push_back(baker.Bake(name));
        }
        for (auto& clip : generated)
        {
            asset.clipNames.emplace(clip.name, static_cast<int>(asset.clips.size()));
            asset.clips.push_back(std::move(clip));
        }
    }
} // namespace Models
