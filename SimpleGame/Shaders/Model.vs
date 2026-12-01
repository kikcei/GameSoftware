#version 330
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 color;
layout(location=3) in vec4 emission;
layout(location=4) in vec4 joints;
layout(location=5) in vec4 weights;
layout(location=6) in vec4 jointsExtra;
layout(location=7) in vec4 weightsExtra;
layout(location=8) in vec4 surface;
layout(location=9) in vec4 vertexTint;
layout(location=10) in vec4 anchor;
layout(location=11) in vec4 options;
layout(location=12) in vec4 styleColor;
layout(location=13) in vec4 styleEmission;

uniform samplerBuffer jointMatrices;
uniform samplerBuffer materialPalettes;
uniform vec2 viewport;
uniform float metersPerTile;

out vec3 worldNormal;
out vec4 baseColor;
out vec3 emitted;
flat out vec3 flags;

mat4 joint(int index)
{
    int start = (int(options.z) + index) * 4;
    return mat4(texelFetch(jointMatrices,start), texelFetch(jointMatrices,start+1),
                texelFetch(jointMatrices,start+2), texelFetch(jointMatrices,start+3));
}

void main()
{
    mat4 skin = mat4(0.0);
    for(int i=0;i<4;++i)
    {
        if(weights[i]>0.0) skin += joint(int(joints[i])) * weights[i];
        if(weightsExtra[i]>0.0) skin += joint(int(jointsExtra[i])) * weightsExtra[i];
    }
    float c=cos(anchor.w),s=sin(anchor.w);
    mat3 heading=mat3(c,0,-s, 0,1,0, s,0,c);
    vec3 p=heading*(skin*vec4(position,1.0)).xyz*anchor.z/metersPerTile;
    vec2 pixel=anchor.xy+vec2((p.x-p.z)*48.0,(p.x+p.z)*24.0-p.y*58.787754)*options.x;
    float depth=-(options.y+(p.x+p.z)*0.6123724+p.y*0.5)/256.0;
    gl_Position=vec4(pixel.x*2.0/viewport.x-1.0,1.0-pixel.y*2.0/viewport.y,depth,1.0);
    mat3 basis=mat3(skin);
    worldNormal=heading*(abs(determinant(basis))>0.000001?transpose(inverse(basis))*normal:normal);
    baseColor=color;
    if(options.w>=0.0)
    {
        vec4 replacement=texelFetch(materialPalettes,int(options.w)+int(surface.x));
        if(replacement.a>=0.0) baseColor.rgb=replacement.rgb;
    }
    baseColor*=vertexTint;
    emitted=emission.rgb;
    if(styleEmission.w>=0.0 && int(surface.x)==int(styleEmission.w))
    {
        baseColor=styleColor*vertexTint;
        emitted=styleEmission.rgb;
    }
    flags=vec3(emission.w,surface.y,surface.z);
}
