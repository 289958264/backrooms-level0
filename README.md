# Backrooms Level 0 —— 第一视角低恐后室

> 计算机图形图像处理 · 上机作业
> 纯 C++ / OpenGL 3.3 core 实现，全部场景几何与纹理在运行时由代码生成。
>
> 仓库：<https://github.com/289958264/backrooms-level0>

![长走廊](docs/screenshots/01_长走廊_有顶灯与纵深.png)

## 1. 这是什么

一个第一人称、每次启动都随机生成布局的后室（Backrooms Level 0）场景。
黄壁纸、潮湿地毯、渗水的吊顶、嗡嗡作响的荧光灯、被雾吞没的走廊尽头——
在满足全部硬性约束的前提下，额外做了一层克制的"低恐"氛围。

## 2. 依赖

| 组件 | 说明 |
| --- | --- |
| OpenGL 3.3 core | 只用 C++ 版本 OpenGL，无任何游戏引擎 / 渲染框架 |
| GLAD | 随仓库提供（`third_party/glad`，已生成好的加载器） |
| GLFW 3.4 | 随仓库提供源码（`third_party/glfw`），构建时直接编译 |
| GLM 0.9.8.5 | 随仓库提供头文件（`third_party/glm`） |

不需要 CMake 也能构建（见下）。

## 3. 构建

### 方式 A：MinGW-w64（无需 CMake）

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build_mingw.ps1
.\build_mingw\backrooms.exe
```

### 方式 B：Visual Studio 2022 + CMake

```bat
scripts\build_windows.bat
build\bin\Release\backrooms.exe
```

CMake 会在构建完成后自动把 `shaders/` 复制到可执行文件目录；
程序启动时从磁盘读取 `.vert` / `.frag` 并编译（缺失会给出明确报错）。

## 4. 操作

| 按键 | 功能 |
| --- | --- |
| `W` `A` `S` `D` | 移动 |
| 鼠标 | 视角 |
| `Shift` | 疾走 |
| `F2` | 换一个随机种子重新生成布局 |
| `F12` | 保存 BMP 截图到当前目录 |
| `Esc` | 退出 |

窗口标题栏与画面左上角都会周期刷新 **FPS** 与 **相机坐标 (x, y, z)**；
画面右上角是**俯视小地图**（通路、灯管、玩家朝向）。

### 命令行参数

```text
backrooms.exe [--seed N] [--width W] [--height H] [--shots DIR] [--keep-open]
```

`--shots DIR` 会让程序自动巡游 8 个代表性机位并各存一张 BMP（用于生成报告截图），
拍完直接退出。`--seed` 固定种子即可复现同一张地图。

## 5. 硬性约束对照

| 约束 | 实现位置 |
| --- | --- |
| 仅 C++ OpenGL，禁引擎/框架/加载库 | 全工程无第三方渲染依赖，只有 GLAD+GLFW+GLM |
| `.vert`/`.frag` 独立文件，运行时读盘编译 | `shaders/*`、`src/Shader.h`、`Renderer::init` |
| 几何全部代码生成，无外部模型/贴图/音频 | `src/Layout.cpp`、`src/MeshBuilder.cpp` |
| 墙纸/地毯/吊顶/灯管纹理运行时算法生成 | `shaders/scene.frag`（周期函数 + 值噪声 + 哈希） |
| 每次启动随机布局，含上下坡、平地、≥6 走廊、多转角、≥1 分支 | `Layout::generateLayout` + 启动自检 |
| 空间连通可走通，不掉地/不穿顶/不进几何体内部 | 迷宫从生成树扩展，外圈恒封闭；碰撞用圆-格 AABB |
| 第一人称 + WASD | `src/main.cpp` |
| 碰撞/边界约束 | `circleHitsSolid` / `resolveMove` |
| 雾（线性或指数） | `scene.frag` 指数平方雾 + 高度加成 |
| ≥2 点光源，与荧光灯位置对应，按距离衰减 | `Renderer::uploadLights` + `scene.frag` 光照循环 |
| FPS + 相机坐标周期刷新 | 标题栏 0.25 s 刷新 + 左上 HUD |
| 右上角俯视小地图 | `Renderer::drawHud` |
| 禁止全屏强闪 / 血腥肢体 | 灯光只有缓慢压降；剪影无五官无肢体 |

## 6. 目录

```text
backrooms/
├─ CMakeLists.txt
├─ scripts/            构建脚本（MinGW / VS）
├─ shaders/            独立着色器文件
├─ src/                工程源码
│   ├─ main.cpp        主循环、输入、碰撞、取景拍照
│   ├─ Layout.*        随机布局生成 + 自检
│   ├─ MeshBuilder.*   顶点数据生成（含烘焙 AO）
│   ├─ Renderer.*      GL 资源、光照、泛光、后处理、HUD、小地图
│   ├─ PathUtil.*      资源路径解析
│   ├─ Shader.h        课程提供的着色器封装
│   ├─ Camera.h        课程提供的相机
│   └─ FontData.h      HUD 点阵字体（由 tools/fontgen.py 生成）
├─ tools/              fontgen.py 等生成工具
├─ third_party/        glad / glfw / glm
└─ docs/               项目说明与截图
```

## 7. 更多说明

设计意图、每项低恐元素的用意、以及 10 张不同区域与光照条件的截图，
见 [`docs/项目说明.md`](docs/项目说明.md)（同内容另有 Word 版 `docs/上机报告.docx`）。