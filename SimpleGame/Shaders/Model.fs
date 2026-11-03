#version 330
in vec3 worldNormal;
in vec4 baseColor;
in vec3 emitted;
flat in vec3 flags;
uniform bool linearScene;
out vec4 outputColor;

void main()
{
    bool unlit=mod(flags.x,2.0)>0.5;
    bool doubleSided=flags.x>=2.0;
    if(!doubleSided&&!gl_FrontFacing) discard;
    if(flags.z>0.5&&baseColor.a<flags.y) discard;
    vec3 n=normalize(worldNormal);
    if(doubleSided&&!gl_FrontFacing) n=-n;
    float lighting=unlit?1.0:0.48+0.52*max(dot(n,normalize(vec3(-0.4,0.85,0.25))),0.0);
    // glTF base factors, palettes and emission are already linear RGB.
    vec3 c=max(baseColor.rgb*lighting+emitted,vec3(0.0));
    outputColor=vec4(linearScene?c:pow(c,vec3(1.0/2.2)),1.0);
}
