cmake_minimum_required(VERSION 3.25)
project(raygui_flex VERSION 0.1.0 LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Build options — toggle with -DRGF_<OPT>=ON/OFF, or via CMakePresets.
# When raygui_flex is consumed via add_subdirectory/FetchContent, a parent
# project can set these BEFORE add_subdirectory() to override the defaults.
# ---------------------------------------------------------------------------
option(RGF_BUILD_EXAMPLES     "Build the example apps"                ON)
option(RGF_BUILD_SHARED       "Build as SHARED instead of STATIC lib" OFF)
option(RGF_WARNINGS_AS_ERRORS "Treat compiler warnings as errors"     OFF)
# Installing an exported package also requires raylib to be installed/exported,
# which the FetchContent build does not do — off by default. The add_subdirectory
# and FetchContent consumption paths do not need this.
option(RGF_INSTALL            "Generate install/export rules"         OFF)
# Pin dependency versions if you need to:
#   -DRGF_RAYLIB_VERSION=5.5  -DRGF_RAYGUI_VERSION=4.0   (see cmake/FetchDeps.cmake)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compiler is normally selected by CMakePresets (clang21). This fallback only
# fires for a bare `cmake -S . -B build` with no preset but LLVMCLANG21 set.
if(NOT CMAKE_CXX_COMPILER AND DEFINED ENV{LLVMCLANG21})
    set(CMAKE_C_COMPILER   "$ENV{LLVMCLANG21}/bin/clang.exe"   CACHE FILEPATH "" FORCE)
    set(CMAKE_CXX_COMPILER "$ENV{LLVMCLANG21}/bin/clang++.exe" CACHE FILEPATH "" FORCE)
endif()

include(cmake/FetchDeps.cmake)   # brings in raylib + raygui via FetchContent

# --- the library ------------------------------------------------------------
if(RGF_BUILD_SHARED)
    add_library(raygui_flex SHARED)
else()
    add_library(raygui_flex STATIC)
endif()
add_library(FlexGui::FlexGui ALIAS raygui_flex)   # consumers link FlexGui::FlexGui

target_sources(raygui_flex PRIVATE
    src/arena.cpp
    src/layout.cpp
    src/rgf_impl.cpp       # the ONLY source that sees raylib / raygui
)

target_include_directories(raygui_flex
    PUBLIC  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:include>
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src          # internal.h stays private
)

# raygui (and raylib) headers are third-party; mark them SYSTEM so their own
# warnings don't trip our -Werror build.
target_include_directories(raygui_flex SYSTEM PRIVATE
    ${raygui_SOURCE_DIR}/src
    ${raylib_SOURCE_DIR}/src
)

target_link_libraries(raygui_flex PRIVATE raylib)

if(RGF_WARNINGS_AS_ERRORS)
    target_compile_options(raygui_flex PRIVATE -Wall -Wextra -Werror)
endif()

# --- examples ---------------------------------------------------------------
if(RGF_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# --- install / export -------------------------------------------------------
if(RGF_INSTALL)
    include(CMakePackageConfigHelpers)
    install(TARGETS raygui_flex EXPORT raygui_flexTargets
            ARCHIVE DESTINATION lib
            LIBRARY DESTINATION lib
            RUNTIME DESTINATION bin)
    install(DIRECTORY include/ DESTINATION include)
    install(EXPORT raygui_flexTargets
            FILE raygui_flexTargets.cmake
            NAMESPACE FlexGui::
            DESTINATION lib/cmake/raygui_flex)
endif()
