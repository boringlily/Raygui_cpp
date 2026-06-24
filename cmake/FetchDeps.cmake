# cmake/FetchDeps.cmake — pull raylib + raygui via FetchContent.
#
# raylib is built as a static lib; raygui is header-only (we expose its src dir
# so rgf_impl.cpp can #include "raygui.h" with RAYGUI_IMPLEMENTATION).
include(FetchContent)

set(RGF_RAYLIB_VERSION "5.5" CACHE STRING "raylib git tag to fetch")
set(RGF_RAYGUI_VERSION "4.0" CACHE STRING "raygui git tag to fetch")

# --- raylib -----------------------------------------------------------------
# Keep raylib a static lib and skip its examples/games to speed up the build.
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

# Drop the audio module (raudio + miniaudio): this GUI library never plays sound.
# CUSTOMIZE_BUILD=ON makes raylib honor the per-module flags below (it defines
# EXTERNAL_CONFIG_FLAGS, so config.h's defaults are replaced by these CMake
# options — all other modules stay ON by default, only RAUDIO is turned off).
set(CUSTOMIZE_BUILD       ON  CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RAUDIO OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG        ${RGF_RAYLIB_VERSION}
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(raylib)

# --- raygui (header-only) ---------------------------------------------------
FetchContent_Declare(
    raygui
    GIT_REPOSITORY https://github.com/raysan5/raygui.git
    GIT_TAG        ${RGF_RAYGUI_VERSION}
    GIT_SHALLOW    TRUE
)
# Populate only — raygui's own CMake builds demo apps we don't want.
FetchContent_GetProperties(raygui)
if(NOT raygui_POPULATED)
    FetchContent_Populate(raygui)
endif()
# raygui_SOURCE_DIR/src/raygui.h is now available to rgf_impl.cpp.
