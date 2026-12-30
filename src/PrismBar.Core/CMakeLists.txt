find_package(wil CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(cppwinrt CONFIG REQUIRED)

set(PRISM_CORE_IMPL_SOURCES
    src/status.cpp
    src/settings.cpp
    src/taskbar_mode.cpp
    src/builtin_modes.cpp
    src/dwm_taskbar_surface.cpp
    src/xaml_diagnostics.cpp
    src/engine.cpp
    src/ipc.cpp
    src/core_runtime.cpp
    src/text_encoding.cpp
)

# Implementation archive shared by the production DLL and the native test binary.
# Keeping the C ABI in a tiny shared target means only prism_core_* symbols are
# exported from PrismBar.Core.dll.
add_library(PrismBar.Core.Impl STATIC ${PRISM_CORE_IMPL_SOURCES})
add_library(PrismBar::CoreImpl ALIAS PrismBar.Core.Impl)

target_include_directories(PrismBar.Core.Impl
    PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(PrismBar.Core.Impl
    PUBLIC
        UNICODE
        _UNICODE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
)

target_compile_options(PrismBar.Core.Impl
    PRIVATE
        /W4
        /WX
        /permissive-
        /utf-8
        /EHsc
        /Zc:__cplusplus
        /Zc:preprocessor
        /MP
)

target_link_libraries(PrismBar.Core.Impl
    PRIVATE
        WIL::WIL
        nlohmann_json::nlohmann_json
        Microsoft::CppWinRT
        dwmapi
        user32
)

add_library(PrismBar.Core SHARED src/c_api.cpp)
add_library(PrismBar::Core ALIAS PrismBar.Core)

target_compile_definitions(PrismBar.Core
    PRIVATE
        PRISM_CORE_EXPORTS
        UNICODE
        _UNICODE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
)

target_compile_options(PrismBar.Core
    PRIVATE
        /W4
        /WX
        /permissive-
        /utf-8
        /EHsc
        /Zc:__cplusplus
        /Zc:preprocessor
        /MP
)

target_link_libraries(PrismBar.Core
    PRIVATE
        PrismBar.Core.Impl
)

set_target_properties(PrismBar.Core PROPERTIES
    OUTPUT_NAME "PrismBar.Core"
    PREFIX ""
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES
)
