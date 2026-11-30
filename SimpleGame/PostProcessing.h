#pragma once
#include <GL/glew.h>

// Linear HDR scene -> half-resolution filters -> tone mapped SDR output.
// HUD rendering begins after Composite(). No HDR monitor is required.
class PostProcessing
{
public:

    struct Settings
    {
        bool enabled = true, bloom = true, vignette = true, edgeBlur = true;
        float exposure = 1.15f;
        float bloomStrength = .40f;
        float bloomThreshold = 1.f;
        float vignetteStrength = .38f;
        float edgeBlurStrength = .65f;
    } settings;

    ~PostProcessing();
    bool Initialize(int width, int height);
    void Resize(int width, int height);
    bool BeginScene();
    void Composite();

    unsigned DrawCalls() const
    {
        return drawCalls;
    }

    bool IsReady() const
    {
        return ready;
    }

private:

    struct Target
    {
        GLuint fbo = 0, texture = 0, depth = 0;
    };

    Target scene, bloom[2], softened[2];
    GLuint filterProgram = 0, compositeProgram = 0, fullscreenVao = 0;
    GLint directionUniform = -1, extractUniform = -1, thresholdUniform = -1;
    GLint exposureUniform = -1, bloomUniform = -1, vignetteUniform = -1, edgeBlurUniform = -1;
    unsigned drawCalls = 0;
    bool ready = false;
    int width = 1, height = 1, halfWidth = 1, halfHeight = 1;
    static void Release(Target& target);
    static bool Allocate(Target& target, int width, int height, bool depth = false);
    void ReleaseTargets();
    void Filter(GLuint source, Target& destination, float dx, float dy, bool extract);
};
