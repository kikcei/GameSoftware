#version 330
in vec2 uv;
out vec4 result;
uniform sampler2D sourceImage;
uniform vec2 direction;
uniform bool extractBright;
uniform float threshold;

vec3 tap(vec2 coordinate)
{
    vec3 c = texture(sourceImage, coordinate).rgb;

    if (extractBright)
    {
        float luminance = dot(c, vec3(0.2126, 0.7152, 0.0722));
        // Soft knee preserves gentle transitions as a small light moves over pixels.
        float knee = 0.5;
        float soft = clamp(luminance - threshold + knee, 0.0, 2.0 * knee);
        soft = soft * soft / (4.0 * knee);
        c *= max(luminance - threshold, soft) / max(luminance, 0.00001);
    }

    return c;
}

void main()
{
    vec3 c = tap(uv) * 0.227027;
    c += (tap(uv + direction * 1.384615) + tap(uv - direction * 1.384615)) * 0.316216;
    c += (tap(uv + direction * 3.230769) + tap(uv - direction * 3.230769)) * 0.070270;
    result = vec4(c, 1.0);
}
