#version 330 core
// ---------------------------------------------------------------------------
// overlay2d.vert -- HUD / 小地图用的二维正交顶点着色器
// ---------------------------------------------------------------------------
layout (location = 0) in vec2 aPos;

uniform mat4 uProj;

void main()
{
    gl_Position = uProj * vec4(aPos, 0.0, 1.0);
}