# ============================================================================
#  core 层单元测试（不依赖 Qt，直接测试 dsp_core 静态库）
# ============================================================================
add_executable(test_core
    test_core.cpp
)
target_link_libraries(test_core PRIVATE dsp_core)
add_test(NAME test_core COMMAND test_core)
