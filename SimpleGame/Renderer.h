#pragma once
#include <vector>
#include "Dependencies/glew.h"
#include "PostProcessing.h"

struct Point { float x, y; };
// RGB is authored display color; emission is additional linear light intensity.
struct Color { float r, g, b, a, emission; Color(float R, float G, float B, float A = 1, float Emission = 0) : r(R), g(G), b(B), a(A), emission(Emission) {} };

// Screen-space triangle batch. Coordinates start at the top-left, in pixels.
class Renderer
{
public:
    Renderer(int width, int height);
    ~Renderer();
    bool IsInitialized() const { return program != 0 && vao != 0 && vbo != 0; }
    void Resize(int width, int height);
    void Begin();
    void Flush();
    void FinishScene();
    PostProcessing& Effects() { return post; }
    void Triangle(Point a, Point b, Point c, Color color);
    void Quad(Point a, Point b, Point c, Point d, Color color);
    void Rect(float x, float y, float w, float h, Color color);
    void Ellipse(float x, float y, float rx, float ry, Color color);
    void Line(Point a, Point b, float thickness, Color color);
    void Text(float x, float y, const char* text, Color color);
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);
private:
    struct Vertex { float x, y, r, g, b, a, emission; };
    std::vector<Vertex> vertices;
    GLuint program = 0, vao = 0, vbo = 0;
    GLint viewportUniform = -1;
    GLint linearUniform = -1;
    bool hdrScene = false;
    PostProcessing post;
    int width = 1, height = 1;
};
