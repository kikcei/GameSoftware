#version 330
in vec2 uv;
out vec4 result;
uniform sampler2D sceneImage;
uniform sampler2D bloomImage;
uniform sampler2D softImage;
uniform float exposure;
uniform float bloomStrength;
uniform float vignetteStrength;
uniform float edgeBlurStrength;

void main()
{
    // Elliptical screen-space mask: center stays sharp, all four edges soften.
    vec2 p = (uv - 0.5) * 2.0;
    float radius = length(p);
    float edge = smoothstep(0.45, 1.2, radius);
    vec3 hdr =
        mix(texture(sceneImage, uv).rgb, texture(softImage, uv).rgb, edge * edgeBlurStrength);
    hdr += texture(bloomImage, uv).rgb * bloomStrength;
    hdr *= 1.0 - vignetteStrength * smoothstep(0.35, 1.35, radius);
    vec3 x = max(hdr * exposure, vec3(0.0));
    // Filmic curve; output is SDR. Gamma is encoded here exactly once.
    vec3 mapped = clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
    result = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}
