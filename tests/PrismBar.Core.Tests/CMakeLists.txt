find_package(Catch2 3 CONFIG REQUIRED)

add_executable(PrismBar.Core.Tests
    settings_tests.cpp
    registry_tests.cpp
    engine_tests.cpp
    ipc_tests.cpp
    xaml_tap_tests.cpp
    test_support.h
)

target_include_directories(PrismBar.Core.Tests
    PRIVATE
        "${CMAKE_SOURCE_DIR}/src/PrismBar.Core/xaml_tap"
)

target_compile_options(PrismBar.Core.Tests
    PRIVATE
        /W4
        /WX
        /permissive-
        /utf-8
        /EHsc
        /Zc:__cplusplus
        /Zc:preprocessor
)

target_link_libraries(PrismBar.Core.Tests
    PRIVATE
        PrismBar::CoreImpl
        Catch2::Catch2WithMain
)

include(Catch)
catch_discover_tests(PrismBar.Core.Tests)
