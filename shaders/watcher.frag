#version 330 core
// ---------------------------------------------------------------------------
// watcher.frag -- 近乎全黑的剪影, 只在边缘留一点反光, 让轮廓能被辨认
// 距离越远越溶进雾里; 玩家靠近时由 uAlpha 淡出。
// ---------------------------------------------------------------------------
in vec3 vPos;
in vec3 vNormal;
out vec4 FragColor;

uniform vec3  uCamPos;
uniform vec3  uFogColor;
uniform float uFogDensity;
uniform float uAlpha;

void main()
{
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vPos);

    // 主体几乎纯黑, 比环境暗一个数量级
    vec3 col = vec3(0.0165, 0.0155, 0.0125);

    // 逆光轮廓: 面向观察者越斜, 越亮一点点
    float rim = 1.0 - clamp(dot(N, V), 0.0, 1.0);
    col += vec3(0.105, 0.098, 0.055) * pow(rim, 4.5);

    // 与场景一致的指数平方雾, 使它在走廊尽头自然溶解
    float dist = length(uCamPos - vPos);
    float f = 1.0 - exp(-pow(dist * uFogDensity, 2.0));
    col = mix(col, uFogColor * 0.55, clamp(f, 0.0, 1.0) * 0.85);

    FragColor = vec4(col, uAlpha);
}