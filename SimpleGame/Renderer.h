#pragma once
#include <vector>
#include "Dependencies/glew.h"

struct Point { float x, y; };
struct Color { float r, g, b, a; Color(float R, float G, float B, float A = 1) : r(R), g(G), b(B), a(A) {} };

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
    void Triangle(Point a, Point b, Point c, Color color);
    void Quad(Point a, Point b, Point c, Point d, Color color);
    void Rect(float x, float y, float w, float h, Color color);
    void Ellipse(float x, float y, float rx, float ry, Color color);
    void Line(Point a, Point b, float thickness, Color color);
    void Text(float x, float y, const char* text, Color color);
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);
private:
    struct Vertex { float x, y, r, g, b, a; };
    std::vector<Vertex> vertices;
    GLuint program = 0, vao = 0, vbo = 0;
    GLint viewportUniform = -1;
    int width = 1, height = 1;
};
