#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <numeric>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "FontData.h"
#include "PathUtil.h"

namespace br {

namespace {

constexpr float kLampRange  = 13.5f;
constexpr float kLampEnergy = 3.10f;
const glm::vec3 kLampColor(1.000f, 0.952f, 0.815f);

constexpr int   kDustCount  = 1100;
constexpr float kDustBox    = 34.0f;

inline float wrapf(float v, float s)
{
    return v - s * std::floor(v / s);
}

// BMP 落盘 (24 位, 自底向上, 与 glReadPixels 的行序一致)
bool writeBmp24(const std::string& path, int w, int h, const unsigned char* bgra)
{
    if (w <= 0 || h <= 0 || bgra == nullptr) return false;
    const int rowBytes = w * 3;
    const int pad = (4 - (rowBytes % 4)) % 4;
    const int dataSize = (rowBytes + pad) * h;
    const int fileSize = 54 + dataSize;

    std::vector<unsigned char> buf(size_t(fileSize), 0);
    buf[0] = 'B'; buf[1] = 'M';
    std::memcpy(&buf[2], &fileSize, 4);
    const int offset = 54;
    std::memcpy(&buf[10], &offset, 4);
    const int hdrSize = 40;
    std::memcpy(&buf[14], &hdrSize, 4);
    std::memcpy(&buf[18], &w, 4);
    std::memcpy(&buf[22], &h, 4);
    const short planes = 1, bpp = 24;
    std::memcpy(&buf[26], &planes, 2);
    std::memcpy(&buf[28], &bpp, 2);
    std::memcpy(&buf[34], &dataSize, 4);
    const int ppm = 2835;
    std::memcpy(&buf[38], &ppm, 4);
    std::memcpy(&buf[42], &ppm, 4);

    unsigned char* dst = buf.data() + 54;
    for (int y = 0; y < h; ++y) {
        const unsigned char* src = bgra + size_t(y) * size_t(w) * 4;
        unsigned char* row = dst + size_t(y) * size_t(rowBytes + pad);
        for (int x = 0; x < w; ++x) {
            row[x * 3 + 0] = src[x * 4 + 0];
            row[x * 3 + 1] = src[x * 4 + 1];
            row[x * 3 + 2] = src[x * 4 + 2];
        }
    }

    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(buf.data()), std::streamsize(buf.size()));
    return bool(f);
}

}  // namespace

// ---------------------------------------------------------------------------
// 小工具
// ---------------------------------------------------------------------------
void Renderer::Batch2D::upload(const std::vector<glm::vec2>& v, bool dynamic)
{
    if (vao == 0) {
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), (void*)0);
    }
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(glm::vec2)), v.data(),
                 dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
    count = GLsizei(v.size());
}

void Renderer::Batch2D::destroy()
{
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = vbo = 0;
    count = 0;
}

void Renderer::GpuMesh::upload(const MeshData& m)
{
    if (vao == 0) {
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glGenBuffers(1, &ebo);
    }
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(m.verts.size() * sizeof(Vertex)),
                 m.verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(m.idx.size() * sizeof(uint32_t)),
                 m.idx.data(), GL_STATIC_DRAW);

    const GLsizei stride = GLsizei(sizeof(Vertex));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, uv));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, mat));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, param));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(Vertex, ao));

    count = GLsizei(m.idx.size());
}

void Renderer::GpuMesh::destroy()
{
    if (ebo) glDeleteBuffers(1, &ebo);
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = vbo = ebo = 0;
    count = 0;
}

// ---------------------------------------------------------------------------
Renderer::Renderer() = default;

Renderer::~Renderer()
{
    world_.destroy();
    watcher_.destroy();
    mapCells_.destroy();
    mapLamps_.destroy();
    mapDynamic_.destroy();
    hudRects_.destroy();
    destroyFramebuffers();
    if (textVbo_) glDeleteBuffers(1, &textVbo_);
    if (textVao_) glDeleteVertexArrays(1, &textVao_);
    if (dustVbo_) glDeleteBuffers(1, &dustVbo_);
    if (dustVao_) glDeleteVertexArrays(1, &dustVao_);
    if (fontTex_) glDeleteTextures(1, &fontTex_);
    if (fullscreenVbo_) glDeleteBuffers(1, &fullscreenVbo_);
    if (fullscreenVao_) glDeleteVertexArrays(1, &fullscreenVao_);
    delete shScene_;
    delete shBright_;
    delete shBlur_;
    delete shComposite_;
    delete shOverlay_;
    delete shText_;
    delete shWatcher_;
    delete shDust_;
}

void Renderer::init(const Layout& L)
{
    shScene_     = new Shader(requireResource("shaders/scene.vert").c_str(),
                              requireResource("shaders/scene.frag").c_str());
    shBright_    = new Shader(requireResource("shaders/fullscreen.vert").c_str(),
                              requireResource("shaders/bright.frag").c_str());
    shBlur_      = new Shader(requireResource("shaders/fullscreen.vert").c_str(),
                              requireResource("shaders/blur.frag").c_str());
    shComposite_ = new Shader(requireResource("shaders/fullscreen.vert").c_str(),
                              requireResource("shaders/composite.frag").c_str());
    shOverlay_   = new Shader(requireResource("shaders/overlay2d.vert").c_str(),
                              requireResource("shaders/overlay2d.frag").c_str());
    shText_      = new Shader(requireResource("shaders/text.vert").c_str(),
                              requireResource("shaders/text.frag").c_str());
    shWatcher_   = new Shader(requireResource("shaders/watcher.vert").c_str(),
                              requireResource("shaders/watcher.frag").c_str());
    shDust_      = new Shader(requireResource("shaders/dust.vert").c_str(),
                              requireResource("shaders/dust.frag").c_str());

    // 全屏四边形
    {
        const float quad[] = {-1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f};
        glGenVertexArrays(1, &fullscreenVao_);
        glGenBuffers(1, &fullscreenVbo_);
        glBindVertexArray(fullscreenVao_);
        glBindBuffer(GL_ARRAY_BUFFER, fullscreenVbo_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    }

    buildTextures();

    // 光源 uniform 位置一次性查询
    for (int i = 0; i < kMaxLights; ++i) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "uLightPos[%d]", i);    locLightPos_[i]    = glGetUniformLocation(shScene_->ID, buf);
        std::snprintf(buf, sizeof(buf), "uLightColor[%d]", i);  locLightColor_[i]  = glGetUniformLocation(shScene_->ID, buf);
        std::snprintf(buf, sizeof(buf), "uLightRange[%d]", i);  locLightRange_[i]  = glGetUniformLocation(shScene_->ID, buf);
        std::snprintf(buf, sizeof(buf), "uLightEnergy[%d]", i); locLightEnergy_[i] = glGetUniformLocation(shScene_->ID, buf);
    }
    locLampGlow_ = glGetUniformLocation(shScene_->ID, "uLampGlow");

    setLayout(L);
    createFramebuffers();
}

void Renderer::setLayout(const Layout& L)
{
    layout_ = &L;

    MeshData world;
    buildWorldMesh(L, world);
    world_.upload(world);
    std::printf("[mesh] 世界: %zu 顶点 / %zu 三角形\n", world.verts.size(),
                world.idx.size() / 3);

    MeshData watcher;
    buildWatcherMesh(watcher);
    watcher_.upload(watcher);

    // 浮尘
    if (dustVao_ == 0) {
        glGenVertexArrays(1, &dustVao_);
        glGenBuffers(1, &dustVbo_);
        glBindVertexArray(dustVao_);
        glBindBuffer(GL_ARRAY_BUFFER, dustVbo_);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(kDustCount) * 4 * sizeof(float),
                     nullptr, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                              (void*)(3 * sizeof(float)));
    }
    dustBase_.resize(kDustCount);
    dustSeed_.resize(kDustCount);
    {
        unsigned s = 20260101u;
        auto rnd = [&s]() {
            s = s * 1664525u + 1013904223u;
            return float((s >> 8) & 0xFFFFu) / 65535.0f;
        };
        for (int i = 0; i < kDustCount; ++i) {
            dustBase_[i] = glm::vec3(rnd() * kDustBox, rnd(), rnd() * kDustBox);
            dustSeed_[i] = 0.45f + rnd() * 0.9f;
        }
    }
    dustCount_ = kDustCount;

    buildMinimap();
}

void Renderer::resize(int w, int h)
{
    if (w <= 0 || h <= 0) return;
    width_ = w;
    height_ = h;
    createFramebuffers();
    if (layout_) buildMinimap();
}

// ---------------------------------------------------------------------------
// 字体纹理: 由 FontData.h 的点阵直接展开成 128x48 的 R8 纹理, 无外部字体文件
// ---------------------------------------------------------------------------
void Renderer::buildTextures()
{
    const int cols = 16, rows = 6, cell = 8;
    const int tw = cols * cell, th = rows * cell;
    std::vector<unsigned char> px(size_t(tw) * th, 0);

    for (int g = 0; g <= hudfont::kLastChar - hudfont::kFirstChar; ++g) {
        const int cx = (g % cols) * cell;
        const int cy = (g / cols) * cell;
        for (int r = 0; r < hudfont::kGlyphH; ++r) {
            const unsigned char bits = hudfont::kGlyphs[g][r];
            for (int c = 0; c < hudfont::kGlyphW; ++c) {
                if (bits & (1u << (hudfont::kGlyphW - 1 - c))) {
                    px[size_t(cy + r) * tw + (cx + 1 + c)] = 255;
                }
            }
        }
    }

    glGenTextures(1, &fontTex_);
    glBindTexture(GL_TEXTURE_2D, fontTex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, tw, th, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void Renderer::createFramebuffers()
{
    destroyFramebuffers();

    glGenFramebuffers(1, &fboScene_);
    glBindFramebuffer(GL_FRAMEBUFFER, fboScene_);
    glGenTextures(1, &texScene_);
    glBindTexture(GL_TEXTURE_2D, texScene_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width_, height_, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texScene_, 0);

    glGenRenderbuffers(1, &rboDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, rboDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width_, height_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rboDepth_);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        // 极端情况下 (驱动不支持 16F) 退回 8 位
        glBindTexture(GL_TEXTURE_2D, texScene_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width_, height_, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texScene_, 0);
    }

    bloomW_ = std::max(1, width_ / 2);
    bloomH_ = std::max(1, height_ / 2);

    auto makeBloom = [&](GLuint& fbo, GLuint& tex) {
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, bloomW_, bloomH_, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    };
    makeBloom(fboBloomA_, texBloomA_);
    makeBloom(fboBloomB_, texBloomB_);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::destroyFramebuffers()
{
    if (texScene_) glDeleteTextures(1, &texScene_);
    if (rboDepth_) glDeleteRenderbuffers(1, &rboDepth_);
    if (fboScene_) glDeleteFramebuffers(1, &fboScene_);
    if (texBloomA_) glDeleteTextures(1, &texBloomA_);
    if (texBloomB_) glDeleteTextures(1, &texBloomB_);
    if (fboBloomA_) glDeleteFramebuffers(1, &fboBloomA_);
    if (fboBloomB_) glDeleteFramebuffers(1, &fboBloomB_);
    texScene_ = texBloomA_ = texBloomB_ = 0;
    rboDepth_ = fboScene_ = fboBloomA_ = fboBloomB_ = 0;
}

// ---------------------------------------------------------------------------
void Renderer::buildMinimap()
{
    if (!layout_) return;
    const Layout& L = *layout_;
    std::vector<glm::vec2> cells, lamps;
    const float cellPx = 1.0f;   // 以"格"为单位, 绘制时统一缩放
    for (int j = 0; j < L.H; ++j) {
        for (int i = 0; i < L.W; ++i) {
            if (!L.isOpen(i, j)) continue;
            pushRect(cells, float(i) * cellPx, float(j) * cellPx,
                     cellPx * 0.94f, cellPx * 0.94f);
        }
    }
    for (const Lamp& lp : L.lamps) {
        pushRect(lamps, float(lp.cellI) + 0.36f, float(lp.cellJ) + 0.36f, 0.28f, 0.28f);
    }
    mapCells_.upload(cells, false);
    mapLamps_.upload(lamps, false);
}

void Renderer::pushRect(std::vector<glm::vec2>& out, float x, float y, float w, float h) const
{
    out.push_back({x, y});
    out.push_back({x + w, y});
    out.push_back({x + w, y + h});
    out.push_back({x, y});
    out.push_back({x + w, y + h});
    out.push_back({x, y + h});
}

// ---------------------------------------------------------------------------
float Renderer::lampBrightness(const Lamp& lp, float t)
{
    // 1) 轻柔的呼吸式波动
    float base = 0.93f + 0.07f * std::sin(t * 1.65f + lp.phase);

    // 2) 偶发"接触不良": 每盏灯各自约 22 秒一次, 时长约 1.2 秒, 平滑起落
    const float cyc = std::fmod(t * 0.045f + lp.seed, 1.0f);
    if (cyc < 0.055f) {
        const float u = cyc / 0.055f;
        const float d = std::sin(u * 3.14159265f);
        base *= 1.0f - 0.80f * d * d;
    }

    // 3) 全局配电不稳: 约 90 秒一次整体压降, 4 秒内缓慢回升
    const float g = std::fmod(t * 0.0111f, 1.0f);
    if (g < 0.045f) {
        const float u = g / 0.045f;
        base *= 1.0f - 0.34f * std::sin(u * 3.14159265f);
    }

    return std::clamp(base, 0.0f, 1.0f);
}

void Renderer::uploadLights(const glm::vec3& camPos, float t)
{
    lightCount_ = 0;
    for (int i = 0; i < kMaxLamps; ++i) lampGlow_[i] = 0.0f;
    if (!layout_) return;

    const Layout& L = *layout_;
    const int n = std::min<int>(int(L.lamps.size()), kMaxLamps);

    struct Cand { float d2; int idx; float b; };
    std::vector<Cand> cand;
    cand.reserve(size_t(n));

    for (int i = 0; i < n; ++i) {
        const Lamp& lp = L.lamps[size_t(i)];
        const float b = lampBrightness(lp, t);
        lampGlow_[i] = b;
        const glm::vec3 d = lp.pos - camPos;
        cand.push_back({glm::dot(d, d), i, b});
    }
    std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });

    for (const Cand& c : cand) {
        if (lightCount_ >= kMaxLights) break;
        if (c.b < 0.03f) continue;
        if (c.d2 > 42.0f * 42.0f) continue;
        lightPos_[lightCount_] = L.lamps[size_t(c.idx)].pos;
        lightColor_[lightCount_] = kLampColor;
        lightRange_[lightCount_] = kLampRange;
        lightEnergy_[lightCount_] = kLampEnergy * c.b;
        lightCount_++;
    }
}

// ---------------------------------------------------------------------------
void Renderer::drawFullscreenQuad()
{
    glBindVertexArray(fullscreenVao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Renderer::renderFrame(const SceneParams& sp,
                           const glm::vec3& watcherPos,
                           float watcherAlpha,
                           float watcherScale)
{
    // ---------- 1. 场景渲染到浮点帧缓冲 ----------
    glBindFramebuffer(GL_FRAMEBUFFER, fboScene_);
    glViewport(0, 0, width_, height_);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glDisable(GL_BLEND);
    glClearColor(sp.fogColor.r, sp.fogColor.g, sp.fogColor.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    uploadLights(sp.camPos, sp.time);

    shScene_->use();
    shScene_->setMat4("uProj", sp.proj);
    shScene_->setMat4("uView", sp.view);
    shScene_->setVec3("uCamPos", sp.camPos);
    shScene_->setVec3("uFogColor", sp.fogColor);
    shScene_->setFloat("uFogDensity", sp.fogDensity);
    shScene_->setVec3("uAmbient", sp.ambient);
    shScene_->setFloat("uTime", sp.time);
    shScene_->setInt("uLightCount", lightCount_);
    for (int i = 0; i < lightCount_; ++i) {
        glUniform3fv(locLightPos_[i], 1, glm::value_ptr(lightPos_[i]));
        glUniform3fv(locLightColor_[i], 1, glm::value_ptr(lightColor_[i]));
        glUniform1f(locLightRange_[i], lightRange_[i]);
        glUniform1f(locLightEnergy_[i], lightEnergy_[i]);
    }
    glUniform1fv(locLampGlow_, kMaxLamps, lampGlow_);

    glBindVertexArray(world_.vao);
    glDrawElements(GL_TRIANGLES, world_.count, GL_UNSIGNED_INT, nullptr);

    // ---------- 2. 注视者剪影 ----------
    if (watcherAlpha > 0.004f) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        shWatcher_->use();
        shWatcher_->setMat4("uProj", sp.proj);
        shWatcher_->setMat4("uView", sp.view);
        shWatcher_->setVec3("uOrigin", watcherPos);
        shWatcher_->setFloat("uSway", 0.10f * std::sin(sp.time * 0.21f));
        shWatcher_->setFloat("uScale", watcherScale);
        shWatcher_->setVec3("uCamPos", sp.camPos);
        shWatcher_->setVec3("uFogColor", sp.fogColor);
        shWatcher_->setFloat("uFogDensity", sp.fogDensity);
        shWatcher_->setFloat("uAlpha", watcherAlpha);
        glBindVertexArray(watcher_.vao);
        glDrawElements(GL_TRIANGLES, watcher_.count, GL_UNSIGNED_INT, nullptr);
        glDisable(GL_BLEND);
    }

    // ---------- 3. 浮尘 ----------
    if (dustCount_ > 0) {
        std::vector<float> buf(size_t(dustCount_) * 4);
        const float floorY = layout_ ? layout_->floorHeight(sp.camPos.x) : 0.0f;
        for (int i = 0; i < dustCount_; ++i) {
            const glm::vec3& b = dustBase_[size_t(i)];
            const float x = wrapf(b.x - sp.camPos.x, kDustBox) + sp.camPos.x - kDustBox * 0.5f;
            const float z = wrapf(b.z - sp.camPos.z, kDustBox) + sp.camPos.z - kDustBox * 0.5f;
            const float drift = 0.16f * std::sin(sp.time * 0.35f + float(i) * 1.7f);
            const float y = floorY + 0.18f + b.y * 2.55f + drift * 0.35f;
            buf[size_t(i) * 4 + 0] = x;
            buf[size_t(i) * 4 + 1] = y;
            buf[size_t(i) * 4 + 2] = z;
            buf[size_t(i) * 4 + 3] = dustSeed_[size_t(i)];
        }
        glBindVertexArray(dustVao_);
        glBindBuffer(GL_ARRAY_BUFFER, dustVbo_);
        glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(buf.size() * sizeof(float)), buf.data());

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);      // 叠加
        glDepthMask(GL_FALSE);
        shDust_->use();
        shDust_->setMat4("uProj", sp.proj);
        shDust_->setMat4("uView", sp.view);
        shDust_->setFloat("uPointScale", float(height_) / 900.0f);
        shDust_->setVec3("uColor", glm::vec3(0.85f, 0.80f, 0.60f));
        shDust_->setFloat("uTime", sp.time);
        glDrawArrays(GL_POINTS, 0, dustCount_);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    // ---------- 4. 泛光 ----------
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, fboBloomA_);
    glViewport(0, 0, bloomW_, bloomH_);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    shBright_->use();
    shBright_->setInt("uScene", 0);
    shBright_->setFloat("uThreshold", 0.92f);
    shBright_->setFloat("uKnee", 0.62f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texScene_);
    drawFullscreenQuad();

    glBindFramebuffer(GL_FRAMEBUFFER, fboBloomB_);
    glClear(GL_COLOR_BUFFER_BIT);
    shBlur_->use();
    shBlur_->setInt("uTex", 0);
    shBlur_->setVec2("uDir", glm::vec2(1.35f / float(bloomW_), 0.0f));
    glBindTexture(GL_TEXTURE_2D, texBloomA_);
    drawFullscreenQuad();

    glBindFramebuffer(GL_FRAMEBUFFER, fboBloomA_);
    glClear(GL_COLOR_BUFFER_BIT);
    shBlur_->use();
    shBlur_->setVec2("uDir", glm::vec2(0.0f, 1.35f / float(bloomH_)));
    glBindTexture(GL_TEXTURE_2D, texBloomB_);
    drawFullscreenQuad();

    // ---------- 5. 合成 ----------
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    glDisable(GL_DEPTH_TEST);
    shComposite_->use();
    shComposite_->setInt("uScene", 0);
    shComposite_->setInt("uBloom", 1);
    shComposite_->setVec2("uResolution", glm::vec2(float(width_), float(height_)));
    shComposite_->setFloat("uTime", sp.time);
    shComposite_->setFloat("uBloomStrength", sp.bloomStrength);
    shComposite_->setFloat("uExposure", sp.exposure);
    shComposite_->setFloat("uVignette", sp.vignette);
    shComposite_->setFloat("uGrain", 0.035f);
    shComposite_->setFloat("uAberration", 0.0055f);
    shComposite_->setFloat("uPulse", 0.012f * std::sin(sp.time * 0.43f));
    shComposite_->setFloat("uFade", sp.fade);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texScene_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, texBloomA_);
    glActiveTexture(GL_TEXTURE0);
    drawFullscreenQuad();
}

// ---------------------------------------------------------------------------
void Renderer::drawText(const std::string& s, float x, float y, float scale,
                        const glm::vec4& color)
{
    struct V { glm::vec2 p, uv; };
    std::vector<V> vs;
    vs.reserve(s.size() * 6);

    const float gw = float(hudfont::kGlyphW) * scale;
    const float gh = float(hudfont::kGlyphH) * scale;
    const float adv = (float(hudfont::kGlyphW) + 1.0f) * scale;

    float cx = x;
    const float texW = 16.0f * 8.0f, texH = 6.0f * 8.0f;

    for (char ch : s) {
        int code = static_cast<unsigned char>(ch);
        if (code < hudfont::kFirstChar || code > hudfont::kLastChar) code = ' ';
        const int g = code - hudfont::kFirstChar;
        const int col = g % 16, row = g / 16;
        const float u0 = (float(col) * 8.0f + 1.0f) / texW;
        const float u1 = u0 + float(hudfont::kGlyphW) / texW;
        const float v0 = (float(row) * 8.0f) / texH;
        const float v1 = v0 + float(hudfont::kGlyphH) / texH;

        auto push = [&](float px, float py, float uu, float vv) {
            vs.push_back({glm::vec2(px, py), glm::vec2(uu, vv)});
        };
        push(cx, y, u0, v0);
        push(cx + gw, y, u1, v0);
        push(cx + gw, y + gh, u1, v1);
        push(cx, y, u0, v0);
        push(cx + gw, y + gh, u1, v1);
        push(cx, y + gh, u0, v1);

        cx += adv;
    }

    // 上传到流式 VBO (位置 + UV 交错)
    if (textVao_ == 0) {
        glGenVertexArrays(1, &textVao_);
        glGenBuffers(1, &textVbo_);
        glBindVertexArray(textVao_);
        glBindBuffer(GL_ARRAY_BUFFER, textVbo_);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, uv));
    }
    glBindVertexArray(textVao_);
    glBindBuffer(GL_ARRAY_BUFFER, textVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(vs.size() * sizeof(V)), vs.data(), GL_STREAM_DRAW);

    shText_->use();
    shText_->setInt("uFont", 0);
    shText_->setVec3("uColor", glm::vec3(color));
    shText_->setFloat("uAlpha", color.a);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fontTex_);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(vs.size()));
}

void Renderer::drawHud(const HudInfo& info)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const glm::mat4 proj = glm::ortho(0.0f, float(width_), float(height_), 0.0f, -1.0f, 1.0f);

    auto beginOverlay = [&]() {
        shOverlay_->use();
        shOverlay_->setMat4("uProj", proj);
    };

    // ---- 左上信息面板底衬 ----
    {
        std::vector<glm::vec2> rects;
        pushRect(rects, 14.0f, 14.0f, 430.0f, 92.0f);
        hudRects_.upload(rects, true);
        beginOverlay();
        shOverlay_->setVec4("uColor", glm::vec4(0.02f, 0.02f, 0.016f, 0.42f));
        glBindVertexArray(hudRects_.vao);
        glDrawArrays(GL_TRIANGLES, 0, hudRects_.count);
    }

    // ---- 小地图 ----
    if (info.showMap && layout_) {
        const Layout& L = *layout_;
        const float mapSize = 232.0f;
        const float pad = 18.0f;
        const float mx = float(width_) - mapSize - pad;
        const float my = pad;
        const float cellPx = mapSize / float(L.W);

        std::vector<glm::vec2> bg, border;
        pushRect(bg, mx - 8.0f, my - 8.0f, mapSize + 16.0f, mapSize + 16.0f);
        hudRects_.upload(bg, true);
        beginOverlay();
        shOverlay_->setVec4("uColor", glm::vec4(0.015f, 0.015f, 0.012f, 0.55f));
        glBindVertexArray(hudRects_.vao);
        glDrawArrays(GL_TRIANGLES, 0, hudRects_.count);

        // 通路: 直接把"格坐标"映射到屏幕像素, 再用屏幕正交投影转 NDC
        {
            const glm::mat4 S = glm::scale(glm::mat4(1.0f), glm::vec3(cellPx, cellPx, 1.0f));
            const glm::mat4 T = glm::translate(glm::mat4(1.0f), glm::vec3(mx, my, 0.0f));
            const glm::mat4 mvp = proj * T * S;

            beginOverlay();
            shOverlay_->setMat4("uProj", mvp);
            shOverlay_->setVec4("uColor", glm::vec4(0.62f, 0.58f, 0.38f, 0.55f));
            glBindVertexArray(mapCells_.vao);
            glDrawArrays(GL_TRIANGLES, 0, mapCells_.count);

            shOverlay_->setVec4("uColor", glm::vec4(1.00f, 0.95f, 0.65f, 0.95f));
            glBindVertexArray(mapLamps_.vao);
            glDrawArrays(GL_TRIANGLES, 0, mapLamps_.count);
        }

        // 边框
        beginOverlay();
        shOverlay_->setMat4("uProj", proj);
        shOverlay_->setVec4("uColor", glm::vec4(0.55f, 0.50f, 0.32f, 0.65f));
        pushRect(border, mx - 8.0f, my - 8.0f, mapSize + 16.0f, 1.5f);
        pushRect(border, mx - 8.0f, my + mapSize + 6.5f, mapSize + 16.0f, 1.5f);
        pushRect(border, mx - 8.0f, my - 8.0f, 1.5f, mapSize + 16.0f);
        pushRect(border, mx + mapSize + 6.5f, my - 8.0f, 1.5f, mapSize + 16.0f);
        hudRects_.upload(border, true);
        glBindVertexArray(hudRects_.vao);
        glDrawArrays(GL_TRIANGLES, 0, hudRects_.count);

        // 玩家标记 (三角形, 朝向与相机一致)
        {
            const float px = mx + (info.camPos.x / L.cellSize) * cellPx;
            const float py = my + (info.camPos.z / L.cellSize) * cellPx;
            const float rad = glm::radians(info.yaw);
            const glm::vec2 dir(std::cos(rad), std::sin(rad));
            const glm::vec2 perp(-dir.y, dir.x);
            std::vector<glm::vec2> tri;
            const glm::vec2 a = glm::vec2(px, py) + dir * 7.5f;
            const glm::vec2 b = glm::vec2(px, py) - dir * 4.5f + perp * 4.6f;
            const glm::vec2 c = glm::vec2(px, py) - dir * 4.5f - perp * 4.6f;
            tri.push_back(a); tri.push_back(b); tri.push_back(c);
            mapDynamic_.upload(tri, true);
            beginOverlay();
            shOverlay_->setVec4("uColor", glm::vec4(0.95f, 0.30f, 0.22f, 0.95f));
            glBindVertexArray(mapDynamic_.vao);
            glDrawArrays(GL_TRIANGLES, 0, mapDynamic_.count);
        }
    }

    // ---- 文字 ----
    shText_->use();
    shText_->setMat4("uProj", proj);

    char line[256];
    const glm::vec4 cTitle(0.93f, 0.87f, 0.58f, 0.95f);
    const glm::vec4 cBody(0.80f, 0.78f, 0.62f, 0.88f);

    drawText("BACKROOMS  LEVEL 0", 26.0f, 26.0f, 2.4f, cTitle);

    std::snprintf(line, sizeof(line), "FPS %5.1f   POS %.2f %.2f %.2f",
                  double(info.fps), double(info.camPos.x), double(info.camPos.y),
                  double(info.camPos.z));
    drawText(line, 26.0f, 50.0f, 1.9f, cBody);

    std::snprintf(line, sizeof(line), "SEED %u   LAMPS %d   YAW %.0f   PITCH %.0f",
                  info.seed, info.lamps, double(info.yaw), double(info.pitch));
    drawText(line, 26.0f, 68.0f, 1.9f, cBody);

    const glm::vec4 cHint(0.62f, 0.60f, 0.45f, 0.75f);
    drawText("WASD MOVE   MOUSE LOOK   SHIFT RUN   F2 REGEN   F12 SHOT   ESC EXIT",
             26.0f, float(height_) - 30.0f, 1.7f, cHint);

    glDisable(GL_BLEND);
}

// ---------------------------------------------------------------------------
bool Renderer::saveScreenshot(const std::string& path) const
{
    std::vector<unsigned char> px(size_t(width_) * size_t(height_) * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width_, height_, GL_BGRA, GL_UNSIGNED_BYTE, px.data());
    return writeBmp24(path, width_, height_, px.data());
}

}  // namespace br