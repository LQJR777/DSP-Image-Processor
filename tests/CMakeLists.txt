add_executable(test_core
    test_core.cpp
)
target_link_libraries(test_core PRIVATE dsp_core)
add_test(NAME test_core COMMAND test_core)
