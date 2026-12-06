#version 330 core
// ---------------------------------------------------------------------------
// bright.frag -- 亮度提取, 供泛光(bloom)使用
// 荧光灯在雾里的"光晕"就是靠这一层扩散出来的
// ---------------------------------------------------------------------------
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uScene;
uniform float uThreshold;
uniform float uKnee;

void main()
{
    vec3 c = texture(uScene, vUV).rgb;
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float k = smoothstep(uThreshold, uThreshold + uKnee, lum);
    FragColor = vec4(c * k, 1.0);
}