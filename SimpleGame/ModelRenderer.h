#pragma once

#include "ModelAnimation.h"
#include "ModelRepository.h"

namespace Models
{
    struct Component
    {
        bool npc = false, autoLocomotion = true, resolved = false;
        bool civilianWalk = false, combatant = false, actionLoop = false;
        MaterialStyle materialStyle;
        bool manualHeading = false;
        std::string meshId;
        std::string actionClip;
        double actionTime = 0;
        Appearance appearance;
        AnimationPlayer animation;
        std::vector<Selection> selections;
        double observedTime = -1, lastX = 0, lastY = 0;
        double lastMotionTime = -1;
        float motionSpeed = 0, movementHoldSeconds = .08f;
        float heading = 0, targetHeading = 0, scale = 1, playbackRate = 1;
    };

    struct Placement
    {
        float x = 0, y = 0, depth = 0, scale = 1, zoom = 1;
    };

    struct RenderStats
    {
        unsigned drawCalls = 0, meshUploads = 0, poseEvaluations = 0, poseCacheHits = 0;
        unsigned persistentPoseHits = 0, paletteBuilds = 0;
        std::size_t poseCacheBytes = 0;
        std::size_t instances = 0, triangles = 0, uploadBytes = 0;
    };

    class ModelRenderer
    {
    public:

        ModelRenderer();
        ~ModelRenderer();
        bool Initialize();
        bool Ready() const;
        void Warmup(const std::vector<Appearance>& appearances);
        Repository& Assets();
        void Begin();
        bool Queue(Component& component, Placement placement, double worldX, double worldY,
                   double clock);
        void Flush(int width, int height, bool linearHdr);
        RenderStats Stats() const;
        bool enabled = true;

    private:

        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace Models
