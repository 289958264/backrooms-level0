#pragma once
// ---------------------------------------------------------------------------
// MeshBuilder.h -- 由布局生成全部顶点数据 (无任何外部模型/贴图)
// ---------------------------------------------------------------------------
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "Layout.h"

namespace br {

// 材质编号, 与 shaders/scene.frag 中的常量保持一致
enum MaterialId : int {
    MAT_WALL   = 0,   // 黄壁纸
    MAT_FLOOR  = 1,   // 潮湿地毯
    MAT_CEIL   = 2,   // 吊顶格栅板
    MAT_LAMP   = 3,   // 发光灯管 (自发光)
    MAT_FRAME  = 4,   // 灯架金属
    MAT_VOID   = 5,   // "门框"里的纯黑
};

struct Vertex {
    glm::vec3 pos{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    float     mat = 0.0f;
    float     param = 0.0f;   // 灯管序号 (仅 MAT_LAMP / MAT_FRAME 使用)
    float     ao = 1.0f;      // 烘焙的环境光遮蔽 (角落/墙脚变暗)
};

struct MeshData {
    std::vector<Vertex>   verts;
    std::vector<uint32_t> idx;
    size_t quadCount = 0;

    void clear() { verts.clear(); idx.clear(); quadCount = 0; }
    void addQuad(const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d);
};

// 场景主体: 地面 / 天花板 / 墙体 / 灯架 / 灯管 / 黑色门洞
void buildWorldMesh(const Layout& L, MeshData& out);

// 低恐元素"注视者"的低多边形轮廓体 (无五官、无肢体, 只是一件披覆状剪影)
void buildWatcherMesh(MeshData& out);

}  // namespace br