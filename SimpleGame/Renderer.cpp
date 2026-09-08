#include "stdafx.h"
#include "Renderer.h"
#include "Dependencies/freeglut.h"
#include <cmath>
#include <iostream>

namespace {
GLuint Shader(GLenum type, const char* source)
{
    GLuint shader = glCreateShader(type);
    if (!shader) return 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::cerr << "Shader compilation failed: " << log << '\n';
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}
}

Renderer::Renderer(int w, int h)
{
    Resize(w, h);
    // Embedded prototype shaders remove dependencies on the process working directory.
    const char* vs = "#version 330\nlayout(location=0) in vec2 position;\n"
        "layout(location=1) in vec4 color; layout(location=2) in float emission;\n"
        "uniform vec2 viewport; out vec4 tint; out float glow;\n"
        "void main(){gl_Position=vec4(position.x*2.0/viewport.x-1.0,"
        "1.0-position.y*2.0/viewport.y,0,1);tint=color;glow=emission;}";
    const char* fs = "#version 330\nin vec4 tint; in float glow; out vec4 outputColor; uniform bool linearScene;\n"
        "void main(){vec3 c=max(tint.rgb,vec3(0.0));"
        "outputColor=vec4(linearScene?pow(c,vec3(2.2))*(1.0+max(glow,0.0)):c,tint.a);}";
    GLuint vertex = Shader(GL_VERTEX_SHADER, vs);
    GLuint fragment = Shader(GL_FRAGMENT_SHADER, fs);
    if (!vertex || !fragment) {
        if (vertex) glDeleteShader(vertex);
        if (fragment) glDeleteShader(fragment);
        return;
    }
    program = glCreateProgram();
    if (program) {
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glLinkProgram(program);
        GLint ok = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[2048] = {};
            glGetProgramInfoLog(program, sizeof(log), nullptr, log);
            std::cerr << "Shader link failed: " << log << '\n';
            glDeleteProgram(program);
            program = 0;
        }
    }
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    if (!program) return;
    viewportUniform = glGetUniformLocation(program, "viewport");
    linearUniform = glGetUniformLocation(program, "linearScene");
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(6 * sizeof(float)));
    glBindVertexArray(0);
    vertices.reserve(100000);
    if(!post.Initialize(width,height)) std::cerr<<"Post-processing unavailable; scene rendering remains enabled.\n";
}

Renderer::~Renderer()
{
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    if (program) glDeleteProgram(program);
}
void Renderer::Resize(int w, int h) {
    width=w>0?w:1;height=h>0?h:1;
    post.Resize(width,height);glViewport(0,0,width,height);
}
void Renderer::Begin()
{
    vertices.clear();
    hdrScene=post.BeginScene();
    glClearColor(hdrScene?std::pow(.055f,2.2f):.055f,
        hdrScene?std::pow(.075f,2.2f):.075f,hdrScene?std::pow(.095f,2.2f):.095f,1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
void Renderer::Flush()
{
    if (vertices.empty() || !IsInitialized()) return;
    glUseProgram(program);
    glUniform2f(viewportUniform, static_cast<float>(width), static_cast<float>(height));
    glUniform1i(linearUniform,hdrScene?1:0);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    glBindVertexArray(0);
    glUseProgram(0);
    vertices.clear();
}
void Renderer::FinishScene() {
    Flush();
    if(hdrScene) post.Composite();
    hdrScene=false;
}
void Renderer::Triangle(Point a, Point b, Point c, Color t)
{
    for (Point p : {a,b,c}) vertices.push_back({p.x,p.y,t.r,t.g,t.b,t.a,t.emission});
}
void Renderer::Quad(Point a, Point b, Point c, Point d, Color t) { Triangle(a,b,c,t); Triangle(a,c,d,t); }
void Renderer::Rect(float x,float y,float w,float h,Color t) { Quad({x,y},{x+w,y},{x+w,y+h},{x,y+h},t); }
void Renderer::Ellipse(float x,float y,float rx,float ry,Color t)
{
    const int segments = 24;
    for (int i=0;i<segments;++i) {
        float a=i*6.2831853f/segments, b=(i+1)*6.2831853f/segments;
        Triangle({x,y},{x+std::cos(a)*rx,y+std::sin(a)*ry},{x+std::cos(b)*rx,y+std::sin(b)*ry},t);
    }
}
void Renderer::Line(Point a,Point b,float thickness,Color t)
{
    float dx=b.x-a.x,dy=b.y-a.y,len=std::sqrt(dx*dx+dy*dy);
    if (len<.001f) return;
    float nx=-dy/len*thickness*.5f,ny=dx/len*thickness*.5f;
    Quad({a.x+nx,a.y+ny},{b.x+nx,b.y+ny},{b.x-nx,b.y-ny},{a.x-nx,a.y-ny},t);
}
void Renderer::Text(float x,float y,const char* text,Color t)
{
    Flush();
    // FreeGLUT bitmap text uses the explicitly requested compatibility context.
    glColor4f(t.r,t.g,t.b,t.a);
    glWindowPos2f(x,static_cast<float>(height)-y);
    for (const char* p=text;*p;++p) glutBitmapCharacter(GLUT_BITMAP_8_BY_13,*p);
}
void Renderer::DrawSolidRect(float x,float y,float,float size,float r,float g,float b,float a)
{
    Rect(width*.5f+x-size*.5f,height*.5f-y-size*.5f,size,size,Color(r,g,b,a));
}
