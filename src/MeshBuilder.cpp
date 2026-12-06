#include "MeshBuilder.h"

#include <cmath>

#include <glm/gtc/constants.hpp>

namespace br {

void MeshData::addQuad(const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d)
{
    const uint32_t base = static_cast<uint32_t>(verts.size());
    verts.push_back(a);
    verts.push_back(b);
    verts.push_back(c);
    verts.push_back(d);
    idx.push_back(base + 0); idx.push_back(base + 1); idx.push_back(base + 2);
    idx.push_back(base + 0); idx.push_back(base + 2); idx.push_back(base + 3);
    quadCount++;
}

namespace {

inline Vertex makeVert(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv,
                       int mat, float param = 0.0f, float ao = 1.0f)
{
    Vertex v;
    v.pos = p;
    v.normal = n;
    v.uv = uv;
    v.mat = float(mat);
    v.param = param;
    v.ao = ao;
    return v;
}

// 格角 (i,j) 被几面墙包围 -> 用来近似凹角处的环境光遮蔽
inline float cornerAO(const Layout& L, int i, int j)
{
    int closed = 0;
    if (!L.isOpen(i - 1, j - 1)) closed++;
    if (!L.isOpen(i,     j - 1)) closed++;
    if (!L.isOpen(i - 1, j))     closed++;
    if (!L.isOpen(i,     j))     closed++;
    return 1.0f - 0.42f * (float(closed) / 4.0f);
}

// 整数哈希 -> [0,1), 用于确定性地挑选"门洞"位置
inline float hash3(int a, int b, int c)
{
    uint32_t h = uint32_t(a) * 374761393u + uint32_t(b) * 668265263u + uint32_t(c) * 2246822519u;
    h ^= h >> 13;
    h *= 1274126177u;
    h ^= h >> 16;
    return float(h & 0x00FFFFFFu) / float(0x01000000u);
}

}  // namespace

// ---------------------------------------------------------------------------
void buildWorldMesh(const Layout& L, MeshData& out)
{
    out.clear();
    const float cs = L.cellSize;
    const float ch = L.ceilHeight;

    // 大致的四边形数量预估, 避免反复扩容
    out.verts.reserve(240000);
    out.idx.reserve(360000);

    for (int j = 0; j < L.H; ++j) {
        for (int i = 0; i < L.W; ++i) {
            if (!L.isOpen(i, j)) continue;

            const float x0 = float(i) * cs, x1 = float(i + 1) * cs;
            const float z0 = float(j) * cs, z1 = float(j + 1) * cs;
            const float h0 = L.heightAtVertex(i);
            const float h1 = L.heightAtVertex(i + 1);

            // ---- 地面 ----
            {
                const glm::vec3 a(x0, h0, z0), b(x1, h1, z0), c(x1, h1, z1), d(x0, h0, z1);
                glm::vec3 n = glm::normalize(glm::cross(d - a, b - a));
                if (n.y < 0.0f) n = -n;
                const float a00 = cornerAO(L, i, j),     a10 = cornerAO(L, i + 1, j);
                const float a01 = cornerAO(L, i, j + 1), a11 = cornerAO(L, i + 1, j + 1);
                out.addQuad(makeVert(a, n, glm::vec2(x0, z0), MAT_FLOOR, 0.0f, a00),
                            makeVert(b, n, glm::vec2(x1, z0), MAT_FLOOR, 0.0f, a10),
                            makeVert(c, n, glm::vec2(x1, z1), MAT_FLOOR, 0.0f, a11),
                            makeVert(d, n, glm::vec2(x0, z1), MAT_FLOOR, 0.0f, a01));
            }

            // ---- 天花板 ----
            {
                const glm::vec3 a(x0, h0 + ch, z0), b(x1, h1 + ch, z0),
                                c(x1, h1 + ch, z1), d(x0, h0 + ch, z1);
                glm::vec3 n = glm::normalize(glm::cross(d - a, b - a));
                if (n.y > 0.0f) n = -n;
                const float c00 = cornerAO(L, i, j),     c10 = cornerAO(L, i + 1, j);
                const float c01 = cornerAO(L, i, j + 1), c11 = cornerAO(L, i + 1, j + 1);
                out.addQuad(makeVert(a, n, glm::vec2(x0, z0), MAT_CEIL, 0.0f, 0.55f + 0.45f * c00),
                            makeVert(b, n, glm::vec2(x1, z0), MAT_CEIL, 0.0f, 0.55f + 0.45f * c10),
                            makeVert(c, n, glm::vec2(x1, z1), MAT_CEIL, 0.0f, 0.55f + 0.45f * c11),
                            makeVert(d, n, glm::vec2(x0, z1), MAT_CEIL, 0.0f, 0.55f + 0.45f * c01));
            }

            // ---- 四面墙 ----
            struct WallDesc { bool isNeg; int dir; };
            const int nb[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
            for (int dir = 0; dir < 4; ++dir) {
                const int ni = i + nb[dir][0];
                const int nj = j + nb[dir][1];
                if (L.isOpen(ni, nj)) continue;   // 邻居也开放则不砌墙

                glm::vec3 p0, p1, n;
                float wallH0, wallH1;
                if (dir == 0) {          // -z 面
                    p0 = glm::vec3(x0, h0, z0);
                    p1 = glm::vec3(x1, h1, z0);
                    n  = glm::vec3(0.0f, 0.0f, 1.0f);
                    wallH0 = h0; wallH1 = h1;
                } else if (dir == 1) {   // +z 面
                    p0 = glm::vec3(x1, h1, z1);
                    p1 = glm::vec3(x0, h0, z1);
                    n  = glm::vec3(0.0f, 0.0f, -1.0f);
                    wallH0 = h1; wallH1 = h0;
                } else if (dir == 2) {   // -x 面
                    p0 = glm::vec3(x0, h0, z1);
                    p1 = glm::vec3(x0, h0, z0);
                    n  = glm::vec3(1.0f, 0.0f, 0.0f);
                    wallH0 = h0; wallH1 = h0;
                } else {                 // +x 面
                    p0 = glm::vec3(x1, h1, z0);
                    p1 = glm::vec3(x1, h1, z1);
                    n  = glm::vec3(-1.0f, 0.0f, 0.0f);
                    wallH0 = h1; wallH1 = h1;
                }

                const bool alongX = (dir < 2);
                const float u0 = alongX ? p0.x : p0.z;
                const float u1 = alongX ? p1.x : p1.z;

                const glm::vec3 b0 = p0, b1 = p1;
                const glm::vec3 t0(p0.x, wallH0 + ch, p0.z);
                const glm::vec3 t1(p1.x, wallH1 + ch, p1.z);

                // 墙脚最暗, 越往上越亮; 竖向两端再乘上格角的凹陷系数
                const float ca0 = cornerAO(L, i, j);
                const float ca1 = cornerAO(L, i + 1, j);
                const float wb0 = 0.52f * ca0, wb1 = 0.52f * ca1;
                const float wt0 = 0.62f + 0.38f * ca0;
                const float wt1 = 0.62f + 0.38f * ca1;
                out.addQuad(makeVert(b0, n, glm::vec2(u0, 0.0f), MAT_WALL, 0.0f, wb0),
                            makeVert(b1, n, glm::vec2(u1, 0.0f), MAT_WALL, 0.0f, wb1),
                            makeVert(t1, n, glm::vec2(u1, ch), MAT_WALL, 0.0f, wt1),
                            makeVert(t0, n, glm::vec2(u0, ch), MAT_WALL, 0.0f, wt0));

                // ---- 低恐细节: 一小部分墙面上有一扇"通向虚无的门洞" ----
                if (hash3(i * 4 + dir, j, 1337) < 0.055f) {
                    const float mid   = 0.5f * (u0 + u1);
                    const float halfW = 0.62f;
                    const float baseH = 0.5f * (wallH0 + wallH1);
                    const float doorH = 2.06f;

                    // 沿墙面方向 u 展开: 给定 (u 偏移, 高度, 推出墙面的距离) 求世界坐标
                    auto wallPoint = [&](float uOff, float height, float push) {
                        if (alongX) return glm::vec3(mid + uOff, height, p0.z) + n * push;
                        return glm::vec3(p0.x, height, mid + uOff) + n * push;
                    };

                    // 深色门套 (比门洞略大一圈)
                    const float fw = halfW + 0.065f;
                    out.addQuad(makeVert(wallPoint(-fw, baseH - 0.035f, 0.006f), n, glm::vec2(0.0f, 0.0f), MAT_FRAME),
                                makeVert(wallPoint( fw, baseH - 0.035f, 0.006f), n, glm::vec2(1.0f, 0.0f), MAT_FRAME),
                                makeVert(wallPoint( fw, baseH + doorH + 0.06f, 0.006f), n, glm::vec2(1.0f, 1.0f), MAT_FRAME),
                                makeVert(wallPoint(-fw, baseH + doorH + 0.06f, 0.006f), n, glm::vec2(0.0f, 1.0f), MAT_FRAME));

                    // 门洞里什么都没有
                    out.addQuad(makeVert(wallPoint(-halfW, baseH, 0.016f), n, glm::vec2(0.0f, 0.0f), MAT_VOID),
                                makeVert(wallPoint( halfW, baseH, 0.016f), n, glm::vec2(1.0f, 0.0f), MAT_VOID),
                                makeVert(wallPoint( halfW, baseH + doorH, 0.016f), n, glm::vec2(1.0f, 1.0f), MAT_VOID),
                                makeVert(wallPoint(-halfW, baseH + doorH, 0.016f), n, glm::vec2(0.0f, 1.0f), MAT_VOID));
                }
            }
        }
    }

    // ---- 荧光灯: 灯架 + 发光灯管 ----
    for (const Lamp& lp : L.lamps) {
        const float yTop = L.floorHeight(lp.pos.x) + ch;
        const float hl = lp.alongX ? 0.80f : 0.48f;   // 半长 (沿灯管)
        const float hs = lp.alongX ? 0.48f : 0.80f;   // 半宽
        const glm::vec3 c(lp.pos.x, 0.0f, lp.pos.z);
        const glm::vec3 n(0.0f, -1.0f, 0.0f);
        const float p = float(lp.index);

        auto quadAt = [&](float y, float hx, float hz, int mat) {
            const glm::vec3 a(c.x - hx, y, c.z - hz);
            const glm::vec3 b(c.x + hx, y, c.z - hz);
            const glm::vec3 d(c.x + hx, y, c.z + hz);
            const glm::vec3 e(c.x - hx, y, c.z + hz);
            out.addQuad(makeVert(a, n, glm::vec2(a.x, a.z), mat, p),
                        makeVert(b, n, glm::vec2(b.x, b.z), mat, p),
                        makeVert(d, n, glm::vec2(d.x, d.z), mat, p),
                        makeVert(e, n, glm::vec2(e.x, e.z), mat, p));
        };
        quadAt(yTop - 0.010f, hl, hs, MAT_FRAME);
        quadAt(yTop - 0.024f, hl * 0.84f, hs * 0.66f, MAT_LAMP);
    }
}

// ---------------------------------------------------------------------------
// 注视者: 一件"披覆状"回转体剪影。故意不做头/手臂/腿的区分,
// 只靠轮廓传达"有东西站在那里", 不含任何血腥或肢体要素。
// ---------------------------------------------------------------------------
void buildWatcherMesh(MeshData& out)
{
    out.clear();

    // (高度, 半径) 轮廓
    static const float prof[][2] = {
        {0.00f, 0.305f}, {0.22f, 0.252f}, {0.52f, 0.214f}, {0.80f, 0.206f},
        {1.08f, 0.212f}, {1.34f, 0.238f}, {1.50f, 0.278f}, {1.62f, 0.258f},
        {1.74f, 0.186f}, {1.82f, 0.152f}, {1.92f, 0.140f}, {2.02f, 0.116f},
        {2.09f, 0.062f}, {2.12f, 0.000f},
    };
    const int rings = int(sizeof(prof) / sizeof(prof[0]));
    const int seg = 16;

    for (int r = 0; r + 1 < rings; ++r) {
        const float y0 = prof[r][0], rad0 = prof[r][1];
        const float y1 = prof[r + 1][0], rad1 = prof[r + 1][1];
        for (int s = 0; s < seg; ++s) {
            const float a0 = glm::two_pi<float>() * float(s) / float(seg);
            const float a1 = glm::two_pi<float>() * float(s + 1) / float(seg);
            const glm::vec3 p00(std::cos(a0) * rad0, y0, std::sin(a0) * rad0);
            const glm::vec3 p01(std::cos(a1) * rad0, y0, std::sin(a1) * rad0);
            const glm::vec3 p10(std::cos(a0) * rad1, y1, std::sin(a0) * rad1);
            const glm::vec3 p11(std::cos(a1) * rad1, y1, std::sin(a1) * rad1);

            glm::vec3 n = glm::cross(p01 - p00, p10 - p00);
            if (glm::length(n) < 1e-6f) n = glm::vec3(0.0f, 1.0f, 0.0f);
            n = glm::normalize(n);
            if (n.y < 0.0f) n = -n;   // 统一朝外

            out.addQuad(makeVert(p00, n, glm::vec2(0.0f), 0),
                        makeVert(p01, n, glm::vec2(0.0f), 0),
                        makeVert(p11, n, glm::vec2(0.0f), 0),
                        makeVert(p10, n, glm::vec2(0.0f), 0));
        }
    }
}

}  // namespace br