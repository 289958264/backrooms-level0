#version 330 core
// ---------------------------------------------------------------------------
// blur.frag -- 可分离高斯模糊 (横向 / 纵向各跑一次)
// ---------------------------------------------------------------------------
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uTex;
uniform vec2  uDir;        // 以 UV 为单位的步长方向

const float w0 = 0.2270270270;
const float w1 = 0.1945945946;
const float w2 = 0.1216216216;
const float w3 = 0.0540540541;
const float w4 = 0.0162162162;

void main()
{
    vec3 s = texture(uTex, vUV).rgb * w0;
    s += texture(uTex, vUV + uDir * 1.0).rgb * w1;
    s += texture(uTex, vUV - uDir * 1.0).rgb * w1;
    s += texture(uTex, vUV + uDir * 2.0).rgb * w2;
    s += texture(uTex, vUV - uDir * 2.0).rgb * w2;
    s += texture(uTex, vUV + uDir * 3.0).rgb * w3;
    s += texture(uTex, vUV - uDir * 3.0).rgb * w3;
    s += texture(uTex, vUV + uDir * 4.0).rgb * w4;
    s += texture(uTex, vUV - uDir * 4.0).rgb * w4;
    FragColor = vec4(s, 1.0);
}