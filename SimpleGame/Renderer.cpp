#include "stdafx.h"
#include "Renderer.h"
#include "ShaderLoader.h"
#include "PrimitiveMeshCache.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>

Renderer::Renderer(int w, int h)
{
    Resize(w, h);
    program = ShaderLoader::LoadProgram(L"Primitive.vs", L"Primitive.fs");

    if (!program)
    {
        return;
    }

    viewportUniform = glGetUniformLocation(program, "viewport");
    linearUniform = glGetUniformLocation(program, "linearScene");
    fontUniform = glGetUniformLocation(program, "fontAtlas");
    fontReady = font.Initialize();
    if (!fontReady)
    {
        std::cerr
            << "한글 글꼴 초기화 실패: Windows 맑은 고딕 글꼴과 그래픽 환경을 확인해 주세요.\n";
        return;
    }
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &meshBuffer);
    glGenBuffers(1, &instanceBuffer);
    CreateMeshCache();
    instances.reserve(16384);
    auto glString = [](GLenum name)
    {
        const auto* value = glGetString(name);
        return value ? reinterpret_cast<const char*>(value) : "unknown";
    };
    RenderDiagnostics::Get().Event(std::string("GL vendor=") + glString(GL_VENDOR) + " renderer=" +
                                   glString(GL_RENDERER) + " version=" + glString(GL_VERSION));
#ifdef _DEBUG
    RenderDiagnostics::Get().Event("build=Debug");
#else
    RenderDiagnostics::Get().Event("build=Release");
#endif
    RenderDiagnostics::Get().Event("instance_stride=" + std::to_string(sizeof(Instance)) +
                                   " process_bits=" + std::to_string(sizeof(void*) * 8));

    if (!post.Initialize(width, height))
    {
        std::cerr << "후처리를 사용할 수 없어 기본 렌더링으로 표시합니다.\n";
    }
    if (!models.Initialize())
    {
        std::cerr << "모델 리소스를 사용할 수 없어 기존 도형으로 표시합니다. Logs의 model 관련 "
                     "기록을 확인하세요.\n";
    }
}

void Renderer::CreateMeshCache()
{
    // All shapes share one retained quad. Triangles degenerate one triangle;
    // ellipses use a fragment mask, so a shape change no longer splits a batch.
    const auto meshVertices = LoadPrimitiveMesh();
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, meshBuffer);
    glBufferData(GL_ARRAY_BUFFER, meshVertices.size() * sizeof(float), meshVertices.data(),
                 GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Point), nullptr);
    glVertexAttribDivisor(0, 0);
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer);
    BindInstanceAttributes(0);
    glBindVertexArray(0);
}

void Renderer::BindInstanceAttributes(std::size_t first)
{
    const std::size_t base = first * sizeof(Instance);
    const std::size_t offsets[] = {offsetof(Instance, a),
                                   offsetof(Instance, b),
                                   offsetof(Instance, c),
                                   offsetof(Instance, d),
                                   offsetof(Instance, color) + offsetof(Color, r),
                                   offsetof(Instance, color) + offsetof(Color, emission),
                                   offsetof(Instance, shape),
                                   offsetof(Instance, uv)};
    const GLint sizes[] = {2, 2, 2, 2, 4, 1, 1, 4};

    for (GLuint i = 0; i < 8; ++i)
    {
        glEnableVertexAttribArray(i + 1);
        glVertexAttribPointer(i + 1, sizes[i], GL_FLOAT, GL_FALSE, sizeof(Instance),
                              reinterpret_cast<void*>(base + offsets[i]));
        glVertexAttribDivisor(i + 1, 1);
    }
}

void Renderer::Queue(Mesh mesh, Point a, Point b, Point c, Point d, Color color)
{
    // Preserve submission order, including alpha blending. Track the old batch
    // split rule for a same-frame estimate, not as a measured old-renderer benchmark.
    if (mesh != Mesh::Text && previousMesh != mesh)
    {
        ++frameStats.legacyEstimatedCalls;
    }
    if (mesh != Mesh::Text)
    {
        previousMesh = mesh;
    }
    if (mesh == Mesh::Triangle)
    {
        ++frameStats.triangles;
    }
    else if (mesh == Mesh::Ellipse)
    {
        ++frameStats.ellipses;
    }
    else if (mesh == Mesh::Quad)
    {
        ++frameStats.quads;
    }
    auto transform = [this](Point p)
    {
        return Point{static_cast<float>(canvasTransform.x + p.x * canvasTransform.scale),
                     static_cast<float>(canvasTransform.y + p.y * canvasTransform.scale)};
    };
    instances.push_back({transform(a),
                         transform(b),
                         transform(c),
                         transform(d),
                         color,
                         mesh == Mesh::Text ? 2.f : (mesh == Mesh::Ellipse ? 1.f : 0.f),
                         {0, 0, 1, 1}});
}

Renderer::~Renderer()
{
    if (instanceBuffer)
    {
        glDeleteBuffers(1, &instanceBuffer);
    }

    if (meshBuffer)
    {
        glDeleteBuffers(1, &meshBuffer);
    }

    if (vao)
    {
        glDeleteVertexArrays(1, &vao);
    }

    if (program)
    {
        glDeleteProgram(program);
    }
}

void Renderer::Resize(int w, int h)
{
    width = w > 0 ? w : 1;
    height = h > 0 ? h : 1;
    post.Resize(width, height);
    glViewport(0, 0, width, height);
}

void Renderer::Begin()
{
    frameStats = FrameStats();
    fontBytesAtFrameStart = font.UploadedBytes();
    fontCallsAtFrameStart = font.UploadCalls();
    fontRasterAtFrameStart = font.RasterMilliseconds();
    fontUploadAtFrameStart = font.UploadMilliseconds();
    worldPass = true;
    models.Begin();
    modelsFlushed = false;
    worldOverlays.clear();
    instances.clear();
    previousMesh = Mesh::Count;
    hdrScene = post.BeginScene();
    glClearColor(hdrScene ? std::pow(.055f, 2.2f) : .055f, hdrScene ? std::pow(.075f, 2.2f) : .075f,
                 hdrScene ? std::pow(.095f, 2.2f) : .095f, 1);
    glDepthMask(GL_TRUE);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::Flush()
{
    if (instances.empty() || !IsInitialized())
    {
        return;
    }

    ++frameStats.flushes;
    const auto submitStart = std::chrono::steady_clock::now();
    font.FlushUploads();
    frameStats.instances += instances.size();
    glUseProgram(program);
    glUniform2f(viewportUniform, static_cast<float>(width), static_cast<float>(height));
    glUniform1i(linearUniform, hdrScene ? 1 : 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, font.Texture());
    glUniform1i(fontUniform, 0);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer);

    // Retain capacity instead of allocating vertex geometry on every flush.
    if (instances.size() > instanceCapacity)
    {
        ++frameStats.bufferGrowths;
        instanceCapacity = instanceCapacity ? instanceCapacity : 16384;

        while (instanceCapacity < instances.size())
        {
            instanceCapacity *= 2;
        }
    }

    // Orphan the previous upload so UI flushes do not overwrite in-flight world draws.
    glBufferData(GL_ARRAY_BUFFER, instanceCapacity * sizeof(Instance), nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, instances.size() * sizeof(Instance), instances.data());

    frameStats.uploadBytes += instances.size() * sizeof(Instance);
    frameStats.maxBatch = (std::max)(frameStats.maxBatch, instances.size());
    BindInstanceAttributes(0);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(instances.size()));
    ++(worldPass ? frameStats.worldDrawCalls : frameStats.uiDrawCalls);

    glBindVertexArray(0);
    glUseProgram(0);
    instances.clear();
    previousMesh = Mesh::Count;
    frameStats.primitiveSubmitMs +=
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - submitStart)
            .count();
}

void Renderer::FinishScene()
{
    FlushWorldModels();
    Flush();

    if (hdrScene)
    {
        post.Composite();
    }

    hdrScene = false;
    worldPass = false;
}

void Renderer::WorldOverlay(std::function<void(Renderer&)> draw)
{
    worldOverlays.push_back(std::move(draw));
}

void Renderer::FlushWorldModels()
{
    if (modelsFlushed)
    {
        return;
    }
    Flush();
    const auto modelStart = std::chrono::steady_clock::now();
    models.Flush(width, height, hdrScene);
    frameStats.modelSubmitMs +=
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - modelStart)
            .count();
    modelsFlushed = true;
    for (const auto& draw : worldOverlays)
    {
        draw(*this);
    }
    worldOverlays.clear();
}

void Renderer::Triangle(Point a, Point b, Point c, Color t)
{
    Queue(Mesh::Triangle, a, b, c, a, t);
}

void Renderer::Quad(Point a, Point b, Point c, Point d, Color t)
{
    Queue(Mesh::Quad, a, b, c, d, t);
}

void Renderer::Rect(float x, float y, float w, float h, Color t)
{
    Quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, t);
}

void Renderer::Ellipse(float x, float y, float rx, float ry, Color t)
{
    Queue(Mesh::Ellipse, {x - rx, y - ry}, {x + rx, y - ry}, {x + rx, y + ry}, {x - rx, y + ry}, t);
}

void Renderer::Line(Point a, Point b, float thickness, Color t)
{
    float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);

    if (len < .001f)
    {
        return;
    }

    float nx = -dy / len * thickness * .5f, ny = dx / len * thickness * .5f;
    Quad({a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}, t);
}

void Renderer::Text(float x, float y, const char* text, Color t)
{
    if (!fontReady)
    {
        return;
    }
    // The legacy bitmap path split shape batches here. Keep that estimate while
    // submitting cached glyph quads in the same ordered batch as other UI shapes.
    previousMesh = Mesh::Count;
    const auto& layout = font.Layout(text);
    constexpr float uvSize = static_cast<float>(FontAtlas::CellSize) / FontAtlas::TextureSize;
    for (const auto& placed : layout.glyphs)
    {
        const auto& glyph = placed.glyph;
        if (glyph.visible)
        {
            const float left = x + placed.x - FontAtlas::Padding;
            const float top = y - font.Ascent() - FontAtlas::Padding;
            Queue(Mesh::Text, {left, top}, {left + FontAtlas::CellSize, top},
                  {left + FontAtlas::CellSize, top + FontAtlas::CellSize},
                  {left, top + FontAtlas::CellSize}, t);
            instances.back().uv = {glyph.u, glyph.v, glyph.u + uvSize, glyph.v + uvSize};
        }
    }
    frameStats.bitmapCharacters += layout.characters.size();
}

std::string Renderer::FitText(const std::string& text, float available)
{
    return fontReady ? font.Fit(text, available) : std::string();
}

void Renderer::DrawSolidRect(float x, float y, float, float size, float r, float g, float b,
                             float a)
{
    Rect(width * .5f + x - size * .5f, height * .5f - y - size * .5f, size, size,
         Color(r, g, b, a));
}
