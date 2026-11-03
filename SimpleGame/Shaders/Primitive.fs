#version 330
in vec4 tint;
in float glow;
in vec2 localUV;
in vec2 atlasUV;
flat in float primitiveShape;

out vec4 outputColor;

uniform bool linearScene;
uniform sampler2D fontAtlas;

void main()
{
    float coverage = 1.0;
    if (primitiveShape > 1.5)
    {
        coverage = texture(fontAtlas, atlasUV).r;
    }
    else if (primitiveShape > 0.5)
    {
        vec2 p = localUV * 2.0 - 1.0;
        if (dot(p, p) > 1.0)
        {
            discard;
        }
    }

    vec3 c = max(tint.rgb, vec3(0.0));

    outputColor = vec4(linearScene ? pow(c, vec3(2.2)) * (1.0 + max(glow, 0.0)) : c,
                       tint.a * coverage);
}
