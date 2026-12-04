# Shared support for the runnable examples.
#
# The examples are platform agnostic: this target is the only place that keeps
# a per-platform bootstrap, and CMake compiles exactly one of those sources
# from the platform/backend options. An example therefore never needs a
# preprocessor branch on the operating system.

add_library(evan-examples STATIC
    sources/MainLoop.cpp
    sources/Resources.cpp
)

if(BUILD_FOR_GLFW)
    if(BUILD_FOR_MACOS)
        set(EVAN_EXAMPLES_PLATFORM_SOURCE sources/glfw/MacOsPlatform.cpp)
    elseif(BUILD_FOR_LINUX)
        set(EVAN_EXAMPLES_PLATFORM_SOURCE sources/glfw/LinuxPlatform.cpp)
    elseif(BUILD_FOR_WINDOWS)
        set(EVAN_EXAMPLES_PLATFORM_SOURCE sources/glfw/WindowsPlatform.cpp)
    else()
        message(FATAL_ERROR
            "The GLFW examples need a desktop platform: enable "
            "BUILD_FOR_MACOS, BUILD_FOR_LINUX or BUILD_FOR_WINDOWS.")
    endif()
elseif(BUILD_FOR_OPENXR)
    if(BUILD_FOR_LINUX)
        set(EVAN_EXAMPLES_PLATFORM_SOURCE sources/openxr/LinuxPlatform.cpp)
    else()
        message(FATAL_ERROR
            "The OpenXR examples are only available on Linux "
            "(BUILD_FOR_LINUX); the Android sample builds with Gradle.")
    endif()
else()
    message(FATAL_ERROR
        "The examples need exactly one backend: BUILD_FOR_GLFW or "
        "BUILD_FOR_OPENXR.")
endif()

target_sources(evan-examples
    PRIVATE
        ${EVAN_EXAMPLES_PLATFORM_SOURCE}
)

target_include_directories(evan-examples
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/headers
)

target_link_libraries(evan-examples
    PUBLIC
        evan
)
