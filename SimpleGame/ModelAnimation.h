#pragma once

#include "ModelAsset.h"

namespace Models
{
    struct AnimationSample
    {
        std::string clip = "Idle", previousClip;
        double time = 0, previousTime = 0;
        float blend = 1;
        bool loop = true, previousLoop = true;
        bool keepRootRotation = true, keepBakedJumpHeight = true;
    };

    class AnimationPlayer
    {
    public:

        void Play(const std::string& clip, bool loop, float fadeSeconds = .18f,
                  double startTime = 0);
        void Advance(double seconds, float playbackSpeed = 1);
        void Seek(double seconds);
        AnimationSample Sample() const;

        const std::string& CurrentClip() const
        {
            return current.clip;
        }

        bool keepRootRotation = true, keepBakedJumpHeight = true;

    private:

        AnimationSample current;
        float fade = 0, elapsed = 0;
    };

    struct Pose
    {
        std::vector<Matrix> globals;
        float bakedJumpHeight = 0;
    };

    Pose Evaluate(const Asset& asset, const AnimationSample& sample);
    // Supply missing clips for the three expansion bosses using their own bind skeletons.
    void AddBossAnimations(Asset& asset, const std::string& rig);
    // A part can reference the shared NPC rig only when names and bind globals agree.
    std::vector<int> BindSharedRig(const Asset& part, const Asset& animationSource);
    std::vector<Matrix> Palette(const Asset& part, const Pose& sourcePose,
                                const std::vector<int>& sharedBinding);
} // namespace Models
