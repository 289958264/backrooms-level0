// ===========================================================================
//  main.cpp -- 第一视角低恐后室 (Backrooms Level 0)
//
//  运行方式:
//    backrooms.exe                    正常游玩 (随机种子)
//    backrooms.exe --seed 2024        指定种子
//    backrooms.exe --shots out/       自动巡游拍照后退出 (用于生成报告截图)
//
//  操作:
//    WASD 移动 / 鼠标视角 / SHIFT 疾走 / F2 重新生成 / F12 截图 / ESC 退出
//
//  约束对照:
//    · 全部几何由代码生成, 无外部模型/贴图/音频 (MeshBuilder.cpp)
//    · .vert/.frag 为独立文件, 运行时从磁盘读入 (Shader.h + Renderer::init)
//    · 每次启动随机布局: 上下坡 + 平地 + 走廊 + 转角 + 分支 (Layout.cpp)
//    · 第一人称 + 碰撞 (本文件 resolveMove)
//    · 指数平方雾 (scene.frag)
//    · >=2 个点光源, 与荧光灯位置一一对应并做距离衰减 (scene.frag)
//    · 标题栏与画面内均显示 FPS / 相机坐标 (本文件 + Renderer::drawHud)
//    · 右上角俯视小地图 (Renderer::drawHud)
//    · 无全屏强闪 / 无血腥肢体 (仅缓慢的灯光压降与远处静态剪影)
// ===========================================================================
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Camera.h"
#include "Layout.h"
#include "Renderer.h"

using namespace br;

// ---------------------------------------------------------------------------
namespace {

constexpr float kEyeHeight   = 1.62f;
constexpr float kPlayerRadius= 0.36f;
constexpr float kWalkSpeed   = 3.05f;
constexpr float kRunSpeed    = 5.10f;
constexpr float kMouseSens   = 0.105f;

struct AppState {
    GLFWwindow* window = nullptr;
    Renderer*   renderer = nullptr;
    Layout*     layout = nullptr;
    Camera*     camera = nullptr;

    glm::vec3   pos{0.0f};
    float       eyeY = 0.0f;
    float       bobPhase = 0.0f;
    bool        mouseCaptured = true;
    bool        firstMouse = true;
    double      lastX = 0.0, lastY = 0.0;

    // 注视者
    glm::vec3   watcherPos{0.0f};
    float       watcherAlpha = 0.0f;
    glm::vec3   watcherTarget{0.0f};
    bool        hasWatcherTarget = false;
    float       watcherTimer = 0.0f;

    float       fadeIn = 0.0f;
    std::string seedTag;
};

AppState g_app;

// ---------------------------------------------------------------------------
// 碰撞: 把封闭格视为实心方块, 用"圆 vs 格子 AABB"判定
// ---------------------------------------------------------------------------
bool circleHitsSolid(const Layout& L, float x, float z, float r)
{
    const int i0 = int(std::floor((x - r) / L.cellSize));
    const int i1 = int(std::floor((x + r) / L.cellSize));
    const int j0 = int(std::floor((z - r) / L.cellSize));
    const int j1 = int(std::floor((z + r) / L.cellSize));

    for (int j = j0; j <= j1; ++j) {
        for (int i = i0; i <= i1; ++i) {
            if (L.isOpen(i, j)) continue;   // 通路, 不挡
            const float bx0 = float(i) * L.cellSize;
            const float bx1 = bx0 + L.cellSize;
            const float bz0 = float(j) * L.cellSize;
            const float bz1 = bz0 + L.cellSize;
            const float cx = std::clamp(x, bx0, bx1);
            const float cz = std::clamp(z, bz0, bz1);
            const float dx = x - cx, dz = z - cz;
            if (dx * dx + dz * dz < r * r) return true;
        }
    }
    return false;
}

// 分轴求解, 贴着墙也能滑行 (不穿墙、不卡死)
void resolveMove(const Layout& L, glm::vec3& pos, float dx, float dz)
{
    if (!circleHitsSolid(L, pos.x + dx, pos.z, kPlayerRadius)) pos.x += dx;
    if (!circleHitsSolid(L, pos.x, pos.z + dz, kPlayerRadius)) pos.z += dz;
}

// 视线是否被墙挡住 (沿线采样)
bool hasLineOfSight(const Layout& L, const glm::vec3& a, const glm::vec3& b)
{
    const float dx = b.x - a.x, dz = b.z - a.z;
    const float len = std::sqrt(dx * dx + dz * dz);
    if (len < 0.001f) return true;
    const int steps = std::max(8, int(len / (L.cellSize * 0.22f)));
    for (int s = 1; s < steps; ++s) {
        const float t = float(s) / float(steps);
        const int i = int(std::floor((a.x + dx * t) / L.cellSize));
        const int j = int(std::floor((a.z + dz * t) / L.cellSize));
        if (!L.isOpen(i, j)) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
void framebufferSizeCallback(GLFWwindow*, int w, int h)
{
    if (g_app.renderer) g_app.renderer->resize(w, h);
}

void mouseCallback(GLFWwindow*, double xpos, double ypos)
{
    if (!g_app.mouseCaptured || !g_app.camera) return;
    if (g_app.firstMouse) {
        g_app.lastX = xpos;
        g_app.lastY = ypos;
        g_app.firstMouse = false;
    }
    const float dx = float(xpos - g_app.lastX);
    const float dy = float(ypos - g_app.lastY);
    g_app.lastX = xpos;
    g_app.lastY = ypos;
    g_app.camera->ProcessMouseMovement(dx * (kMouseSens / 0.1f),
                                      -dy * (kMouseSens / 0.1f));
}

void keyCallback(GLFWwindow* win, int key, int, int action, int)
{
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_ESCAPE) {
        glfwSetWindowShouldClose(win, GLFW_TRUE);
    } else if (key == GLFW_KEY_F12) {
        char name[256];
        std::snprintf(name, sizeof(name), "screenshot_%s.bmp", g_app.seedTag.c_str());
        if (g_app.renderer->saveScreenshot(name))
            std::printf("[shot] 已保存 %s\n", name);
    } else if (key == GLFW_KEY_F2) {
        std::random_device rd;
        const unsigned s = rd();
        *g_app.layout = generateLayout(s);
        g_app.renderer->setLayout(*g_app.layout);
        printLayoutReport(*g_app.layout);
        g_app.pos = g_app.layout->startPosition();
        g_app.camera->Position = glm::vec3(g_app.pos.x, g_app.pos.y + kEyeHeight, g_app.pos.z);
        g_app.camera->Yaw   = g_app.layout->startYaw();
        g_app.camera->Pitch = 0.0f;
        g_app.watcherAlpha = 0.0f;
        g_app.hasWatcherTarget = false;
        g_app.watcherTimer = 0.0f;
        g_app.fadeIn = 0.0f;
        g_app.seedTag = std::to_string(s);
    }
}

// ---------------------------------------------------------------------------
void updateWatcher(AppState& app, float dt)
{
    const Layout& L = *app.layout;
    Camera& cam = *app.camera;

    const glm::vec3 camPos = cam.Position;
    const glm::vec3 fwd(std::cos(glm::radians(cam.Yaw)), 0.0f, std::sin(glm::radians(cam.Yaw)));

    app.watcherTimer -= dt;

    if (!app.hasWatcherTarget || app.watcherTimer <= 0.0f) {
        // 在视线方向的走廊里, 找一个 13~30 m 之外、有直接视线的位置
        std::vector<glm::vec3> cand;
        for (int j = 1; j < L.H - 1; ++j) {
            for (int i = 1; i < L.W - 1; ++i) {
                if (!L.isOpen(i, j)) continue;
                const glm::vec3 c = L.cellCenter(i, j);
                const glm::vec3 d(c.x - camPos.x, 0.0f, c.z - camPos.z);
                const float dist = glm::length(d);
                if (dist < 12.5f || dist > 30.0f) continue;
                const float dot = glm::dot(glm::normalize(d), fwd);
                if (dot < 0.90f) continue;                 // 必须大致在视野正中
                if (!hasLineOfSight(L, camPos, c)) continue;
                cand.push_back(c);
            }
        }
        if (!cand.empty()) {
            // 取最远的一个, 让它安静地站在走廊尽头
            std::sort(cand.begin(), cand.end(), [&](const glm::vec3& a, const glm::vec3& b) {
                return glm::length(a - camPos) > glm::length(b - camPos);
            });
            app.watcherTarget = cand.front();
            app.hasWatcherTarget = true;
            app.watcherTimer = 9.0f + float(std::rand() % 90) * 0.18f;
        } else {
            app.hasWatcherTarget = false;
            app.watcherTimer = 1.2f;
        }
    }

    const float dist = app.hasWatcherTarget ? glm::length(app.watcherTarget - camPos) : 999.0f;
    // 太近就淡出 (它从不靠近玩家, 只是"在远处")
    const float want = (app.hasWatcherTarget && dist > 9.5f) ? 0.94f : 0.0f;
    const float speed = (want > app.watcherAlpha) ? 0.55f : 1.25f;
    app.watcherAlpha += (want - app.watcherAlpha) * std::min(1.0f, dt * speed);

    if (app.hasWatcherTarget) {
        app.watcherPos = glm::vec3(app.watcherTarget.x,
                                   L.floorHeight(app.watcherTarget.x),
                                   app.watcherTarget.z);
    }
}

}  // namespace

// ===========================================================================
//  取景点: 从当前布局里自动挑出 8 处有代表性的位置, 用于生成报告截图
// ===========================================================================
namespace {

struct Shot {
    std::string name;
    std::string title;
    glm::vec3   pos{0.0f};
    float       yaw = 0.0f;
    float       pitch = 0.0f;
    bool        watcher = false;
    glm::vec3   watcherPos{0.0f};
};

// 从 (i,j) 朝 (di,dj) 方向最多能看多远
int runLength(const Layout& L, int i, int j, int di, int dj, int maxSteps)
{
    int n = 0;
    for (int k = 1; k <= maxSteps; ++k) {
        if (!L.isOpen(i + di * k, j + dj * k)) break;
        n = k;
    }
    return n;
}

// 该格最好的视线方向 (取可见距离最长者)
float bestYaw(const Layout& L, int i, int j)
{
    static const int dirs[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    static const float yaws[4]  = {0.0f, 90.0f, 180.0f, -90.0f};
    int best = -1, bestK = -1;
    for (int d = 0; d < 4; ++d) {
        const int n = runLength(L, i, j, dirs[d][0], dirs[d][1], 12);
        if (n > best) { best = n; bestK = d; }
    }
    return yaws[bestK < 0 ? 0 : bestK];
}

glm::vec3 eyeAt(const Layout& L, float x, float z)
{
    return glm::vec3(x, L.floorHeight(x) + kEyeHeight, z);
}

struct View {
    int i = 0;
    int j = 0;
    int dir = 0;      // 0:+x 1:-x 2:+z 3:-z
    int len = 0;      // 沿该方向能连续看到的格数
};

const int   kDirVec[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
const float kDirYaw[4]    = {0.0f, 180.0f, 90.0f, -90.0f};

// 枚举所有"可走格 + 朝向"的视线长度, 按长度降序。
// 不要求走廊只有一格宽, 因此宽走廊/开阔房间也能取到纵深最好的机位。
std::vector<View> collectViews(const Layout& L, int minLen)
{
    std::vector<View> out;
    for (int j = 1; j < L.H - 1; ++j) {
        for (int i = 1; i < L.W - 1; ++i) {
            if (!L.isOpen(i, j)) continue;
            for (int d = 0; d < 4; ++d) {
                const int n = runLength(L, i, j, kDirVec[d][0], kDirVec[d][1], 18);
                if (n >= minLen) {
                    View v;
                    v.i = i; v.j = j; v.dir = d; v.len = n;
                    out.push_back(v);
                }
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const View& a, const View& b) { return a.len > b.len; });
    return out;
}

glm::ivec2 firstOpenCell(const Layout& L)
{
    for (int j = 1; j < L.H - 1; ++j)
        for (int i = 1; i < L.W - 1; ++i)
            if (L.isOpen(i, j)) return glm::ivec2(i, j);
    return glm::ivec2(1, 1);
}

std::vector<Shot> buildShots(const Layout& L)
{
    std::vector<Shot> shots;
    const float cs = L.cellSize;
    auto cellC = [&](int i) { return (float(i) + 0.5f) * cs; };
    auto eyeIJ = [&](int i, int j) { return eyeAt(L, cellC(i), cellC(j)); };

    const glm::ivec2 fo = firstOpenCell(L);
    const std::vector<View> views = collectViews(L, 4);
    bool usedView[64] = {false};
    auto markUsed = [&](int idx) { if (idx >= 0 && idx < 64) usedView[idx] = true; };

    // --- 1: 纵深最长的一条走廊 ---
    {
        Shot s;
        s.name = "shot01_long_corridor";
        s.title = "KORRIDOR / 纵深最长的走廊";
        if (!views.empty()) {
            const View& v = views.front();
            s.pos = eyeIJ(v.i, v.j);
            s.yaw = kDirYaw[v.dir];
            markUsed(0);
        } else {
            s.pos = eyeIJ(fo.x, fo.y);
            s.yaw = bestYaw(L, fo.x, fo.y);
        }
        shots.push_back(s);
    }

    // --- 2: 纵向走廊 / 分支 ---
    {
        Shot s;
        s.name = "shot02_branch_corridor";
        s.title = "BIFURCATION / 纵向走廊与分支";
        bool found = false;
        for (int k = 0; k < int(views.size()) && !found; ++k) {
            if (usedView[k]) continue;
            const View& v = views[k];
            if (v.dir != 2 || v.len < 5) continue;
            s.pos = eyeIJ(v.i, v.j);
            s.yaw = 90.0f;
            markUsed(k);
            found = true;
        }
        if (!found) {
            for (int k = 0; k < int(views.size()); ++k) {
                if (usedView[k]) continue;
                const View& v = views[k];
                if (v.len < 5) continue;
                s.pos = eyeIJ(v.i, v.j);
                s.yaw = kDirYaw[v.dir];
                markUsed(k);
                found = true;
                break;
            }
        }
        if (!found) {
            s.pos = eyeIJ(fo.x, fo.y);
            s.yaw = bestYaw(L, fo.x, fo.y);
        }
        shots.push_back(s);
    }

    // --- 3: 下坡 ---
    {
        Shot s;
        s.name = "shot03_ramp_down";
        s.title = "DOWNRAMP / 下坡";
        bool found = false;
        for (int i = 4; i < L.W - 4 && !found; ++i) {
            if (L.heightAtVertex(i + 1) - L.heightAtVertex(i) > -0.03f) continue;
            if (L.heightAtVertex(i + 2) - L.heightAtVertex(i) > -0.03f) continue;
            for (int j = 1; j < L.H - 1 && !found; ++j) {
                bool ok = true;
                for (int k = -2; k <= 3; ++k) if (!L.isOpen(i + k, j)) { ok = false; break; }
                if (!ok) continue;
                s.pos = eyeIJ(i - 2, j);
                s.yaw = 0.0f;
                s.pitch = -2.5f;
                found = true;
            }
        }
        if (!found) { s.pos = eyeIJ(fo.x, fo.y); s.yaw = 0.0f; }
        shots.push_back(s);
    }

    // --- 4: 上坡 ---
    {
        Shot s;
        s.name = "shot04_ramp_up";
        s.title = "UPRAMP / 上坡";
        bool found = false;
        for (int i = 4; i < L.W - 4 && !found; ++i) {
            if (L.heightAtVertex(i + 1) - L.heightAtVertex(i) < 0.03f) continue;
            if (L.heightAtVertex(i + 2) - L.heightAtVertex(i) < 0.03f) continue;
            for (int j = 1; j < L.H - 1 && !found; ++j) {
                bool ok = true;
                for (int k = -2; k <= 3; ++k) if (!L.isOpen(i + k, j)) { ok = false; break; }
                if (!ok) continue;
                s.pos = eyeIJ(i - 2, j);
                s.yaw = 0.0f;
                s.pitch = 2.0f;
                found = true;
            }
        }
        if (!found) { s.pos = eyeIJ(fo.x, fo.y); s.yaw = 0.0f; }
        shots.push_back(s);
    }

    // --- 5: 远离所有灯管的暗区 ---
    {
        Shot s;
        s.name = "shot05_dark_dead_zone";
        s.title = "DEAD ZONE / 失去照明的走廊";
        float bestD = -1.0f;
        glm::vec3 bestP = eyeIJ(fo.x, fo.y);
        float bestY = bestYaw(L, fo.x, fo.y);
        for (int j = 1; j < L.H - 1; ++j) {
            for (int i = 1; i < L.W - 1; ++i) {
                if (!L.isOpen(i, j)) continue;
                if (runLength(L, i, j, 1, 0, 12) < 3 && runLength(L, i, j, 0, 1, 12) < 3) continue;
                const glm::vec3 c = L.cellCenter(i, j);
                float dmin = 1e9f;
                for (const Lamp& lp : L.lamps) dmin = std::min(dmin, glm::length(lp.pos - c));
                if (dmin > bestD) {
                    bestD = dmin;
                    bestP = eyeAt(L, c.x, c.z);
                    bestY = bestYaw(L, i, j);
                }
            }
        }
        s.pos = bestP;
        s.yaw = bestY;
        shots.push_back(s);
    }

    // --- 6: 灯管下的开阔区 (后退两格, 让灯管入画) ---
    {
        Shot s;
        s.name = "shot06_fluorescent_room";
        s.title = "LAMP ROOM / 灯管下的开阔区";
        bool found = false;
        for (const Lamp& lp : L.lamps) {
            const int i = lp.cellI, j = lp.cellJ;
            int nb = 0;
            if (L.isOpen(i - 1, j)) nb++;
            if (L.isOpen(i + 1, j)) nb++;
            if (L.isOpen(i, j - 1)) nb++;
            if (L.isOpen(i, j + 1)) nb++;
            if (nb < 3) continue;
            for (int d = 0; d < 4; ++d) {
                if (!L.isOpen(i - kDirVec[d][0], j - kDirVec[d][1])) continue;
                if (!L.isOpen(i - kDirVec[d][0] * 2, j - kDirVec[d][1] * 2)) continue;
                s.pos = eyeIJ(i - kDirVec[d][0] * 2, j - kDirVec[d][1] * 2);
                s.yaw = kDirYaw[d];
                s.pitch = 7.0f;
                found = true;
                break;
            }
            if (found) break;
        }
        if (!found) {
            s.pos = eyeIJ(fo.x, fo.y);
            s.yaw = bestYaw(L, fo.x, fo.y);
        }
        shots.push_back(s);
    }

    // --- 7: 走廊尽头站着一个"注视者" ---
    {
        Shot s;
        s.name = "shot07_watcher";
        s.title = "THE WATCHER / 走廊尽头的剪影";
        bool found = false;
        for (int k = 0; k < int(views.size()); ++k) {
            if (usedView[k]) continue;
            const View& v = views[k];
            if (v.len < 7) continue;
            s.pos = eyeIJ(v.i, v.j);
            s.yaw = kDirYaw[v.dir];
            const int step = 4;    // 约 12 m 之外
            const int ti = v.i + kDirVec[v.dir][0] * step;
            const int tj = v.j + kDirVec[v.dir][1] * step;
            s.watcherPos = glm::vec3(cellC(ti), L.floorHeight(cellC(ti)), cellC(tj));
            s.watcher = true;
            markUsed(k);
            found = true;
            break;
        }
        if (!found) {
            s.pos = eyeIJ(fo.x, fo.y);
            s.yaw = bestYaw(L, fo.x, fo.y);
        }
        shots.push_back(s);
    }

    // --- 8: 转角 ---
    {
        Shot s;
        s.name = "shot08_corner";
        s.title = "CORNER / 转角";
        bool found = false;
        for (int j = 3; j < L.H - 3 && !found; ++j) {
            for (int i = 3; i < L.W - 3 && !found; ++i) {
                if (!L.isOpen(i, j)) continue;
                const bool l = L.isOpen(i - 1, j), r = L.isOpen(i + 1, j);
                const bool u = L.isOpen(i, j - 1), d = L.isOpen(i, j + 1);
                const int n = int(l) + int(r) + int(u) + int(d);
                if (n != 2 || d) continue;
                if (!(l || r)) continue;
                if (!L.isOpen(i, j + 1) || !L.isOpen(i, j + 2) || !L.isOpen(i, j + 3)) continue;
                s.pos = eyeIJ(i, j + 3);
                s.yaw = -90.0f;
                found = true;
            }
        }
        if (!found) {
            s.pos = eyeIJ(fo.x, fo.y);
            s.yaw = bestYaw(L, fo.x, fo.y);
        }
        shots.push_back(s);
    }

    return shots;
}

int runShots(Renderer& renderer, Layout& layout, const std::string& outDir, bool keepOpen)
{
    const std::vector<Shot> shots = buildShots(layout);
    glfwSwapInterval(0);

    const glm::mat4 proj = glm::perspective(glm::radians(62.0f),
                                            float(renderer.width()) / float(renderer.height()),
                                            0.05f, 260.0f);

    int index = 0;
    for (const Shot& sh : shots) {
        ++index;
        // 让画面动画相位彼此错开, 以便体现不同光照状态
        const float t = 6.0f + float(index) * 3.7f;

        glm::vec3 fwd(std::cos(glm::radians(sh.yaw)) * std::cos(glm::radians(sh.pitch)),
                      std::sin(glm::radians(sh.pitch)),
                      std::sin(glm::radians(sh.yaw)) * std::cos(glm::radians(sh.pitch)));
        const glm::mat4 view = glm::lookAt(sh.pos, sh.pos + fwd, glm::vec3(0.0f, 1.0f, 0.0f));

        SceneParams sp;
        sp.camPos = sh.pos;
        sp.view = view;
        sp.proj = proj;
        sp.time = t;
        sp.fade = 1.0f;
        sp.vignette = 1.0f;

        renderer.renderFrame(sp, sh.watcher ? sh.watcherPos : glm::vec3(0.0f, -999.0f, 0.0f),
                             sh.watcher ? 1.0f : 0.0f, 1.0f);

        HudInfo hud;
        hud.fps = 60.0f;
        hud.camPos = sh.pos;
        hud.yaw = sh.yaw;
        hud.pitch = sh.pitch;
        hud.seed = layout.seed;
        hud.lamps = int(layout.lamps.size());
        renderer.drawHud(hud);

        glFinish();
        char file[512];
        std::snprintf(file, sizeof(file), "%s/%s.bmp", outDir.c_str(), sh.name.c_str());
        if (renderer.saveScreenshot(file)) {
            std::printf("[shot %d/%zu] %-28s %s\n", index, shots.size(),
                        sh.name.c_str(), sh.title.c_str());
        } else {
            std::printf("[shot %d] 写入失败: %s\n", index, file);
        }
        glfwSwapBuffers(glfwGetCurrentContext());
    }

    if (keepOpen) {
        while (!glfwWindowShouldClose(glfwGetCurrentContext())) {
            glfwPollEvents();
        }
    }
    return 0;
}

}  // namespace

// ===========================================================================
int main(int argc, char** argv)
{
    unsigned int seed = 0;
    bool seedGiven = false;
    int  winW = 1600, winH = 900;
    bool shotMode = false;
    bool keepOpen = false;
    std::string shotDir = ".";

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--seed" && i + 1 < argc) { seed = unsigned(std::strtoul(argv[++i], nullptr, 10)); seedGiven = true; }
        else if (a == "--width" && i + 1 < argc) { winW = std::atoi(argv[++i]); }
        else if (a == "--height" && i + 1 < argc) { winH = std::atoi(argv[++i]); }
        else if (a == "--shots" && i + 1 < argc) { shotMode = true; shotDir = argv[++i]; }
        else if (a == "--keep-open") { keepOpen = true; }
        else if (a == "--help" || a == "-h") {
            std::printf("用法: backrooms [--seed N] [--width W] [--height H] [--shots DIR]\n");
            return 0;
        }
    }
    if (!seedGiven) {
        std::random_device rd;
        seed = rd();
    }
    if (seed == 0) seed = 20260107u;

    std::printf("=========================================\n");
    std::printf("  BACKROOMS - LEVEL 0   (OpenGL 3.3 core)\n");
    std::printf("=========================================\n");

    if (!glfwInit()) {
        std::printf("glfwInit 失败\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
    glfwWindowHint(GLFW_SAMPLES, 0);
    glfwWindowHint(GLFW_VISIBLE, shotMode ? GLFW_FALSE : GLFW_TRUE);

    GLFWwindow* window = glfwCreateWindow(winW, winH, "Backrooms - Loading...", nullptr, nullptr);
    if (!window) {
        std::printf("创建窗口失败 (需要 OpenGL 3.3 core)\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::printf("GLAD 初始化失败\n");
        glfwTerminate();
        return 1;
    }
    std::printf("GL  : %s\n", glGetString(GL_RENDERER));
    std::printf("GLSL: %s\n", glGetString(GL_SHADING_LANGUAGE_VERSION));

    Layout layout = generateLayout(seed);
    printLayoutReport(layout);

    Renderer renderer;
    try {
        renderer.init(layout);
    } catch (const std::exception& e) {
        std::printf("初始化失败: %s\n", e.what());
        glfwTerminate();
        return 1;
    }
    int fbw = winW, fbh = winH;
    glfwGetFramebufferSize(window, &fbw, &fbh);
    renderer.resize(fbw, fbh);

    g_app.window = window;
    g_app.renderer = &renderer;
    g_app.layout = &layout;

    g_app.pos = layout.startPosition();
    g_app.eyeY = layout.floorHeight(g_app.pos.x) + kEyeHeight;

    Camera camera(glm::vec3(g_app.pos.x, g_app.eyeY, g_app.pos.z),
                  glm::vec3(0.0f, 1.0f, 0.0f),
                  layout.startYaw(), 0.0f);
    g_app.camera = &camera;
    g_app.seedTag = std::to_string(layout.seed);

    if (shotMode) {
        const int rc = runShots(renderer, layout, shotDir, keepOpen);
        glfwDestroyWindow(window);
        glfwTerminate();
        return rc;
    }

    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetKeyCallback(window, keyCallback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    if (glfwRawMouseMotionSupported()) glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);

    double lastTitleUpdate = -1.0;
    double prevTime = glfwGetTime();
    float  fpsSmoothed = 60.0f;
    char   title[256];

    while (!glfwWindowShouldClose(window)) {
        const double now = glfwGetTime();
        float dt = float(now - prevTime);
        prevTime = now;
        dt = std::clamp(dt, 0.0005f, 0.08f);
        fpsSmoothed = fpsSmoothed * 0.92f + (1.0f / dt) * 0.08f;

        glfwPollEvents();

        // ---- 移动 ----
        glm::vec3 wish(0.0f);
        const float yawRad = glm::radians(camera.Yaw);
        const glm::vec3 fwd(std::cos(yawRad), 0.0f, std::sin(yawRad));
        const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) wish += fwd;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) wish -= fwd;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) wish += right;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) wish -= right;

        const bool running = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                             glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
        const float speed = running ? kRunSpeed : kWalkSpeed;
        const bool moving = glm::length(wish) > 0.001f;
        if (moving) {
            wish = glm::normalize(wish);
            resolveMove(layout, g_app.pos, wish.x * speed * dt, wish.z * speed * dt);
            g_app.bobPhase += dt * (running ? 11.0f : 7.4f);
        } else {
            g_app.bobPhase += dt * 1.2f;
        }

        // ---- 相机高度: 贴合坡道 + 轻微步伐起伏 ----
        const float targetY = layout.floorHeight(g_app.pos.x) + kEyeHeight;
        g_app.eyeY += (targetY - g_app.eyeY) * std::min(1.0f, dt * 13.0f);
        const float bob = moving ? std::sin(g_app.bobPhase * 2.0f) * 0.032f : 0.0f;
        camera.Position = glm::vec3(g_app.pos.x, g_app.eyeY + bob, g_app.pos.z);

        // ---- 注视者 ----
        updateWatcher(g_app, dt);

        // ---- 淡入 ----
        g_app.fadeIn = std::min(1.0f, g_app.fadeIn + dt * 0.55f);

        // ---- 渲染 ----
        SceneParams sp;
        sp.camPos = camera.Position;
        sp.view = camera.GetViewMatrix();
        sp.proj = glm::perspective(glm::radians(camera.Zoom),
                                   float(renderer.width()) / float(renderer.height()),
                                   0.05f, 260.0f);
        sp.time = float(now);
        sp.fade = g_app.fadeIn * g_app.fadeIn;

        // 越暗的地方暗角越紧 -> 用最近灯管的亮度粗略估计"附近有没有光"
        {
            float nearest = 1e9f;
            for (const Lamp& lp : layout.lamps) {
                nearest = std::min(nearest, glm::length(lp.pos - camera.Position));
            }
            const float darkness = std::clamp((nearest - 3.0f) / 14.0f, 0.0f, 1.0f);
            sp.vignette = 1.00f + 0.80f * darkness;
            sp.exposure = 0.98f - 0.10f * darkness;
        }

        renderer.renderFrame(sp, g_app.watcherPos, g_app.watcherAlpha, 1.0f);

        HudInfo hud;
        hud.fps = fpsSmoothed;
        hud.camPos = camera.Position;
        hud.yaw = camera.Yaw;
        hud.pitch = camera.Pitch;
        hud.seed = layout.seed;
        hud.lamps = int(layout.lamps.size());
        renderer.drawHud(hud);

        // ---- 标题栏周期刷新 (FPS + 相机坐标) ----
        if (now - lastTitleUpdate > 0.25) {
            lastTitleUpdate = now;
            std::snprintf(title, sizeof(title),
                          "Backrooms Level 0  |  FPS %.1f  |  XYZ (%.2f, %.2f, %.2f)  |  SEED %u",
                          double(fpsSmoothed), double(camera.Position.x),
                          double(camera.Position.y), double(camera.Position.z),
                          layout.seed);
            glfwSetWindowTitle(window, title);
        }

        glfwSwapBuffers(window);
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}