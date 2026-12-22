# DSP-Image-Processor

《数字信号与图像处理》课程大作业，使用 Qt 6 (Qt Quick / QML) 和 C++17 编写的桌面端图像处理工具。所有图像处理算法均基于标准 C++ 自行实现，不调用第三方图像处理库。

## 功能计划

### 基础功能
- 构图与变换：裁剪（自由比例 / 固定比例）、90° 旋转、任意角度旋转（反向映射 + 双线性插值）
- 光影与色调：光感、亮度、曝光、对比度（LUT 查表）、RGB 与单通道曲线调整（分段线性 / 三次样条）、直方图统计与均衡化
- 色彩调节：饱和度、色温、色调、HSL 分色调节
- 细节处理：锐化（拉普拉斯 / USM）、平滑（可分离高斯滤波、均值滤波）
- 文字工具：自定义字体、字号、颜色，支持画布拖拽定位和 Alpha 叠加

### 高级功能
- 图像去雾：暗通道先验 + 导向滤波优化透射率
- 可见水印：文字 / 图标水印，支持透明度、位置调整和旋转平铺
- 人脸美颜：人脸区域检测、椭圆/肤色掩码羽化、双边滤波磨皮及美白红润（仅作用于人脸区域）

## 开发环境

- 操作系统：Windows 10 / 11
- 编译器：MSVC / MinGW（支持 C++17）
- 构建工具：CMake 3.20+
- Qt：Qt 6.4+（Core、Gui、Quick、QuickControls2、QuickDialogs2、Concurrent）

## 编译运行

通过命令行传入本地 Qt 路径构建：

```powershell
cmake -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.8.0/msvc2022_64"
cmake --build build
.\build\DSImageProcessor.exe
```

也可以设置环境变量 `CMAKE_PREFIX_PATH`，或在本地配置 `CMakeUserPresets.json`（已在 `.gitignore` 中忽略）。

## 单元测试

```powershell
ctest --test-dir build --output-on-failure
```

`tests/test_core.cpp` 只依赖 `dsp_core`，不依赖 Qt，也可以直接编译运行：

```powershell
g++ -std=c++17 -I src src/core/ImageBuffer.cpp src/core/ColorSpace.cpp tests/test_core.cpp -o test_core.exe
.\test_core.exe
```

## 目录结构

```
├── CMakeLists.txt
├── src/
│   ├── main.cpp
│   ├── core/                    # 纯 C++ 算法代码，不引入 Qt
│   │   ├── ImageBuffer.h/.cpp   # 图像数据结构与边界采样
│   │   ├── ColorSpace.h/.cpp    # RGB 与 HSL / HSV / YCbCr 转换
│   │   ├── basic/               # 裁剪旋转、光影调色、曲线、直方图、滤波
│   │   ├── advanced/            # 去雾、水印、人脸检测与美颜
│   │   └── Pipeline.h/.cpp      # 参数管理与处理管线
│   └── bridge/                  # Qt 桥接层
│       ├── ImageProvider.h/.cpp # 内存图像转 QImage 给 QML 显示
│       ├── AppController.h/.cpp # 界面交互控制、撤销重做、异步任务
│       └── TextRenderer.h/.cpp  # 文字栅格化
├── qml/                         # 界面代码
│   ├── Main.qml
│   ├── components/              # 通用控件
│   └── panels/                  # 各功能面板
├── assets/                      # 图标、字体等资源
└── tests/                       # 算法测试
```

## 开发约定

- `src/core/` 下保持纯标准 C++，不引入 Qt 或 OpenCV 等外部算法库。
- 源码统一使用 UTF-8 编码。
- 预览图像通过 `QQuickImageProvider` 在内存中更新，不写临时文件；耗时算法（去雾、美颜等）放到后台线程执行。
- 各自在功能分支开发，测试通过后再合并到 `main`，不提交 `build/` 等构建产物。

## 分工安排

按功能模块划分，各自负责对应模块的算法、参数接入、界面面板与测试：

| 成员 | 负责模块 | 具体内容 |
| --- | --- | --- |
| 成员 A | 光影、色彩、去雾、管线与通用控件 | 亮度/曝光/对比度 LUT、曲线编辑（`CurvesPanel.qml`）、直方图统计与均衡（`HistogramPanel.qml`）；饱和度/色温/色调、HSL 分色（`ColorWheel.qml`）；暗通道去雾与导向滤波（`DehazePanel.qml`）；`Pipeline::apply()` 串联、预览降采样、撤销/重做栈以及 `CustomSlider` / `CollapsiblePanel` / `CompareView` |
| 成员 B | 几何变换、滤波、文字水印、美颜、主界面 | 自由/定比裁剪（`CropPanel.qml`）、90° 与任意角度旋转；可分离高斯、均值滤波、拉普拉斯/USM 锐化；文字叠加与旋转平铺水印；人脸检测、掩码羽化、双边滤波磨皮与美白（`BeautyPanel.qml`）；`Main.qml` 工具栏切换、画布缩放拖拽与交互层 |

## 当前进度

- [x] 项目工程配置与目录框架
- [x] `ImageBuffer` 与边界处理
- [x] RGB 与 HSL / HSV / YCbCr 转换
- [ ] 裁剪与旋转
- [ ] 光影调色、曲线与直方图均衡
- [ ] 色彩调节与 HSL 分色
- [ ] 锐化与平滑滤波
- [ ] 文字工具与可见水印
- [ ] 图像去雾
- [ ] 人脸检测与局部美颜
