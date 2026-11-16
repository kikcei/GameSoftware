#include "stdafx.h"
#include "ModelAnimation.h"

namespace Models
{
    void AnimationPlayer::Play(const std::string& clip, bool loop, float seconds, double startTime)
    {
        if (!std::isfinite(seconds) || seconds < 0 || !std::isfinite(startTime) || startTime < 0)
        {
            throw std::invalid_argument("Invalid animation transition/time");
        }
        if (current.clip == clip && current.loop == loop)
        {
            return;
        }
        current.previousClip = current.clip;
        current.previousTime = current.time;
        current.previousLoop = current.loop;
        current.clip = clip;
        current.time = startTime;
        current.loop = loop;
        fade = (std::max)(0.f, seconds);
        elapsed = 0;
    }

    void AnimationPlayer::Advance(double seconds, float speed)
    {
        if (!std::isfinite(seconds) || seconds < 0 || !std::isfinite(speed) || speed < 0)
        {
            return;
        }
        current.time += seconds * speed;
        current.previousTime += seconds * speed;
        elapsed += static_cast<float>(seconds);
        if (elapsed >= fade)
        {
            current.previousClip.clear();
        }
    }

    void AnimationPlayer::Seek(double seconds)
    {
        if (std::isfinite(seconds) && seconds >= 0)
        {
            current.time = seconds;
        }
    }

    AnimationSample AnimationPlayer::Sample() const
    {
        auto result = current;
        result.blend = fade > 0 ? (std::min)(1.f, elapsed / fade) : 1.f;
        result.keepRootRotation = keepRootRotation;
        result.keepBakedJumpHeight = keepBakedJumpHeight;
        return result;
    }

    namespace
    {
        Vec4 Value(const Channel& channel, float time)
        {
            const bool cubic = channel.interpolation == Interpolation::CubicSpline;
            const auto offset = [cubic](std::size_t key)
            {
                return cubic ? key * 3 + 1 : key;
            };
            if (time <= channel.times.front())
            {
                return channel.values[offset(0)];
            }
            if (time >= channel.times.back())
            {
                return channel.values[offset(channel.times.size() - 1)];
            }
            const std::size_t next = static_cast<std::size_t>(
                std::upper_bound(channel.times.begin(), channel.times.end(), time) -
                channel.times.begin());
            const std::size_t previous = next - 1;
            const Vec4 a = channel.values[offset(previous)], b = channel.values[offset(next)];
            if (channel.interpolation == Interpolation::Step)
            {
                return a;
            }
            const float span = channel.times[next] - channel.times[previous];
            const float t = (time - channel.times[previous]) / span;
            if (!cubic && channel.path == ChannelPath::Rotation)
            {
                return Slerp(a, b, t);
            }
            Vec4 result;
            for (int i = 0; i < 4; ++i)
            {
                if (cubic)
                {
                    const float t2 = t * t, t3 = t2 * t;
                    result[i] = (2 * t3 - 3 * t2 + 1) * a[i] +
                                (t3 - 2 * t2 + t) * span * channel.values[previous * 3 + 2][i] +
                                (-2 * t3 + 3 * t2) * b[i] +
                                (t3 - t2) * span * channel.values[next * 3][i];
                }
                else
                {
                    result[i] = a[i] * (1 - t) + b[i] * t;
                }
            }
            return channel.path == ChannelPath::Rotation ? NormalizeRotation(result) : result;
        }

        std::vector<Transform> LocalPose(const Asset& asset, const std::string& clip,
                                         double seconds, bool loop)
        {
            std::vector<Transform> locals;
            locals.reserve(asset.nodes.size());
            for (const auto& node : asset.nodes)
            {
                locals.push_back(node.bind);
            }
            const auto found = asset.clipNames.find(clip);
            if (found == asset.clipNames.end())
            {
                return locals;
            }
            const auto& animation = asset.clips[found->second];
            float time = 0;
            if (animation.duration > 0)
            {
                time = static_cast<float>(
                    loop ? std::fmod((std::max)(0.0, seconds), animation.duration)
                         : (std::min)(static_cast<double>(animation.duration),
                                      (std::max)(0.0, seconds)));
            }
            for (const auto& channel : animation.channels)
            {
                const auto value = Value(channel, time);
                auto& transform = locals[channel.node];
                if (channel.path == ChannelPath::Rotation)
                {
                    transform.rotation = value;
                }
                else
                {
                    auto& xyz = channel.path == ChannelPath::Translation ? transform.position
                                                                         : transform.scale;
                    std::copy_n(value.begin(), 3, xyz.begin());
                }
            }
            return locals;
        }
    } // namespace

    Pose Evaluate(const Asset& asset, const AnimationSample& sample)
    {
        auto locals = LocalPose(asset, sample.clip, sample.time, sample.loop);
        if (!sample.previousClip.empty() && sample.blend < 1)
        {
            const auto previous =
                LocalPose(asset, sample.previousClip, sample.previousTime, sample.previousLoop);
            for (std::size_t i = 0; i < locals.size(); ++i)
            {
                if (locals[i].hasMatrix)
                {
                    continue;
                }
                locals[i].rotation = Slerp(previous[i].rotation, locals[i].rotation, sample.blend);
                for (int c = 0; c < 3; ++c)
                {
                    locals[i].position[c] = previous[i].position[c] * (1 - sample.blend) +
                                            locals[i].position[c] * sample.blend;
                    locals[i].scale[c] = previous[i].scale[c] * (1 - sample.blend) +
                                         locals[i].scale[c] * sample.blend;
                }
            }
        }
        const auto root = asset.nodeNames.find("root");
        if (!sample.keepRootRotation && root != asset.nodeNames.end())
        {
            locals[root->second].rotation = asset.nodes[root->second].bind.rotation;
        }
        Pose pose;
        pose.globals.resize(asset.nodes.size());
        for (const int index : asset.hierarchyOrder)
        {
            const int parent = asset.nodes[index].parent;
            const auto local = locals[index].Local();
            pose.globals[index] = parent >= 0 ? pose.globals[parent] * local : local;
        }
        const auto pelvis = asset.nodeNames.find("pelvis");
        if (pelvis != asset.nodeNames.end())
        {
            pose.bakedJumpHeight =
                pose.globals[pelvis->second].v[13] - asset.bindGlobals[pelvis->second].v[13];
            if (!sample.keepBakedJumpHeight)
            {
                for (std::size_t i = 0; i < asset.nodes.size(); ++i)
                {
                    int ancestor = static_cast<int>(i);
                    while (ancestor >= 0 && ancestor != pelvis->second)
                    {
                        ancestor = asset.nodes[ancestor].parent;
                    }
                    if (ancestor == pelvis->second)
                    {
                        pose.globals[i].v[13] -= pose.bakedJumpHeight;
                    }
                }
            }
        }
        return pose;
    }

    std::vector<int> BindSharedRig(const Asset& part, const Asset& source)
    {
        std::vector<int> binding(part.nodes.size(), -1);
        for (const auto& skin : part.skins)
        {
            for (const int joint : skin.joints)
            {
                const auto found = source.nodeNames.find(part.nodes[joint].name);
                if (found == source.nodeNames.end() ||
                    !Near(part.bindGlobals[joint], source.bindGlobals[found->second]))
                {
                    throw std::runtime_error(
                        "Part joint names/bind transforms do not match the shared rig");
                }
                binding[joint] = found->second;
            }
        }
        return binding;
    }

    std::vector<Matrix> Palette(const Asset& part, const Pose& sourcePose,
                                const std::vector<int>& sharedBinding)
    {
        std::vector<Matrix> result;
        result.reserve(part.matrixCount);
        // Keep only rigid mesh transforms and skin matrices, not every library node.
        for (const int node : part.rigidNodes)
        {
            result.push_back(sharedBinding.empty() ? sourcePose.globals[node]
                                                   : part.bindGlobals[node]);
        }
        for (const auto& skin : part.skins)
        {
            for (std::size_t i = 0; i < skin.joints.size(); ++i)
            {
                const int joint = skin.joints[i];
                const int source = sharedBinding.empty() ? joint : sharedBinding[joint];
                // Full asset-space matrices: global(mesh) * inverse(global(mesh)) cancels.
                // Do not multiply the mesh node a second time in the vertex shader.
                result.push_back(sourcePose.globals.at(source) * skin.inverseBind[i]);
            }
        }
        return result;
    }
} // namespace Models
