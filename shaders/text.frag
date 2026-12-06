#version 330 core
// ---------------------------------------------------------------------------
// text.frag -- 采样运行时生成的点阵字体纹理
// ---------------------------------------------------------------------------
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uFont;
uniform vec3  uColor;
uniform float uAlpha;

void main()
{
    float a = texture(uFont, vUV).r;
    if (a < 0.35) discard;
    FragColor = vec4(uColor, a * uAlpha);
}