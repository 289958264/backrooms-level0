#version 330 core
// ---------------------------------------------------------------------------
// watcher.vert -- 低恐元素"注视者"的剪影顶点着色器
// ---------------------------------------------------------------------------
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;

uniform mat4  uProj;
uniform mat4  uView;
uniform vec3  uOrigin;      // 站立位置
uniform float uSway;        // 极缓慢的左右摆动 (弧度)
uniform float uScale;

out vec3 vPos;
out vec3 vNormal;

void main()
{
    float c = cos(uSway), s = sin(uSway);
    mat3 rot = mat3(c, 0.0, -s,
                    0.0, 1.0, 0.0,
                    s, 0.0,  c);
    vec3 p = rot * (aPos * uScale) + uOrigin;
    vPos    = p;
    vNormal = normalize(rot * aNormal);
    gl_Position = uProj * uView * vec4(p, 1.0);
}