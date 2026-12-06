#version 330 core
// ---------------------------------------------------------------------------
// composite.frag -- 合成 + 低恐氛围后处理
//
// 处理链: 场景色 + 泛光 -> 胶片曲线 -> 轻微色散 -> 暗角 -> 颗粒 -> 黄绿色偏色
// 全部为"缓慢、可预期的"变化: 没有全屏闪烁, 没有突发强光。
// ---------------------------------------------------------------------------
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uScene;
uniform sampler2D uBloom;

uniform vec2  uResolution;
uniform float uTime;
uniform float uBloomStrength;
uniform float uExposure;
uniform float uVignette;     // 暗角强度 (0.6 常态, 越暗处越大)
uniform float uGrain;
uniform float uAberration;
uniform float uPulse;        // 极缓慢的呼吸, 幅度 <= 2%
uniform float uFade;         // 黑场淡入淡出 (0 = 全黑, 1 = 正常)

float hash21(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

// ACES 近似胶片曲线
vec3 tonemap(vec3 x)
{
    x = max(x, vec3(0.0));
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main()
{
    vec2 uv = vUV;

    // ---- 轻微径向色散 ----
    vec2  d  = uv - vec2(0.5);
    float r2 = dot(d, d);
    vec2  off = d * r2 * uAberration;
    vec3 sceneC;
    sceneC.r = texture(uScene, uv + off).r;
    sceneC.g = texture(uScene, uv).g;
    sceneC.b = texture(uScene, uv - off).b;

    vec3 bloom = texture(uBloom, uv).rgb;

    vec3 col = sceneC + bloom * uBloomStrength;
    col *= uExposure * (1.0 + uPulse);
    col = tonemap(col);

    // 轻微 S 曲线 + 提亮一点黑位, 让画面更像老胶片而不是干净的渲染图
    col = clamp((col - 0.5) * 1.14 + 0.5, 0.0, 1.0);
    col += vec3(0.014, 0.016, 0.012);
    {
        float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
        col += vec3(-0.020, 0.002, 0.020) * (1.0 - smoothstep(0.0, 0.55, lum));
    }

    // ---- 暗角: 越暗的地方收得越紧, 制造"被走廊包住"的压迫感 ----
    float vig = 1.0 - smoothstep(0.30, 0.95, length(d) * 1.42 * uVignette);
    col *= mix(0.42, 1.0, clamp(vig, 0.0, 1.0));

    // ---- 胶片颗粒 ----
    float g = hash21(uv * uResolution + vec2(uTime * 61.7, uTime * 37.3)) - 0.5;
    col += g * uGrain;

    // ---- 老旧录像带式的黄绿偏色 ----
    col = mix(col, col * vec3(1.035, 1.010, 0.905), 0.85);
    col = pow(max(col, vec3(0.0)), vec3(0.98, 1.0, 1.045));

    col *= uFade;

    FragColor = vec4(col, 1.0);
}