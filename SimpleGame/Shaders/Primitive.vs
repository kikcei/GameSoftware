#version 330

layout(location = 0) in vec2 meshPosition;
layout(location = 1) in vec2 cornerA;
layout(location = 2) in vec2 cornerB;
layout(location = 3) in vec2 cornerC;
layout(location = 4) in vec2 cornerD;
layout(location = 5) in vec4 color;
layout(location = 6) in float emission;
layout(location = 7) in float shape;
layout(location = 8) in vec4 uvRect;

uniform vec2 viewport;

out vec4 tint;
out float glow;
out vec2 localUV;
out vec2 atlasUV;
flat out float primitiveShape;

void main()
{
    vec2 top = mix(cornerA, cornerB, meshPosition.x);
    vec2 bottom = mix(cornerD, cornerC, meshPosition.x);
    vec2 position = mix(top, bottom, meshPosition.y);

    gl_Position =
        vec4(position.x * 2.0 / viewport.x - 1.0, 1.0 - position.y * 2.0 / viewport.y, 0, 1);

    localUV = meshPosition;
    atlasUV = mix(uvRect.xy, uvRect.zw, meshPosition);
    primitiveShape = shape;
    tint = color;
    glow = emission;
}
