# DSP-Image-Processor

《数字信号与图像处理》课程大作业 —— 基于 **Qt 6 (Qt Quick / QML)** 与 **原生 C++** 开发的桌面端图像处理应用。

> **核心原则：核心算法全自研（零黑盒调库）**。不使用第三方封装好的图像处理滤镜库，所有像素级操作、空间域/频域滤波、色彩空间转换、插值与去雾等算法均由团队手写实现。

## 功能规划

### 基础功能
- **构图与变换**：裁剪（自由/固定比例）、90° 整数倍旋转、任意角度反向映射 + 双线性插值旋转
- **光影与色调**：光感 / 亮度 / 曝光 / 对比度（LUT 加速）、RGB 与单通道曲线调整（分段线性 / 三次样条生成 256 级 LUT）、直方图均衡化
- **色彩调节**：饱和度、色温、色调，HSL 分色调节（色相区间平滑权重衰减）
- **细节处理**：锐化（拉普拉斯 / USM）、平滑（可分离高斯滤波、均值滤波）
- **文字工具**：自定义文字，支持字体、大小、颜色、画布位置拖拽与像素 Alpha 叠加

### 高级功能
- **图像去雾**：暗通道先验（Dark Channel Prior）+ 手写导向滤波（Guided Filter）优化透射率
- **可见水印**：文字 / 图标水印，透明度调节、位置定位、旋转平铺
- **人脸美颜**：人脸检测 + 椭圆 / 肤色权重掩码羽化，双边滤波保边磨皮，美白与红润度曲线；**仅作用于人脸区域**

## 环境要求

| 项 | 要求 |
| --- | --- |
| 操作系统 | Windows 10 / 11 |
| 语言 | C++17 |
| 构建 | CMake 3.20+ |
| 框架 | Qt 6.4+（Core / Gui / Quick / QuickControls2 / QuickDialogs2 / Concurrent） |
| IDE | VS Code（CMake Tools、C/C++ 或 clangd、QML 插件） |

## 构建

```powershell
# 方式一：命令行指定 Qt 路径（不要写死在 CMakeLists.txt 中）
cmake -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.8.0/msvc2022_64"
cmake --build build
# 运行
.\build\DSImageProcessor.exe

# 方式二：环境变量
$env:CMAKE_PREFIX_PATH = "C:/Qt/6.8.0/msvc2022_64"
cmake -B build
cmake --build build
```

> 也可在 Qt Creator / VS Code 中通过本地 `CMakeUserPresets.json` 引入 Qt 路径（该文件已被 `.gitignore` 忽略）。

## 运行测试

```powershell
cmake -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.8.0/msvc2022_64"
cmake --build build
ctest --test-dir build --output-on-failure
```

`tests/test_core.cpp` 仅依赖纯标准 C++ 的 `dsp_core`，不依赖 Qt；也可以直接用编译器单独构建：

```powershell
g++ -std=c++17 -I src src/core/ImageBuffer.cpp src/core/ColorSpace.cpp tests/test_core.cpp -o test_core.exe
.\test_core.exe
```

## 目录结构（三层解耦）

```
├── CMakeLists.txt           # 统一构建配置
├── src/
│   ├── main.cpp             # 程序入口、注册 QML 类型与 ImageProvider
│   ├── core/                # 【纯标准 C++ 算法层】禁止包含任何 Qt 头文件
│   │   ├── ImageBuffer.h/.cpp   # 自研图像数据结构与边界处理
│   │   ├── ColorSpace.h/.cpp    # 自研 RGB <-> HSL / HSV / YCbCr 转换
│   │   ├── basic/               # 几何变换、光影调色、曲线 LUT、直方图、卷积滤波
│   │   ├── advanced/            # 暗通道去雾、可见水印、人脸检测与局部美颜
│   │   └── Pipeline.h/.cpp      # 非破坏性处理管线与参数管理
│   └── bridge/              # 【Qt 桥接层】连接 QML 与 core
│       ├── ImageProvider.h/.cpp   # QQuickImageProvider：内存中 ImageBuffer -> QImage
│       ├── AppController.h/.cpp   # Q_PROPERTY / Q_INVOKABLE，Undo/Redo 与后台线程
│       └── TextRenderer.h/.cpp    # 文字渲染与像素图层合成桥接
├── qml/                     # 【纯 QML 界面层】
│   ├── Main.qml             # 顶栏、左侧工具栏、中间画布、右侧参数面板
│   ├── components/          # 自研通用控件
│   └── panels/              # 各功能交互面板
├── assets/                  # 图标、字体、权重文件
└── tests/                   # core 层单元测试
```

## 编码规范

1. `src/core/` 下必须是纯标准 C++，**不得包含任何 Qt 头文件**，也不得调用 OpenCV 等第三方算法库。
2. 所有源码文件统一 UTF-8 编码；MSVC 下 CMake 已添加 `/utf-8`。
3. 预览图必须通过 `QQuickImageProvider` 在内存中传递，禁止写硬盘临时文件；通过递增版本号 `image://processor/preview?v=12` 触发刷新。
4. 去雾与美颜等计算密集型算法必须通过 `QtConcurrent::run` 在后台线程执行。
5. 每个算法函数头部注明**算法名称、数学公式、边界处理策略与时间复杂度**。
6. 小步原子提交（Conventional Commits），`main` 分支保持可编译；功能开发使用 `feat/xxx` 分支，禁止 `git push -f`。
7. 不提交构建产物（`build/`、`*.exe`、`*.dll`、`*.obj`），暂存时明确指定文件路径，避免盲目的 `git add .`。

## 团队分工

| 成员 | 负责模块 / 目录 | 备注 |
| --- | --- | --- |
| 成员 A | `src/core/basic` + `qml/panels` | 待确认 |
| 成员 B | `src/core/advanced` + `src/bridge` | 待确认 |

## 开发进度

- [x] 项目脚手架：CMake + 三层目录结构
- [x] `ImageBuffer` 数据结构与边界处理
- [x] 色彩空间转换（RGB ↔ HSL / HSV / YCbCr）
- [ ] 构图与变换（裁剪、旋转）
- [ ] 光影与色调（LUT、曲线、直方图均衡）
- [ ] 色彩调节（饱和度、色温、HSL 分色）
- [ ] 细节处理（锐化、平滑）
- [ ] 文字工具与可见水印
- [ ] 暗通道先验去雾 + 导向滤波
- [ ] 人脸检测与局部美颜
