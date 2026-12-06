#version 330 core
// ---------------------------------------------------------------------------
// dust.vert -- 空气中的浮尘 (GL_POINTS)
// ---------------------------------------------------------------------------
layout (location = 0) in vec3  aPos;
layout (location = 1) in float aSeed;

uniform mat4  uProj;
uniform mat4  uView;
uniform float uPointScale;

out float vFade;

void main()
{
    vec4 vp = uView * vec4(aPos, 1.0);
    gl_Position = uProj * vp;

    float dist = length(vp.xyz);
    gl_PointSize = clamp(26.0 * aSeed * uPointScale / max(dist, 0.6), 1.0, 9.0);
    vFade = clamp(1.6 - dist * 0.10, 0.0, 1.0);
}