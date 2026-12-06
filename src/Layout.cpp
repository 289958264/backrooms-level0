#include "Layout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace br {

// ---------------------------------------------------------------------------
// 高度剖面
//   x 方向的两次缓坡: 先下坡到 -1.90, 再上坡到 +1.45, 其余为平地。
//   用 smoothstep 做缓入缓出, 顶点高度采样后网格内仍是平面 -> 无裂缝。
// ---------------------------------------------------------------------------
namespace {

constexpr float kDropLow  = -1.90f;
constexpr float kRiseHigh = 1.45f;

inline float smooth01(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float evalHeightProfile(float t)
{
    // t 为归一化的 x 位置 [0,1]
    const float a0 = 0.13f, a1 = 0.31f;   // 下坡区间
    const float b0 = 0.55f, b1 = 0.73f;   // 上坡区间
    if (t <= a0) return 0.0f;
    if (t < a1)  return kDropLow * smooth01((t - a0) / (a1 - a0));
    if (t <= b0) return kDropLow;
    if (t < b1)  return kDropLow + (kRiseHigh - kDropLow) * smooth01((t - b0) / (b1 - b0));
    return kRiseHigh;
}

}  // namespace

float Layout::heightAtVertex(int i) const
{
    if (i < 0) i = 0;
    if (i > W) i = W;
    return vh[size_t(i)];
}

float Layout::floorHeight(float x) const
{
    const float L = worldSize();
    if (L <= 0.0f) return 0.0f;
    float g = x / cellSize;
    if (g < 0.0f) g = 0.0f;
    if (g > float(W)) g = float(W);
    int i = int(std::floor(g));
    if (i >= W) i = W - 1;
    float f = g - float(i);
    return vh[size_t(i)] * (1.0f - f) + vh[size_t(i) + 1] * f;
}

glm::vec3 Layout::cellCenter(int i, int j) const
{
    float x = (float(i) + 0.5f) * cellSize;
    float z = (float(j) + 0.5f) * cellSize;
    return glm::vec3(x, floorHeight(x), z);
}

// ---------------------------------------------------------------------------
// 1) 递归回溯凿出完美迷宫 (只走奇数坐标, 外圈保持封闭)
// ---------------------------------------------------------------------------
static void carveMaze(Layout& L, std::mt19937& rng)
{
    const int W = L.W, H = L.H;
    std::fill(L.open.begin(), L.open.end(), static_cast<unsigned char>(0));

    static const int dirs[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};
    std::vector<int> stack;
    stack.reserve(size_t(W * H));

    L.open[size_t(1) * W + 1] = 1;
    stack.push_back(1 * W + 1);

    while (!stack.empty()) {
        const int cur = stack.back();
        const int i = cur % W;
        const int j = cur / W;

        int cand[4];
        int n = 0;
        for (int d = 0; d < 4; ++d) {
            const int ni = i + dirs[d][0];
            const int nj = j + dirs[d][1];
            if (ni <= 0 || nj <= 0 || ni >= W - 1 || nj >= H - 1) continue;  // 外圈不可挖
            if (L.open[size_t(nj) * W + ni]) continue;
            cand[n++] = d;
        }
        if (n == 0) {
            stack.pop_back();
            continue;
        }
        const int d = cand[int(rng() % unsigned(n))];
        const int ni = i + dirs[d][0];
        const int nj = j + dirs[d][1];
        const int mi = i + dirs[d][0] / 2;
        const int mj = j + dirs[d][1] / 2;
        L.open[size_t(mj) * W + mi] = 1;   // 打通中间的墙
        L.open[size_t(nj) * W + ni] = 1;   // 到达新节点
        stack.push_back(nj * W + ni);
    }
}

// ---------------------------------------------------------------------------
// 2) 侵蚀: 把贴着通路的封闭格随机打通, 形成开阔房间、环路和立柱
//    (只从"贴着通路"的格向内挖, 因此连通性不会被破坏)
// ---------------------------------------------------------------------------
static void erode(Layout& L, std::mt19937& rng)
{
    const int W = L.W, H = L.H;
    std::vector<int> order;
    order.reserve(size_t((W - 2) * (H - 2)));

    std::uniform_real_distribution<float> uni(0.0f, 1.0f);
    const float passProb[3] = {0.20f, 0.13f, 0.08f};

    for (float p : passProb) {
        // 先快照"本批次合格格", 再统一开凿:
        // 若边开边判, 同一扫掠方向会级联放大, 整张图会被一路挖通。
        order.clear();
        for (int j = 1; j < H - 1; ++j) {
            for (int i = 1; i < W - 1; ++i) {
                const int idx = j * W + i;
                if (L.open[size_t(idx)]) continue;
                const int nb = (L.open[size_t(idx) - 1] ? 1 : 0) +
                               (L.open[size_t(idx) + 1] ? 1 : 0) +
                               (L.open[size_t(idx) - W] ? 1 : 0) +
                               (L.open[size_t(idx) + W] ? 1 : 0);
                if (nb > 0) order.push_back(idx);
            }
        }
        std::shuffle(order.begin(), order.end(), rng);
        for (int idx : order) {
            if (uni(rng) < p) L.open[size_t(idx)] = 1;
        }
    }
}

// ---------------------------------------------------------------------------
// 3) 布局统计
// ---------------------------------------------------------------------------
static void computeStats(Layout& L)
{
    const int W = L.W, H = L.H;
    LayoutStats s;

    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i)
            if (L.open[size_t(j) * W + i]) s.openCells++;

    // 分支 / 尽头 / 转角 / 旷阔格
    for (int j = 1; j < H - 1; ++j) {
        for (int i = 1; i < W - 1; ++i) {
            if (!L.open[size_t(j) * W + i]) continue;
            const bool l = L.open[size_t(j) * W + i - 1] != 0;
            const bool r = L.open[size_t(j) * W + i + 1] != 0;
            const bool u = L.open[size_t(j - 1) * W + i] != 0;
            const bool d = L.open[size_t(j + 1) * W + i] != 0;
            const int n = int(l) + int(r) + int(u) + int(d);
            if (n >= 3) s.junctions++;
            if (n == 1) s.deadEnds++;
            if (n == 4) s.openAreas++;
            if (n == 2) {
                const bool vert = (u && d), horiz = (l && r);
                if (!vert && !horiz) s.corners++;   // 两个开口互相垂直 -> 转角
            }
        }
    }

    // 直线走廊段: 行/列方向长度 >= 5 格、两端被墙封死的极大通路
    auto scanRuns = [&](bool horizontal) {
        const int outer = horizontal ? H : W;
        const int inner = horizontal ? W : H;
        for (int a = 0; a < outer; ++a) {
            int b = 0;
            while (b < inner) {
                const int idx = horizontal ? (a * W + b) : (b * W + a);
                if (!L.open[size_t(idx)]) { b++; continue; }
                const int start = b;
                while (b < inner) {
                    const int k = horizontal ? (a * W + b) : (b * W + a);
                    if (!L.open[size_t(k)]) break;
                    b++;
                }
                if (b - start >= 5) s.corridorRuns++;
            }
        }
    };
    scanRuns(true);
    scanRuns(false);

    // 坡道格
    float mn = 1e9f, mx = -1e9f;
    for (int i = 0; i < W; ++i) {
        const float h0 = L.vh[size_t(i)], h1 = L.vh[size_t(i) + 1];
        mn = std::min(mn, std::min(h0, h1));
        mx = std::max(mx, std::max(h0, h1));
        if (std::fabs(h1 - h0) > 0.02f) {
            for (int j = 0; j < H; ++j)
                if (L.open[size_t(j) * W + i]) s.rampCells++;
        }
    }
    s.minFloor = mn;
    s.maxFloor = mx;

    L.stats = s;
}

// ---------------------------------------------------------------------------
// 4) 灯管布置: 在所有可走格里做贪心撒点, 保证彼此相距 >= 3 格 (约 9 米)
// ---------------------------------------------------------------------------
static void placeLamps(Layout& L, std::mt19937& rng)
{
    const int W = L.W, H = L.H;
    std::vector<int> cells;
    for (int j = 1; j < H - 1; ++j)
        for (int i = 1; i < W - 1; ++i)
            if (L.open[size_t(j) * W + i]) cells.push_back(j * W + i);
    std::shuffle(cells.begin(), cells.end(), rng);

    std::vector<int> chosen;
    const int spacing = 3;
    for (int idx : cells) {
        const int i = idx % W, j = idx / W;
        bool tooClose = false;
        for (int c : chosen) {
            const int ci = c % W, cj = c / W;
            if (std::abs(ci - i) <= spacing - 1 && std::abs(cj - j) <= spacing - 1) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) continue;
        chosen.push_back(idx);
    }

    std::uniform_real_distribution<float> uni(0.0f, 1.0f);
    L.lamps.clear();
    L.lamps.reserve(chosen.size());
    for (size_t k = 0; k < chosen.size(); ++k) {
        const int idx = chosen[k];
        const int i = idx % W, j = idx / W;
        Lamp lp;
        lp.cellI = i;
        lp.cellJ = j;
        lp.pos = L.cellCenter(i, j);
        lp.pos.y = L.floorHeight(lp.pos.x) + L.ceilHeight;
        const bool openX = L.isOpen(i - 1, j) || L.isOpen(i + 1, j);
        const bool openZ = L.isOpen(i, j - 1) || L.isOpen(i, j + 1);
        lp.alongX = openX || !openZ;
        lp.phase = uni(rng) * 6.2831853f;
        lp.seed  = uni(rng);
        lp.index = int(k);
        L.lamps.push_back(lp);
    }
}

// ---------------------------------------------------------------------------
// 5) 出生点: 站在最长的一段直线走廊起点, 视线沿走廊。
// ---------------------------------------------------------------------------
static void pickStart(Layout& L)
{
    const int W = L.W, H = L.H;
    int bestLen = 0, bestI = 1, bestJ = 1, bestDir = 0;   // dir: 0=+x 1=-x 2=+z 3=-z

    auto consider = [&](int i0, int j0, int len, int dir) {
        if (len > bestLen) { bestLen = len; bestI = i0; bestJ = j0; bestDir = dir; }
    };

    for (int j = 1; j < H - 1; ++j) {
        int i = 1;
        while (i < W - 1) {
            if (!L.isOpen(i, j)) { i++; continue; }
            const int s = i;
            while (i < W - 1 && L.isOpen(i, j)) i++;
            const int len = i - s;
            const bool oneWide = !L.isOpen(s, j - 1) && !L.isOpen(s, j + 1);
            if (len >= 4 && oneWide) consider(s, j, len, 0);
        }
    }
    for (int i = 1; i < W - 1; ++i) {
        int j = 1;
        while (j < H - 1) {
            if (!L.isOpen(i, j)) { j++; continue; }
            const int s = j;
            while (j < H - 1 && L.isOpen(i, j)) j++;
            const int len = j - s;
            const bool oneWide = !L.isOpen(i - 1, s) && !L.isOpen(i + 1, s);
            if (len >= 4 && oneWide) consider(i, s, len, 2);
        }
    }

    if (bestLen == 0) {
        for (int j = 1; j < H - 1 && bestLen == 0; ++j)
            for (int i = 1; i < W - 1; ++i)
                if (L.isOpen(i, j)) { bestI = i; bestJ = j; bestLen = 1; break; }
    }

    L.startCell = glm::ivec2(bestI, bestJ);
    L.startDir  = bestDir;
}

glm::vec3 Layout::startPosition() const
{
    glm::vec3 c = cellCenter(startCell.x, startCell.y);
    c.y = floorHeight(c.x);
    return c;
}

float Layout::startYaw() const
{
    switch (startDir) {
        case 0: return 0.0f;      // +x
        case 1: return 180.0f;    // -x
        case 2: return 90.0f;     // +z
        default: return -90.0f;   // -z
    }
}

// ---------------------------------------------------------------------------
Layout generateLayout(unsigned int seed)
{
    Layout best;
    int bestScore = -1;

    for (int attempt = 0; attempt < 32; ++attempt) {
        const unsigned int s = seed + static_cast<unsigned int>(attempt) * 7919u;
        std::mt19937 rng(s ? s : 1u);

        Layout L;
        L.seed = s;
        L.W = 23;
        L.H = 23;
        L.cellSize = 3.0f;
        L.ceilHeight = 2.95f;
        L.open.assign(size_t(L.W) * L.H, 0);
        L.vh.resize(size_t(L.W) + 1);

        const float Lw = L.worldSize();
        for (int i = 0; i <= L.W; ++i) {
            L.vh[size_t(i)] = evalHeightProfile(float(i) * L.cellSize / Lw);
        }

        carveMaze(L, rng);
        erode(L, rng);
        computeStats(L);
        placeLamps(L, rng);
        pickStart(L);

        L.stats.attempts = attempt + 1;

        const bool ok = L.stats.corridorRuns >= 6 && L.stats.junctions >= 1 &&
                        (L.stats.maxFloor - L.stats.minFloor) > 1.0f &&
                        L.stats.openCells > 150;
        const int score = L.stats.corridorRuns + 3 * L.stats.junctions +
                          (ok ? 1000 : 0);
        if (score > bestScore) {
            bestScore = score;
            best = std::move(L);
        }
        if (ok) break;
    }

    return best;
}

void printLayoutReport(const Layout& L)
{
    const LayoutStats& s = L.stats;
    std::printf("──────────── 场景布局自检 ────────────\n");
    std::printf("  随机种子      : %u  (尝试 %d 次)\n", L.seed, s.attempts);
    std::printf("  格网尺寸      : %d x %d, 单格 %.1f m, 层高 %.2f m\n",
                L.W, L.H, double(L.cellSize), double(L.ceilHeight));
    std::printf("  可走格 / 总格 : %d / %d  (%.1f%%)\n", s.openCells, L.W * L.H,
                100.0 * double(s.openCells) / double(L.W * L.H));
    std::printf("  直线走廊段    : %d   (要求 >= 6)\n", s.corridorRuns);
    std::printf("  分支点        : %d   (要求 >= 1)\n", s.junctions);
    std::printf("  转角 / 尽头   : %d / %d\n", s.corners, s.deadEnds);
    std::printf("  旷阔格        : %d\n", s.openAreas);
    std::printf("  坡道格        : %d   高度范围 %.2f ~ %.2f m  (要求存在上下坡)\n",
                s.rampCells, double(s.minFloor), double(s.maxFloor));
    std::printf("  荧光灯数量    : %d   (要求 >= 2)\n", int(L.lamps.size()));
    std::printf("──────────────────────────────────────\n");
}

}  // namespace br