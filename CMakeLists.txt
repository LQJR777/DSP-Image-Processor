# Qt 路径请通过环境变量 CMAKE_PREFIX_PATH、命令行参数或本地 CMakeUserPresets.json 指定
cmake_minimum_required(VERSION 3.20)

project(DSImageProcessor
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/utf-8 /W3)
endif()

set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS
    Core
    Gui
    Quick
    QuickControls2
    QuickDialogs2
    Concurrent
)
qt_standard_project_setup()

# 核心算法库（纯 C++，不依赖 Qt）
add_library(dsp_core STATIC
    src/core/ImageBuffer.h
    src/core/ImageBuffer.cpp
    src/core/ColorSpace.h
    src/core/ColorSpace.cpp
    src/core/basic/Geometry.h
    src/core/basic/Geometry.cpp
    src/core/basic/SpatialFilter.h
    src/core/basic/SpatialFilter.cpp
    src/core/basic/Tone.h
    src/core/basic/Tone.cpp
    src/core/basic/ColorAdjust.h
    src/core/basic/ColorAdjust.cpp
    src/core/advanced/Watermark.h
    src/core/advanced/Watermark.cpp
    src/core/advanced/FaceBeauty.h
    src/core/advanced/FaceBeauty.cpp
    src/core/advanced/Dehaze.h
    src/core/advanced/Dehaze.cpp
    src/core/Pipeline.h
    src/core/Pipeline.cpp
)
target_include_directories(dsp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(dsp_core PUBLIC cxx_std_17)

# Qt 桥接层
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
        qml/panels/CropOverlay.qml
        qml/panels/ToneColorPanel.qml
        qml/panels/DetailPanel.qml
        qml/panels/WatermarkPanel.qml
        qml/panels/TextWatermarkOverlay.qml
        qml/panels/HistogramPanel.qml
        qml/panels/CurvesPanel.qml
        qml/panels/BeautyPanel.qml
        qml/panels/FaceBeautyOverlay.qml
        qml/panels/DehazePanel.qml
)

qt_add_resources(DSImageProcessor "dsp_assets"
    PREFIX "/"
    FILES
        assets/haarcascade_frontalface_alt2.xml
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

option(DSP_BUILD_TESTS "Build core unit tests" ON)
if(DSP_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    enable_testing()
    add_subdirectory(tests)
endif()
