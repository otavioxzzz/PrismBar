cmake_minimum_required(VERSION 3.29)

project(PrismBar VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "PrismBar.Core targets Windows 10/11 only.")
endif()

if(NOT MSVC)
    message(FATAL_ERROR "PrismBar.Core requires MSVC (cl.exe) from Visual Studio 2022 with the Desktop development with C++ workload.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

option(PRISM_BUILD_TESTS "Build PrismBar native tests" ON)

add_subdirectory(src/PrismBar.Core)

if(PRISM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/PrismBar.Core.Tests)
endif()
