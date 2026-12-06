#version 330 core
// ---------------------------------------------------------------------------
// scene.frag -- 场景片元着色器
//
// 壁纸、地毯、吊顶、灯管亮斑等全部在这里由算法实时生成:
// 周期函数 (条纹/格栅) + 值噪声 (fbm 污渍) + 哈希随机 (单块吊顶色差)。
// 因此工程里没有任何图片/贴图文件。
//
// 光照: 以"最近若干盏荧光灯"作为点光源, 按距离做 1/(1+ad+bd^2) 衰减,
//       并叠加距离雾 (指数平方雾), 走廊深处因此被吞进黄绿色的雾里。
// ---------------------------------------------------------------------------
in vec3 vPos;
in vec3 vNormal;
in vec2 vUV;
flat in int vMat;
flat in int vParam;
in float vAO;

out vec4 FragColor;

#define MAX_LIGHTS 20
#define MAX_LAMPS  64

uniform vec3  uCamPos;
uniform vec3  uFogColor;
uniform float uFogDensity;
uniform float uTime;
uniform vec3  uAmbient;

uniform int   uLightCount;
uniform vec3  uLightPos[MAX_LIGHTS];
uniform vec3  uLightColor[MAX_LIGHTS];
uniform float uLightRange[MAX_LIGHTS];
uniform float uLightEnergy[MAX_LIGHTS];

uniform float uLampGlow[MAX_LAMPS];   // 每盏灯当前亮度, 用于自发光灯管

// ---------------------------------------------------------------------------
// 噪声基元
// ---------------------------------------------------------------------------
float hash11(float p)
{
    p = fract(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return fract(p);
}

float hash21(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float vnoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p)
{
    float s = 0.0;
    float a = 0.5;
    for (int k = 0; k < 4; ++k) {
        s += a * vnoise(p);
        p = p * 2.03 + vec2(17.3, 9.1);
        a *= 0.5;
    }
    return s;
}

// ---------------------------------------------------------------------------
// 程序化材质
// ---------------------------------------------------------------------------

// 黄壁纸: 竖向细条纹 + 纤维噪声 + 大块潮斑 + 墙脚污渍与踢脚线
vec3 wallpaper(vec2 uv)
{
    vec3 base = vec3(0.780, 0.688, 0.352);

    // 壁纸竖纹: 两个周期叠加, 避免出现廉价的等距条纹
    float s1 = 0.5 + 0.5 * sin(uv.x * 14.9);
    float s2 = 0.5 + 0.5 * sin(uv.x * 44.7 + 1.7);
    float s  = mix(s1, s2, 0.34);
    base *= mix(0.962, 1.020, smoothstep(0.18, 0.92, s));

    // 极细的竖纤维 + 横向织纹
    float fib   = vnoise(vec2(uv.x * 118.0, uv.y * 2.0));
    float weave = vnoise(vec2(uv.x * 6.0, uv.y * 190.0));
    base *= 0.972 + 0.052 * fib + 0.026 * weave;

    // 大尺度潮斑 / 霉点, 再叠一层细小的霉斑
    float stain = fbm(vec2(uv.x * 1.35, uv.y * 2.10) + 4.7);
    float damp  = smoothstep(0.50, 0.86, stain);
    base = mix(base, base * vec3(0.60, 0.55, 0.38), damp * 0.88);

    float fine = fbm(vec2(uv.x * 11.0, uv.y * 13.0) + 31.0);
    base = mix(base, base * vec3(0.70, 0.66, 0.50), smoothstep(0.62, 0.92, fine) * 0.45);

    // 靠近地面的一圈积污 (uv.y 在墙面上的范围是 0..层高)
    base *= mix(0.66, 1.0, smoothstep(0.02, 1.05, uv.y));

    // 踢脚线: uv.y < 0.115 处压成深色木板
    float skirt = 1.0 - smoothstep(0.105, 0.122, uv.y);
    vec3  wood  = vec3(0.135, 0.122, 0.092) * (0.82 + 0.30 * vnoise(vec2(uv.x * 26.0, 0.5)));
    base = mix(base, wood, skirt);

    // 吊顶线脚
    float cove = smoothstep(2.86, 2.94, uv.y);
    base = mix(base, base * vec3(0.86, 0.84, 0.72), cove * 0.9);

    return base;
}

// 地毯: 纤维噪声 + 深色潮痕
vec3 carpet(vec2 uv)
{
    vec3 base = vec3(0.430, 0.392, 0.262);

    float big = fbm(uv * 2.6);
    base *= 0.80 + 0.42 * big;

    float fiber = vnoise(uv * vec2(150.0, 150.0));
    base *= 0.90 + 0.20 * fiber;

    float damp = fbm(uv * 0.62 + vec2(11.0, 5.0));
    float m = smoothstep(0.50, 0.80, damp);
    base = mix(base, vec3(0.170, 0.166, 0.122), m * 0.9);

    return base;
}

// 吊顶: 0.62 m 一块的格栅板, 每块有细微色差, 板缝发黑, 局部渗水发黄
vec3 ceilingTiles(vec2 uv)
{
    const float tile = 0.62;
    vec2 g = uv / tile;
    vec2 cellId = floor(g);
    vec2 f = fract(g);

    float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y));
    float grid = smoothstep(0.002, 0.034, edge);

    vec3 base = vec3(0.815, 0.792, 0.650);
    base *= 0.90 + 0.16 * hash21(cellId * 1.37);          // 每块色差
    base *= mix(0.70, 1.0, grid);                          // 板缝
    base *= 0.94 + 0.13 * vnoise(uv * 62.0);               // 矿棉板颗粒

    float stain = fbm(uv * 0.72 + vec2(21.0, 3.0));
    base = mix(base, base * vec3(0.60, 0.52, 0.33), smoothstep(0.50, 0.86, stain));

    return base;
}

// ---------------------------------------------------------------------------
void main()
{
    vec3 N = normalize(vNormal);

    // 视空间微扰动: 让墙面不那么"塑料"
    float grain = vnoise(vUV * 6.0 + vPos.xy * 0.5) - 0.5;
    N = normalize(N + vec3(grain * 0.015));

    vec3 albedo;
    float gloss = 0.0;
    vec3 emission = vec3(0.0);

    if (vMat == 0) {                       // 墙
        albedo = wallpaper(vUV);
    } else if (vMat == 1) {                // 地面
        albedo = carpet(vUV);
        gloss = 0.28;
    } else if (vMat == 2) {                // 天花板
        albedo = ceilingTiles(vUV);
    } else if (vMat == 3) {                // 灯管
        int idx = clamp(vParam, 0, MAX_LAMPS - 1);
        float g = uLampGlow[idx];
        albedo = vec3(0.95, 0.94, 0.86);
        emission = vec3(2.10, 1.92, 1.30) * (0.30 + 1.40 * g);
    } else if (vMat == 4) {                // 灯架
        albedo = vec3(0.205, 0.198, 0.176) * (0.9 + 0.2 * vnoise(vUV * 40.0));
    } else {                               // 门洞里的黑
        albedo = vec3(0.014, 0.013, 0.011);
    }

    vec3 V = normalize(uCamPos - vPos);

    // ---- 环境光 (黄绿色的"旧日光灯色温") ----
    // 顶点级 AO (网格生成时按格角被几面墙包围烘焙), 让墙脚与角落自然变暗
    float ao = clamp(vAO, 0.0, 1.0);
    vec3 color = albedo * uAmbient * (0.65 + 0.35 * max(N.y, 0.0)) * ao;

    // ---- 点光源: 与场景中的荧光灯位置严格对应 ----
    for (int i = 0; i < uLightCount; ++i) {
        vec3  Lv  = uLightPos[i] - vPos;
        float d   = length(Lv);
        vec3  L   = Lv / max(d, 1e-4);
        float att = uLightEnergy[i] / (1.0 + 0.46 * d + 0.058 * d * d);
        att *= 1.0 - smoothstep(uLightRange[i] * 0.45, uLightRange[i], d);

        float ndl = max(dot(N, L), 0.0);
        // 半兰伯特包裹, 让漫反射更"糊"、更符合荧光灯的漫射特性
        float wrap = pow(ndl * 0.70 + 0.30, 1.35);
        color += albedo * uLightColor[i] * att * wrap * mix(1.0, ao, 0.65);

        if (gloss > 0.0) {
            vec3 H = normalize(L + V);
            float spec = pow(max(dot(N, H), 0.0), 48.0);
            color += uLightColor[i] * att * spec * gloss * 0.55;
        }
    }

    color += emission;

    // ---- 距离雾 (指数平方) ----
    float dist = length(uCamPos - vPos);
    float f = 1.0 - exp(-pow(dist * uFogDensity, 2.0));
    f = clamp(f, 0.0, 1.0);
    // 雾在低处略浓, 地面与走廊尽头先被吞掉
    float heightBias = clamp(0.35 + 0.65 * exp(-max(vPos.y + 2.0, 0.0) * 0.42), 0.0, 1.2);
    f = clamp(f * heightBias, 0.0, 1.0);

    color = mix(color, uFogColor, f);

    FragColor = vec4(color, 1.0);
}