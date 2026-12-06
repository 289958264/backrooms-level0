#version 330 core
// ---------------------------------------------------------------------------
// scene.vert -- 场景几何顶点着色器
// 所有顶点数据由 C++ 在运行时按布局生成, 不含外部模型。
// ---------------------------------------------------------------------------
layout (location = 0) in vec3  aPos;
layout (location = 1) in vec3  aNormal;
layout (location = 2) in vec2  aUV;
layout (location = 3) in float aMat;
layout (location = 4) in float aParam;
layout (location = 5) in float aAO;

uniform mat4 uProj;
uniform mat4 uView;

out vec3 vPos;
out vec3 vNormal;
out vec2 vUV;
flat out int vMat;
flat out int vParam;
out float vAO;

void main()
{
    vPos    = aPos;
    vNormal = aNormal;
    vUV     = aUV;
    vMat    = int(aMat + 0.5);
    vParam  = int(aParam + 0.5);
    vAO     = aAO;
    gl_Position = uProj * uView * vec4(aPos, 1.0);
}