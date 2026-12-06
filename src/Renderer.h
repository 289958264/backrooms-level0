#pragma once
// ---------------------------------------------------------------------------
// Renderer.h -- 全部 OpenGL 资源与渲染管线
//
//   一次 renderFrame 的流程:
//     sceneFBO(浮点) <- 世界几何 + 注视者 + 浮尘
//     -> 亮度提取 -> 高斯横向 -> 高斯纵向 -> 合成(胶片曲线/色散/暗角/颗粒)
//     -> 默认帧缓冲
//   之后 drawHud 再在默认帧缓冲上叠加小地图与文字 (不参与后处理)。
// ---------------------------------------------------------------------------
#include <string>
#include <vector>

#include <glad/glad.h>
#include <glm/glm.hpp>

#include "Layout.h"
#include "MeshBuilder.h"
#include "Shader.h"

namespace br {

constexpr int kMaxLights = 20;   // 参与逐像素计算的点光源上限 (取最近者)
constexpr int kMaxLamps  = 64;   // 灯管总数上限 (自发光索引数组大小)

struct SceneParams {
    glm::vec3 camPos{0.0f};
    glm::mat4 view{1.0f};
    glm::mat4 proj{1.0f};
    float     time         = 0.0f;
    float     fogDensity   = 0.047f;
    glm::vec3 fogColor{0.260f, 0.238f, 0.140f};
    glm::vec3 ambient{0.104f, 0.110f, 0.084f};
    float     exposure     = 0.94f;
    float     bloomStrength= 0.62f;
    float     vignette     = 1.0f;   // 1.0 常态; 越暗越大
    float     fade         = 1.0f;   // 黑场过渡
};

struct HudInfo {
    float     fps    = 0.0f;
    glm::vec3 camPos{0.0f};
    float     yaw    = 0.0f;
    float     pitch  = 0.0f;
    unsigned  seed   = 0;
    int       lamps  = 0;
    bool      showMap = true;
};

class Renderer {
public:
    Renderer();
    ~Renderer();

    void init(const Layout& L);
    void setLayout(const Layout& L);
    void resize(int w, int h);

    // 场景渲染到默认帧缓冲 (含后处理)
    void renderFrame(const SceneParams& sp,
                     const glm::vec3& watcherPos,
                     float watcherAlpha,
                     float watcherScale);

    // 在默认帧缓冲上叠加小地图与 HUD 文字
    void drawHud(const HudInfo& info);

    // 读回默认帧缓冲并写 BMP (glReadPixels 为自底向上, BMP 亦同, 直接落盘)
    bool saveScreenshot(const std::string& path) const;

    int width() const { return width_; }
    int height() const { return height_; }

    // 单盏荧光灯在 t 时刻的亮度系数 (0..1)。慢速波动 + 偶发"接触不良"下陷,
    // 刻意避免任何高频闪烁。
    static float lampBrightness(const Lamp& lp, float t);

private:
    struct Batch2D {
        GLuint vao = 0;
        GLuint vbo = 0;
        GLsizei count = 0;
        void upload(const std::vector<glm::vec2>& v, bool dynamic);
        void destroy();
    };

    struct GpuMesh {
        GLuint vao = 0, vbo = 0, ebo = 0;
        GLsizei count = 0;
        void upload(const MeshData& m);
        void destroy();
    };

    void buildTextures();
    void createFramebuffers();
    void destroyFramebuffers();
    void buildMinimap();
    void uploadLights(const glm::vec3& camPos, float t);

    void drawFullscreenQuad();

    // 文字: 每次调用把整串字的四边形拼进一个流式 VBO
    void drawText(const std::string& s, float x, float y, float scale,
                  const glm::vec4& color);
    void pushRect(std::vector<glm::vec2>& out, float x, float y, float w, float h) const;

    int width_ = 1280;
    int height_ = 720;
    const Layout* layout_ = nullptr;

    Shader* shScene_ = nullptr;
    Shader* shBright_ = nullptr;
    Shader* shBlur_ = nullptr;
    Shader* shComposite_ = nullptr;
    Shader* shOverlay_ = nullptr;
    Shader* shText_ = nullptr;
    Shader* shWatcher_ = nullptr;
    Shader* shDust_ = nullptr;

    GpuMesh  world_;
    GpuMesh  watcher_;
    GLuint   fullscreenVao_ = 0;
    GLuint   fullscreenVbo_ = 0;

    // 浮尘
    GLuint   dustVao_ = 0;
    GLuint   dustVbo_ = 0;
    GLsizei  dustCount_ = 0;
    std::vector<glm::vec3> dustBase_;
    std::vector<float>     dustSeed_;

    // 字体
    GLuint   fontTex_ = 0;
    GLuint   textVao_ = 0;
    GLuint   textVbo_ = 0;

    // 光源 uniform 位置缓存 (避免每帧字符串拼接 + glGetUniformLocation)
    GLint    locLightPos_[kMaxLights] = {0};
    GLint    locLightColor_[kMaxLights] = {0};
    GLint    locLightRange_[kMaxLights] = {0};
    GLint    locLightEnergy_[kMaxLights] = {0};
    GLint    locLampGlow_ = -1;

    // 小地图
    Batch2D  mapCells_;
    Batch2D  mapLamps_;
    Batch2D  mapDynamic_;
    Batch2D  hudRects_;

    // 帧缓冲
    GLuint   fboScene_ = 0, texScene_ = 0, rboDepth_ = 0;
    GLuint   fboBloomA_ = 0, texBloomA_ = 0;
    GLuint   fboBloomB_ = 0, texBloomB_ = 0;
    int      bloomW_ = 0, bloomH_ = 0;

    // 光源缓存
    int    lightCount_ = 0;
    glm::vec3 lightPos_[kMaxLights];
    glm::vec3 lightColor_[kMaxLights];
    float     lightRange_[kMaxLights];
    float     lightEnergy_[kMaxLights];
    float     lampGlow_[kMaxLamps];
};

}  // namespace br