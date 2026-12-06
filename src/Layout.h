#pragma once
// ---------------------------------------------------------------------------
// Layout.h -- 后室平面布局的程序化生成
//
// 关卡不是手工摆放的: 每次启动用随机种子生成一张"房间/走廊"格网。
//   1) 递归回溯算法先在奇数格上凿出一棵生成树 -> 保证全部可走格 4-邻接连通;
//   2) 再进行若干轮"侵蚀", 随机关闭格变成通路 -> 形成开阔房间、环路与立柱;
//   3) 最外一圈永远保持封闭 -> 玩家不可能掉出地面。
// 高度只沿 +X 方向变化 (两次坡道), 因此每个格内地面都是平面四边形,
// 相邻格共享顶点高度 -> 网格天然无裂缝。
// ---------------------------------------------------------------------------
#include <cstdint>
#include <random>
#include <vector>

#include <glm/glm.hpp>

namespace br {

struct LayoutStats {
    int openCells    = 0;   // 可走格总数
    int corridorRuns = 0;   // 直线走廊段数 (长度 >= 5 格, 两端被墙封死)
    int junctions    = 0;   // 分支点 (开口方向 >= 3)
    int deadEnds     = 0;   // 死路尽头
    int corners      = 0;   // 转角 (两个互相垂直的开口)
    int openAreas    = 0;   // 四邻皆通的旷阔格
    int rampCells    = 0;   // 位于坡道上的格
    float minFloor   = 0.0f;
    float maxFloor   = 0.0f;
    int attempts     = 1;   // 生成尝试次数
};

struct Lamp {
    glm::vec3 pos{0.0f};    // 灯管中心 (世界坐标)
    int   cellI = 0;
    int   cellJ = 0;
    bool  alongX = true;    // 灯管长轴方向
    float phase = 0.0f;     // 闪烁相位
    float seed = 0.0f;      // 每灯随机量
    int   index = 0;
};

struct Layout {
    int   W = 0;
    int   H = 0;
    float cellSize   = 3.0f;   // 单格边长 (米)
    float ceilHeight = 2.95f;  // 层高
    float wallThick  = 0.0f;   // 墙面是单层平面, 无厚度

    std::vector<unsigned char> open;  // W*H, 1 = 可走
    std::vector<float>         vh;    // (W+1) 个顶点高度, 只随 x 变化

    std::vector<Lamp> lamps;
    glm::ivec2 startCell{1, 1};
    int        startDir = 0;   // 出生朝向: 0=+x 1=-x 2=+z 3=-z
    unsigned int seed = 0;
    LayoutStats stats;

    bool inBounds(int i, int j) const { return i >= 0 && j >= 0 && i < W && j < H; }
    bool isOpen(int i, int j) const { return inBounds(i, j) && open[size_t(j) * W + i] != 0; }

    float heightAtVertex(int i) const;
    // 世界坐标 x -> 地面高度 (与网格三角形完全一致的线性插值)
    float floorHeight(float x) const;
    glm::vec3 cellCenter(int i, int j) const;
    float worldSize() const { return cellSize * float(W); }

    // 摄像机出生点: 站在一条长走廊上, 视线沿走廊方向。
    glm::vec3 startPosition() const;
    float     startYaw() const;
};

// 生成布局; 内部会反复重试直到满足"走廊 >= 6 条 + 至少 1 个分支"。
Layout generateLayout(unsigned int seed);

// 以人类可读形式打印统计 (启动时输出, 作为约束达成的自检依据)。
void printLayoutReport(const Layout& L);

}  // namespace br