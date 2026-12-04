#pragma once
#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>
#include <GL/glew.h>
#include "PostProcessing.h"
#include "Actor.h"
#include "FontAtlas.h"
#include "ModelRenderer.h"

struct Point
{
    float x, y;
};

// RGB is authored display color; emission is additional linear light intensity.
struct Color
{
    float r, g, b, a, emission;

    Color(float R, float G, float B, float A = 1, float Emission = 0)
        : r(R), g(G), b(B), a(A), emission(Emission)
    {
    }
};

// Cached unit meshes with ordered instance batches. Coordinates are screen pixels.
class Renderer
{
public:

    Renderer(int width, int height);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool IsInitialized() const
    {
        return program != 0 && vao != 0 && meshBuffer != 0 && instanceBuffer != 0 && fontReady;
    }

    struct FrameStats
    {
        unsigned worldDrawCalls = 0;
        unsigned uiDrawCalls = 0;
        unsigned postDrawCalls = 0;
        unsigned flushes = 0;
        unsigned legacyEstimatedCalls = 0;
        unsigned textBarriers = 0;
        unsigned bufferGrowths = 0;
        std::size_t triangles = 0, quads = 0, ellipses = 0;
        std::size_t uploadBytes = 0, maxBatch = 0;
        std::size_t actors = 0;
        double syncMs = 0, prepareMs = 0, worldMs = 0, postMs = 0, uiMs = 0;
        double gameplayMs = 0, societyMs = 0, monitorMs = 0;
        double modelSubmitMs = 0, primitiveSubmitMs = 0, fontRasterMs = 0, fontUploadMs = 0;
        std::size_t fontUploadCalls = 0;
        std::uint64_t sceneCreates = 0, sceneRemoves = 0;
        std::size_t visibleActors = 0;
        int width = 0, height = 0;
        bool hdr = false, bloom = false, edgeBlur = false;
        std::size_t instances = 0;
        std::size_t bitmapCharacters = 0;
        Models::RenderStats models;

        unsigned DrawCalls() const
        {
            return worldDrawCalls + uiDrawCalls + postDrawCalls;
        }
    };

    FrameStats Stats() const
    {
        FrameStats result = frameStats;
        result.models = models.Stats();
        result.worldDrawCalls += result.models.drawCalls;
        result.uploadBytes += result.models.uploadBytes;
        result.uploadBytes += font.UploadedBytes() - fontBytesAtFrameStart;
        result.fontRasterMs = font.RasterMilliseconds() - fontRasterAtFrameStart;
        result.fontUploadMs = font.UploadMilliseconds() - fontUploadAtFrameStart;
        result.fontUploadCalls = font.UploadCalls() - fontCallsAtFrameStart;
        result.postDrawCalls = post.DrawCalls();
        result.legacyEstimatedCalls += result.postDrawCalls;
        result.legacyEstimatedCalls += static_cast<unsigned>(result.models.instances);
        result.width = width;
        result.height = height;
        result.hdr = post.IsReady() && post.settings.enabled;
        result.bloom = result.hdr && post.settings.bloom;
        result.edgeBlur = result.hdr && post.settings.edgeBlur;
        return result;
    }

    void SetSceneProfile(std::size_t actors, double syncMs, double prepareMs, double worldMs,
                         double postMs, double uiMs)
    {
        frameStats.actors = actors;
        frameStats.syncMs = syncMs;
        frameStats.prepareMs = prepareMs;
        frameStats.worldMs = worldMs;
        frameStats.postMs = postMs;
        frameStats.uiMs = uiMs;
    }

    ActorTransform canvasTransform;

    void SetUpdateProfile(double gameplayMs, double societyMs, double monitorMs)
    {
        frameStats.gameplayMs = gameplayMs;
        frameStats.societyMs = societyMs;
        frameStats.monitorMs = monitorMs;
    }

    void SetSceneCounts(std::uint64_t created, std::uint64_t removed, std::size_t visible)
    {
        frameStats.sceneCreates = created;
        frameStats.sceneRemoves = removed;
        frameStats.visibleActors = visible;
    }

    void Resize(int width, int height);
    void Begin();
    void Flush();
    void FinishScene();
    void FlushWorldModels();
    void WorldOverlay(std::function<void(Renderer&)> draw);

    Models::ModelRenderer& ModelSystem()
    {
        return models;
    }

    PostProcessing& Effects()
    {
        return post;
    }

    void Triangle(Point a, Point b, Point c, Color color);
    void Quad(Point a, Point b, Point c, Point d, Color color);
    void Rect(float x, float y, float w, float h, Color color);
    void Ellipse(float x, float y, float rx, float ry, Color color);
    void Line(Point a, Point b, float thickness, Color color);
    void Text(float x, float y, const char* text, Color color);
    std::string FitText(const std::string& text, float available);
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);

private:

    enum class Mesh
    {
        Triangle,
        Quad,
        Ellipse,
        Text,
        Count
    };

    struct Instance
    {
        Point a, b, c, d;
        Color color;
        float shape;
        std::array<float, 4> uv;
    };

    void CreateMeshCache();
    void Queue(Mesh mesh, Point a, Point b, Point c, Point d, Color color);
    void BindInstanceAttributes(std::size_t first);

    std::vector<Instance> instances;
    Mesh previousMesh = Mesh::Count;
    std::size_t instanceCapacity = 0;
    GLuint program = 0, vao = 0, meshBuffer = 0, instanceBuffer = 0;
    GLint viewportUniform = -1;
    GLint linearUniform = -1;
    GLint fontUniform = -1;
    FontAtlas font;
    bool fontReady = false;
    std::size_t fontBytesAtFrameStart = 0;
    std::size_t fontCallsAtFrameStart = 0;
    double fontRasterAtFrameStart = 0, fontUploadAtFrameStart = 0;
    FrameStats frameStats;
    bool worldPass = true;
    bool hdrScene = false;
    PostProcessing post;
    Models::ModelRenderer models;
    bool modelsFlushed = false;
    std::vector<std::function<void(Renderer&)>> worldOverlays;
    int width = 1, height = 1;
};
