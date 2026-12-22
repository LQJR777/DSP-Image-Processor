# ============================================================================
#  《数字信号与图像处理》期末大作业 —— 统一构建配置
#
#  使用方式（严禁在此文件写死本机绝对路径，Qt 路径通过以下任一方式引入）：
#    1. 环境变量：   $env:CMAKE_PREFIX_PATH = "C:/Qt/6.7.2/msvc2019_64"
#    2. 命令行参数： cmake -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.7.2/msvc2019_64"
#    3. 本地文件：   CMakeUserPresets.json（已被 .gitignore 忽略，不提交）
#    4. Qt 官方 CMake：可在 Qt 开始菜单里直接 "Open CMake Project" 打开本目录
# ============================================================================
cmake_minimum_required(VERSION 3.20)

project(DSImageProcessor
    VERSION 0.1.0
    DESCRIPTION "《数字信号与图像处理》课程大作业：基于 Qt 6 + 原生 C++ 的自研桌面图像处理应用"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 所有源码统一 UTF-8；MSVC 必须加 /utf-8，否则中文注释与界面文字会乱码
if(MSVC)
    add_compile_options(/utf-8 /W3)
endif()

set(CMAKE_AUTOMOC ON)

# ------------------------------------------------------------------ Qt 6 ----
find_package(Qt6 6.4 REQUIRED COMPONENTS
    Core
    Gui
    Quick
    QuickControls2
    QuickDialogs2
    Concurrent
)
qt_standard_project_setup()

# -------------------------------------------------------- core 算法库（纯标准 C++）
# 注意：core 层不链接、不包含任何 Qt 头文件，可单独用 g++/MSVC 编译与测试
add_library(dsp_core STATIC
    src/core/ImageBuffer.h
    src/core/ImageBuffer.cpp
    src/core/ColorSpace.h
    src/core/ColorSpace.cpp
    src/core/Pipeline.h
    src/core/Pipeline.cpp
)
target_include_directories(dsp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(dsp_core PUBLIC cxx_std_17)

# ----------------------------------------------------------- bridge 桥接层 ----
add_library(dsp_bridge STATIC
    src/bridge/ImageProvider.h
    src/bridge/ImageProvider.cpp
    src/bridge/AppController.h
    src/bridge/AppController.cpp
    src/bridge/TextRenderer.h
    src/bridge/TextRenderer.cpp
)
target_include_directories(dsp_bridge PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(dsp_bridge
    PUBLIC
        dsp_core
        Qt6::Core
        Qt6::Gui
        Qt6::Quick
        Qt6::Concurrent
)

# ------------------------------------------------------------- 可执行程序 ----
qt_add_executable(DSImageProcessor
    WIN32
    src/main.cpp
)

qt_add_qml_module(DSImageProcessor
    URI DSImageProcessor
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/components/CustomSlider.qml
        qml/components/ColorWheel.qml
        qml/components/CollapsiblePanel.qml
        qml/components/CompareView.qml
        qml/panels/CropPanel.qml
        qml/panels/HistogramPanel.qml
        qml/panels/CurvesPanel.qml
        qml/panels/BeautyPanel.qml
        qml/panels/DehazePanel.qml
)

target_link_libraries(DSImageProcessor
    PRIVATE
        dsp_bridge
        Qt6::QuickControls2
)

set_target_properties(DSImageProcessor PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE FALSE
)

# ------------------------------------------------------------------ 测试 ----
option(DSP_BUILD_TESTS "Build core unit tests" ON)
if(DSP_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    enable_testing()
    add_subdirectory(tests)
endif()
