#include "stdafx.h"
#include "PostProcessing.h"
#include <iostream>

namespace {
const char* fullscreenVertex=R"GLSL(#version 330
out vec2 uv;
void main() {
    vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));
    uv=p;
    gl_Position=vec4(p*2.0-1.0,0.0,1.0);
}
)GLSL";
const char* filterFragment=R"GLSL(#version 330
in vec2 uv;
out vec4 result;
uniform sampler2D sourceImage;
uniform vec2 direction;
uniform bool extractBright;
uniform float threshold;
vec3 tap(vec2 coordinate) {
    vec3 c=texture(sourceImage,coordinate).rgb;
    if(extractBright) {
        float luminance=dot(c,vec3(0.2126,0.7152,0.0722));
        // Soft knee preserves gentle transitions as a small light moves over pixels.
        float knee=0.5;
        float soft=clamp(luminance-threshold+knee,0.0,2.0*knee);
        soft=soft*soft/(4.0*knee);
        c*=max(luminance-threshold,soft)/max(luminance,0.00001);
    }
    return c;
}
void main() {
    vec3 c=tap(uv)*0.227027;
    c+=(tap(uv+direction*1.384615)+tap(uv-direction*1.384615))*0.316216;
    c+=(tap(uv+direction*3.230769)+tap(uv-direction*3.230769))*0.070270;
    result=vec4(c,1.0);
}
)GLSL";
const char* compositeFragment=R"GLSL(#version 330
in vec2 uv;
out vec4 result;
uniform sampler2D sceneImage;
uniform sampler2D bloomImage;
uniform sampler2D softImage;
uniform float exposure;
uniform float bloomStrength;
uniform float vignetteStrength;
uniform float edgeBlurStrength;
void main() {
    // Elliptical screen-space mask: center stays sharp, all four edges soften.
    vec2 p=(uv-0.5)*2.0;
    float radius=length(p);
    float edge=smoothstep(0.45,1.2,radius);
    vec3 hdr=mix(texture(sceneImage,uv).rgb,texture(softImage,uv).rgb,
                 edge*edgeBlurStrength);
    hdr+=texture(bloomImage,uv).rgb*bloomStrength;
    hdr*=1.0-vignetteStrength*smoothstep(0.35,1.35,radius);
    vec3 x=max(hdr*exposure,vec3(0.0));
    // Filmic curve; output is SDR. Gamma is encoded here exactly once.
    vec3 mapped=clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14),0.0,1.0);
    result=vec4(pow(mapped,vec3(1.0/2.2)),1.0);
}
)GLSL";
GLuint Compile(GLenum type,const char* text) {
    GLuint shader=glCreateShader(type);
    if(!shader) return 0;
    glShaderSource(shader,1,&text,nullptr);glCompileShader(shader);
    GLint success=0;glGetShaderiv(shader,GL_COMPILE_STATUS,&success);
    if(!success) {
        char log[2048]={};glGetShaderInfoLog(shader,sizeof(log),nullptr,log);
        std::cerr<<"Post-processing shader failed: "<<log<<'\n';
        glDeleteShader(shader);return 0;
    }
    return shader;
}
GLuint Link(const char* fragment) {
    GLuint vs=Compile(GL_VERTEX_SHADER,fullscreenVertex),fs=Compile(GL_FRAGMENT_SHADER,fragment);
    GLuint program=0;
    if(vs && fs) {
        program=glCreateProgram();
        if(program) {
            glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);
            GLint success=0;glGetProgramiv(program,GL_LINK_STATUS,&success);
            if(!success) {
                char log[2048]={};glGetProgramInfoLog(program,sizeof(log),nullptr,log);
                std::cerr<<"Post-processing link failed: "<<log<<'\n';
                glDeleteProgram(program);program=0;
            }
        }
    }
    if(vs) glDeleteShader(vs);if(fs) glDeleteShader(fs);
    return program;
}
}
void PostProcessing::Release(Target& t) {
    if(t.fbo) glDeleteFramebuffers(1,&t.fbo);
    if(t.texture) glDeleteTextures(1,&t.texture);
    t=Target();
}
void PostProcessing::ReleaseTargets() {
    Release(scene);for(auto& t:bloom) Release(t);for(auto& t:softened) Release(t);
    ready=false;
}
PostProcessing::~PostProcessing() {
    ReleaseTargets();
    if(filterProgram) glDeleteProgram(filterProgram);
    if(compositeProgram) glDeleteProgram(compositeProgram);
    if(fullscreenVao) glDeleteVertexArrays(1,&fullscreenVao);
}
bool PostProcessing::Allocate(Target& t,int w,int h) {
    glGenTextures(1,&t.texture);
    glBindTexture(GL_TEXTURE_2D,t.texture);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F,w,h,0,GL_RGBA,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1,&t.fbo);glBindFramebuffer(GL_FRAMEBUFFER,t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t.texture,0);
    return t.fbo && t.texture && glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
}
bool PostProcessing::Initialize(int w,int h) {
    filterProgram=Link(filterFragment);compositeProgram=Link(compositeFragment);
    glGenVertexArrays(1,&fullscreenVao);
    Resize(w,h);return ready;
}
void PostProcessing::Resize(int w,int h) {
    w=w>0?w:1;h=h>0?h:1;
    if(ready && width==w && height==h) return;
    ReleaseTargets();width=w;height=h;
    halfWidth=(w+1)/2;halfHeight=(h+1)/2;
    if(!filterProgram || !compositeProgram || !fullscreenVao) return;
    GLint maxSize=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxSize);
    bool ok=w<=maxSize && h<=maxSize;
    if(ok) ok=Allocate(scene,w,h);
    for(auto& t:bloom) if(ok) ok=Allocate(t,halfWidth,halfHeight);
    for(auto& t:softened) if(ok) ok=Allocate(t,halfWidth,halfHeight);
    glBindTexture(GL_TEXTURE_2D,0);glBindFramebuffer(GL_FRAMEBUFFER,0);
    if(!ok) {ReleaseTargets();std::cerr<<"HDR target allocation failed; using direct rendering.\n";}
    else ready=true;
}
bool PostProcessing::BeginScene() {
    const bool use=ready && settings.enabled;
    glBindFramebuffer(GL_FRAMEBUFFER,use?scene.fbo:0);
    glViewport(0,0,width,height);
    glDisable(GL_FRAMEBUFFER_SRGB);
    return use;
}
void PostProcessing::Filter(GLuint source,Target& destination,float dx,float dy,bool extract) {
    glBindFramebuffer(GL_FRAMEBUFFER,destination.fbo);
    glViewport(0,0,halfWidth,halfHeight);glUseProgram(filterProgram);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,source);
    glUniform1i(glGetUniformLocation(filterProgram,"sourceImage"),0);
    glUniform2f(glGetUniformLocation(filterProgram,"direction"),dx,dy);
    glUniform1i(glGetUniformLocation(filterProgram,"extractBright"),extract?1:0);
    glUniform1f(glGetUniformLocation(filterProgram,"threshold"),settings.bloomThreshold);
    glDrawArrays(GL_TRIANGLES,0,3);
}
void PostProcessing::Composite() {
    if(!ready) return;
    glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glBindVertexArray(fullscreenVao);
    if(settings.bloom) {
        // Extract first, then blur symmetrically at a single resolution.
        // Increasing radii spread small lamp/window highlights without geometry halos.
        Filter(scene.texture,bloom[0],0,0,true);
        for(int pass=0;pass<3;++pass) {
            float radius=static_cast<float>(1<<pass);
            Filter(bloom[0].texture,bloom[1],radius/halfWidth,0,false);
            Filter(bloom[1].texture,bloom[0],0,radius/halfHeight,false);
        }
    }
    if(settings.edgeBlur) {
        Filter(scene.texture,softened[0],2.f/width,0,false);
        Filter(softened[0].texture,softened[1],0,2.f/halfHeight,false);
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,width,height);
    glUseProgram(compositeProgram);
    GLuint textures[]={scene.texture,settings.bloom?bloom[0].texture:scene.texture,
        settings.edgeBlur?softened[1].texture:scene.texture};
    const char* samplers[]={"sceneImage","bloomImage","softImage"};
    for(int i=0;i<3;++i) {glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,textures[i]);glUniform1i(glGetUniformLocation(compositeProgram,samplers[i]),i);}
    glUniform1f(glGetUniformLocation(compositeProgram,"exposure"),settings.exposure);
    glUniform1f(glGetUniformLocation(compositeProgram,"bloomStrength"),settings.bloom?settings.bloomStrength:0);
    glUniform1f(glGetUniformLocation(compositeProgram,"vignetteStrength"),settings.vignette?settings.vignetteStrength:0);
    glUniform1f(glGetUniformLocation(compositeProgram,"edgeBlurStrength"),settings.edgeBlur?settings.edgeBlurStrength:0);
    glDrawArrays(GL_TRIANGLES,0,3);
    for(int i=0;i<3;++i) {glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,0);}
    glActiveTexture(GL_TEXTURE0);glBindVertexArray(0);glUseProgram(0);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}
