#include "stdafx.h"
#include "PostProcessing.h"
#include "ShaderLoader.h"
#include <iostream>

void PostProcessing::Release(Target& t)
{
    if (t.fbo)
    {
        glDeleteFramebuffers(1, &t.fbo);
    }

    if (t.texture)
    {
        glDeleteTextures(1, &t.texture);
    }
    if (t.depth)
    {
        glDeleteRenderbuffers(1, &t.depth);
    }

    t = Target();
}

void PostProcessing::ReleaseTargets()
{
    Release(scene);

    for (auto& t : bloom)
    {
        Release(t);
    }

    for (auto& t : softened)
    {
        Release(t);
    }

    ready = false;
}

PostProcessing::~PostProcessing()
{
    ReleaseTargets();

    if (filterProgram)
    {
        glDeleteProgram(filterProgram);
    }

    if (compositeProgram)
    {
        glDeleteProgram(compositeProgram);
    }

    if (fullscreenVao)
    {
        glDeleteVertexArrays(1, &fullscreenVao);
    }
}

bool PostProcessing::Allocate(Target& t, int w, int h, bool depth)
{
    glGenTextures(1, &t.texture);
    glBindTexture(GL_TEXTURE_2D, t.texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.texture, 0);
    if (depth)
    {
        glGenRenderbuffers(1, &t.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, t.depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
    }

    return t.fbo && t.texture &&
           glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

bool PostProcessing::Initialize(int w, int h)
{
    filterProgram = ShaderLoader::LoadProgram(L"Fullscreen.vs", L"BloomFilter.fs");
    compositeProgram = ShaderLoader::LoadProgram(L"Fullscreen.vs", L"Composite.fs");
    if (filterProgram)
    {
        directionUniform = glGetUniformLocation(filterProgram, "direction");
        extractUniform = glGetUniformLocation(filterProgram, "extractBright");
        thresholdUniform = glGetUniformLocation(filterProgram, "threshold");
        glUseProgram(filterProgram);
        glUniform1i(glGetUniformLocation(filterProgram, "sourceImage"), 0);
    }
    if (compositeProgram)
    {
        exposureUniform = glGetUniformLocation(compositeProgram, "exposure");
        bloomUniform = glGetUniformLocation(compositeProgram, "bloomStrength");
        vignetteUniform = glGetUniformLocation(compositeProgram, "vignetteStrength");
        edgeBlurUniform = glGetUniformLocation(compositeProgram, "edgeBlurStrength");
        glUseProgram(compositeProgram);
        const char* samplers[] = {"sceneImage", "bloomImage", "softImage"};
        for (int i = 0; i < 3; ++i)
        {
            glUniform1i(glGetUniformLocation(compositeProgram, samplers[i]), i);
        }
    }
    glUseProgram(0);
    glGenVertexArrays(1, &fullscreenVao);
    Resize(w, h);

    return ready;
}

void PostProcessing::Resize(int w, int h)
{
    w = w > 0 ? w : 1;
    h = h > 0 ? h : 1;

    if (ready && width == w && height == h)
    {
        return;
    }

    ReleaseTargets();
    width = w;
    height = h;
    halfWidth = (w + 1) / 2;
    halfHeight = (h + 1) / 2;

    if (!filterProgram || !compositeProgram || !fullscreenVao)
    {
        return;
    }

    GLint maxSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    bool ok = w <= maxSize && h <= maxSize;

    if (ok)
    {
        ok = Allocate(scene, w, h, true);
    }

    for (auto& t : bloom)
    {
        if (ok)
        {
            ok = Allocate(t, halfWidth, halfHeight);
        }
    }

    for (auto& t : softened)
    {
        if (ok)
        {
            ok = Allocate(t, halfWidth, halfHeight);
        }
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (!ok)
    {
        ReleaseTargets();
        std::cerr << "HDR target allocation failed; using direct rendering.\n";
    }
    else
    {
        ready = true;
    }
}

bool PostProcessing::BeginScene()
{
    drawCalls = 0;
    const bool use = ready && settings.enabled;
    glBindFramebuffer(GL_FRAMEBUFFER, use ? scene.fbo : 0);
    glViewport(0, 0, width, height);
    glDisable(GL_FRAMEBUFFER_SRGB);

    return use;
}

void PostProcessing::Filter(GLuint source, Target& destination, float dx, float dy, bool extract)
{
    glBindFramebuffer(GL_FRAMEBUFFER, destination.fbo);
    glViewport(0, 0, halfWidth, halfHeight);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, source);
    glUniform2f(directionUniform, dx, dy);
    glUniform1i(extractUniform, extract ? 1 : 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++drawCalls;
}

void PostProcessing::Composite()
{
    if (!ready)
    {
        return;
    }

    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(fullscreenVao);
    glUseProgram(filterProgram);
    glUniform1f(thresholdUniform, settings.bloomThreshold);

    if (settings.bloom)
    {
        // Extract first, then blur symmetrically at a single resolution.
        // Increasing radii spread small lamp/window highlights without geometry halos.
        Filter(scene.texture, bloom[0], 0, 0, true);

        for (int pass = 0; pass < 3; ++pass)
        {
            float radius = static_cast<float>(1 << pass);
            Filter(bloom[0].texture, bloom[1], radius / halfWidth, 0, false);
            Filter(bloom[1].texture, bloom[0], 0, radius / halfHeight, false);
        }
    }

    if (settings.edgeBlur)
    {
        Filter(scene.texture, softened[0], 2.f / width, 0, false);
        Filter(softened[0].texture, softened[1], 0, 2.f / halfHeight, false);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glUseProgram(compositeProgram);
    GLuint textures[] = {scene.texture, settings.bloom ? bloom[0].texture : scene.texture,
                         settings.edgeBlur ? softened[1].texture : scene.texture};

    for (int i = 0; i < 3; ++i)
    {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, textures[i]);
    }

    glUniform1f(exposureUniform, settings.exposure);
    glUniform1f(bloomUniform, settings.bloom ? settings.bloomStrength : 0);
    glUniform1f(vignetteUniform, settings.vignette ? settings.vignetteStrength : 0);
    glUniform1f(edgeBlurUniform, settings.edgeBlur ? settings.edgeBlurStrength : 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++drawCalls;

    for (int i = 0; i < 3; ++i)
    {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
    glUseProgram(0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
