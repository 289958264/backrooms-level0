#version 330 core
// ---------------------------------------------------------------------------
// dust.frag -- 圆形软边亮点, 叠加混合
// ---------------------------------------------------------------------------
in float vFade;
out vec4 FragColor;

uniform vec3  uColor;
uniform float uTime;

void main()
{
    vec2 c = gl_PointCoord - vec2(0.5);
    float r = length(c);
    if (r > 0.5) discard;
    float a = smoothstep(0.5, 0.06, r);
    FragColor = vec4(uColor, a * vFade * 0.42);
}