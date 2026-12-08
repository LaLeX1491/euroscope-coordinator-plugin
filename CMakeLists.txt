cmake_minimum_required(VERSION 3.20)
project(euroscope_coordinator_plugin LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(euroscope_coordinator_plugin SHARED
        CoordinatorPlugin.cpp
        CoordinatorPlugin.h
        es/EuroscopePlugIn.h)

target_include_directories(euroscope_coordinator_plugin PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(euroscope_coordinator_plugin PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/es/EuroScopePlugInDll.lib")

if(MSVC)
    target_compile_options(euroscope_coordinator_plugin PRIVATE /W4 /permissive-)
endif()
