# Evan examples
#
# One directory per example scenario, never per platform: every example is
# built from a single platform-agnostic source tree, and `common` owns the only
# platform-specific code. See examples/README.md.

option(BUILD_EXAMPLES "Build the runnable examples" OFF)

if(NOT BUILD_EXAMPLES OR BUILD_DOCS_ONLY)
    return()
endif()

# The support target exists for the configurations that have an in-tree,
# runnable example. The Android sample builds with Gradle and does not use it.
if(BUILD_FOR_GLFW OR (BUILD_FOR_OPENXR AND BUILD_FOR_LINUX))
    add_subdirectory(common)
endif()

# Assets shared by every example. Shipping one copy keeps the shaders, textures
# and their committed SPIR-V from drifting between examples.
set(EVAN_EXAMPLES_ASSETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/common/assets")

# Copies the shared assets next to the executable, where the engine loads them
# from (shaders/, textures/).
function(evan_add_example_assets target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${EVAN_EXAMPLES_ASSETS_DIR}"
            "$<TARGET_FILE_DIR:${target}>"
        COMMENT "Copying example assets for ${target}"
    )
endfunction()

# Desktop scenarios. They build from the same sources on Linux, macOS and
# Windows; the platform bootstrap is chosen in common/CMakeLists.txt.
if(BUILD_FOR_GLFW)
    add_subdirectory(base)
    add_subdirectory(poc)
    add_subdirectory(stress)

    # Debug-renderer walkthrough (examples/README.md, headers/evan/
    # DebugRenderer.hpp). The example includes DebugRenderer.hpp
    # unconditionally, so its target only exists when the optional module is
    # built.
    if(BUILD_DEBUG_RENDERER)
        add_subdirectory(debug)
    endif()
endif()

if(BUILD_FOR_OPENXR AND BUILD_FOR_LINUX)
    add_subdirectory(xr-linux)
endif()

# The Android sample owns its Gradle/NDK build; the workspace CMake only
# forwards to it when configuring an Android build.
if(BUILD_FOR_OPENXR AND BUILD_FOR_ANDROID)
    add_subdirectory(xr-android)
endif()
