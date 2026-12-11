cmake_minimum_required(VERSION 3.10)

if(POLICY CMP0077)
    cmake_policy(SET CMP0077 NEW)
endif()

project(evan
    VERSION 2026.4.29
    DESCRIPTION "Evan"
    HOMEPAGE_URL "https://etib-corp.github.io/evan"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Enable CTest at the top level so tests are registered in the root
# CTestTestfile.cmake (enable_testing() in a subdirectory is not enough).
include(CTest)

# 01. Policy & standard setup

# 02. Options & configuration
option(BUILD_FOR_OPENXR "Build with OpenXR support" OFF)
option(BUILD_FOR_GLFW "Build with GLFW support" OFF)
option(BUILD_FOR_ANDROID_SURFACE
    "Build with Android native window surface support" OFF)
option(BUILD_FOR_ANDROID "Build for Android" OFF)
option(BUILD_FOR_LINUX "Build for Linux" OFF)
option(BUILD_FOR_WINDOWS "Build for Windows" OFF)
option(BUILD_FOR_MACOS "Build for macOS" OFF)
option(BUILD_DOCS "Build Doxygen documentation" OFF)
option(BUILD_DOCS_ONLY "Configure only the documentation target" OFF)
option(BUILD_ALL_DOCS "Build documentation for all libraries" OFF)
option(BUILD_BENCHMARKS "Build the benchmark harness" OFF)
option(BUILD_DEBUG_RENDERER "Build the optional debug renderer" ON)
option(DEV_MODE "Enable development mode" OFF)

if(BUILD_DOCS_ONLY)
    set(BUILD_DOCS ON)
    set(BUILD_TESTING OFF)
endif()

set(_SKIP_PLATFORM_VALIDATION FALSE)
if(BUILD_DOCS_ONLY)
    set(_SKIP_PLATFORM_VALIDATION TRUE)
endif()

set(PLATFORM_OPTION_COUNT 0)
if(BUILD_FOR_ANDROID)
    math(EXPR PLATFORM_OPTION_COUNT "${PLATFORM_OPTION_COUNT} + 1")
endif()
if(BUILD_FOR_LINUX)
    math(EXPR PLATFORM_OPTION_COUNT "${PLATFORM_OPTION_COUNT} + 1")
endif()
if(BUILD_FOR_WINDOWS)
    math(EXPR PLATFORM_OPTION_COUNT "${PLATFORM_OPTION_COUNT} + 1")
endif()
if(BUILD_FOR_MACOS)
    math(EXPR PLATFORM_OPTION_COUNT "${PLATFORM_OPTION_COUNT} + 1")
endif()

if(NOT _SKIP_PLATFORM_VALIDATION)
    if(NOT PLATFORM_OPTION_COUNT EQUAL 1)
        message(FATAL_ERROR "Invalid platform configuration: enable exactly one platform option (BUILD_FOR_ANDROID, BUILD_FOR_LINUX, BUILD_FOR_WINDOWS, BUILD_FOR_MACOS).")
    endif()
endif()

set(BACKEND_OPTION_COUNT 0)
if(BUILD_FOR_OPENXR)
    math(EXPR BACKEND_OPTION_COUNT "${BACKEND_OPTION_COUNT} + 1")
endif()
if(BUILD_FOR_GLFW)
    math(EXPR BACKEND_OPTION_COUNT "${BACKEND_OPTION_COUNT} + 1")
endif()
if(BUILD_FOR_ANDROID_SURFACE)
    math(EXPR BACKEND_OPTION_COUNT "${BACKEND_OPTION_COUNT} + 1")
endif()

if(NOT _SKIP_PLATFORM_VALIDATION)
    if(NOT BACKEND_OPTION_COUNT EQUAL 1)
        message(FATAL_ERROR "Invalid backend configuration: enable exactly one backend option (BUILD_FOR_OPENXR, BUILD_FOR_GLFW or BUILD_FOR_ANDROID_SURFACE).")
    endif()

    # Android has no desktop windowing system: it needs a backend that owns an
    # ANativeWindow. Reject the combinations that would otherwise configure
    # successfully and then build no platform implementation.
    if(BUILD_FOR_ANDROID_SURFACE AND NOT BUILD_FOR_ANDROID)
        message(FATAL_ERROR "Invalid backend configuration: BUILD_FOR_ANDROID_SURFACE requires BUILD_FOR_ANDROID.")
    endif()
    if(BUILD_FOR_GLFW AND BUILD_FOR_ANDROID)
        message(FATAL_ERROR "Invalid platform/backend configuration: BUILD_FOR_GLFW does not support Android; use BUILD_FOR_OPENXR or BUILD_FOR_ANDROID_SURFACE.")
    endif()
    if(BUILD_FOR_ANDROID AND NOT BUILD_FOR_OPENXR AND NOT BUILD_FOR_ANDROID_SURFACE)
        message(FATAL_ERROR "Invalid platform/backend configuration: BUILD_FOR_ANDROID requires BUILD_FOR_OPENXR or BUILD_FOR_ANDROID_SURFACE.")
    endif()
endif()

if(BUILD_FOR_LINUX)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ConfigLinux.cmake)
elseif(BUILD_FOR_MACOS)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ConfigMacOS.cmake)
elseif(BUILD_FOR_WINDOWS)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ConfigWindows.cmake)
elseif(BUILD_FOR_ANDROID)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ConfigAndroid.cmake)
endif()

# 03. Global properties

# Paths
set(HEADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/headers")
set(SOURCES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sources")

if(NOT BUILD_DOCS_ONLY)
    # Dependencies
    include(FetchContent)

    set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glm
        SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glm
    )
    FetchContent_MakeAvailable(glm)

    FetchContent_Declare(stb
        SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb
    )
    FetchContent_MakeAvailable(stb)

    find_package(Vulkan REQUIRED)

    FetchContent_Declare(utility
        GIT_REPOSITORY https://github.com/etib-corp/utility.git
        GIT_TAG main
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
    )
    FetchContent_MakeAvailable(utility)

    # 04. Library definition
    include(cmake/Sources.cmake)

    if(BUILD_SHARED_LIBS)
        add_library(${PROJECT_NAME} SHARED)
    else()
        add_library(${PROJECT_NAME} STATIC)
    endif()

    target_sources(${PROJECT_NAME}
        PRIVATE
            ${EVAN_SOURCES_COMMON}
    )

    # Optional debug visualisation (see headers/evan/DebugRenderer.hpp).
    if(BUILD_DEBUG_RENDERER)
        target_sources(${PROJECT_NAME}
            PRIVATE
                ${EVAN_SOURCES_DEBUG}
        )
        target_compile_definitions(${PROJECT_NAME}
            PUBLIC
                EVAN_HAS_DEBUG_RENDERER=1
        )
    endif()

    # 05. Include directories
    target_include_directories(${PROJECT_NAME}
        PUBLIC
            $<BUILD_INTERFACE:${HEADERS_DIR}>
            $<INSTALL_INTERFACE:include>
            $<BUILD_INTERFACE:${stb_SOURCE_DIR}>
    )

    # 06. Compile definitions & options
    target_compile_definitions(${PROJECT_NAME}
        PUBLIC
            GLM_FORCE_RADIANS
            GLM_FORCE_DEPTH_ZERO_TO_ONE
            GLM_ENABLE_EXPERIMENTAL
    )

    # 07. Link dependencies
    target_link_libraries(${PROJECT_NAME}
        PUBLIC
            Vulkan::Vulkan
            glm
            utility
    )

    # 08. Backend-specific configuration

    # OpenXR flags
    if(BUILD_FOR_OPENXR)
        message(STATUS "Building with OpenXR support")
        target_compile_definitions(${PROJECT_NAME}
            PUBLIC
                XR_USE_GRAPHICS_API_VULKAN
                __OPENXR__
        )
    endif()

    # OpenXR Android flags
    if(BUILD_FOR_OPENXR AND BUILD_FOR_ANDROID)
        target_compile_definitions(${PROJECT_NAME}
            PUBLIC
                XR_USE_PLATFORM_ANDROID
                VK_USE_PLATFORM_ANDROID_KHR
        )

        if(JAVA_INCLUDE_PATHS)
            target_include_directories(${PROJECT_NAME} PRIVATE ${JAVA_INCLUDE_PATHS})
        endif()

        find_library(log-lib log)
        find_library(android-lib android)
        find_library(jnigraphics-lib jnigraphics)
    endif()

    # Android system libraries are only available when an Android NDK
    # toolchain is in use. Guard each link so a missing NDK does not hard-fail
    # configuration (e.g. host builds without the NDK installed).
    if(BUILD_FOR_OPENXR AND BUILD_FOR_ANDROID)
        if(log-lib)
            target_link_libraries(${PROJECT_NAME} PRIVATE ${log-lib})
        endif()
        if(android-lib)
            target_link_libraries(${PROJECT_NAME} PRIVATE ${android-lib})
        endif()
        if(jnigraphics-lib)
            target_link_libraries(${PROJECT_NAME} PRIVATE ${jnigraphics-lib})
        endif()
    endif()

    # OpenXR dependency options
    if(BUILD_FOR_OPENXR)
        set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
        set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
        set(BUILD_WITH_SYSTEM_JSONCPP OFF CACHE BOOL "Use bundled jsoncpp for OpenXR SDK" FORCE)
    endif()

    # OpenXR fetch
    if(BUILD_FOR_OPENXR)
        FetchContent_Declare(OpenXR-SDK
            SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/OpenXR-SDK
        )
        FetchContent_MakeAvailable(OpenXR-SDK)
    endif()

    # OpenXR sources
    if(BUILD_FOR_OPENXR)
        target_sources(${PROJECT_NAME}
            PRIVATE
                ${EVAN_SOURCES_OPENXR}
        )

        if(BUILD_FOR_ANDROID)
            target_sources(${PROJECT_NAME}
                PRIVATE
                    ${EVAN_SOURCES_OPENXR_ANDROID}
            )
        endif()
    endif()

    # OpenXR links
    if(BUILD_FOR_OPENXR)
        target_link_libraries(${PROJECT_NAME}
            PUBLIC
                OpenXR::openxr_loader
        )
    endif()

    # GLFW fetch
    if(BUILD_FOR_GLFW)
        message(STATUS "Building with GLFW support")

        FetchContent_Declare(glfw
            SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glfw
        )
        FetchContent_MakeAvailable(glfw)
    endif()

    # GLFW definitions
    if(BUILD_FOR_GLFW)
        target_compile_definitions(${PROJECT_NAME}
            PUBLIC
                __GLFW__
        )
    endif()

    # GLFW sources
    if(BUILD_FOR_GLFW)
        target_sources(${PROJECT_NAME}
            PRIVATE
                ${EVAN_SOURCES_GLFW}
        )
    endif()

    # GLFW links
    if(BUILD_FOR_GLFW)
        target_link_libraries(${PROJECT_NAME}
            PUBLIC
                glfw
        )
    endif()

    # Android native window backend
    if(BUILD_FOR_ANDROID_SURFACE)
        message(STATUS "Building with Android native window surface support")

        target_compile_definitions(${PROJECT_NAME}
            PUBLIC
                VK_USE_PLATFORM_ANDROID_KHR
        )

        # android_native_app_glue ships with the NDK. Only its headers are
        # added here: the application provides android_main() and links the
        # glue itself, so compiling it into evan would duplicate
        # ANativeActivity_onCreate.
        if(CMAKE_ANDROID_NDK)
            set(_NATIVE_APP_GLUE_DIR
                "${CMAKE_ANDROID_NDK}/sources/android/native_app_glue")
        elseif(ANDROID_NDK)
            set(_NATIVE_APP_GLUE_DIR
                "${ANDROID_NDK}/sources/android/native_app_glue")
        endif()
        if(_NATIVE_APP_GLUE_DIR)
            target_include_directories(${PROJECT_NAME}
                PRIVATE
                    ${_NATIVE_APP_GLUE_DIR}
            )
        endif()

        target_sources(${PROJECT_NAME}
            PRIVATE
                ${EVAN_SOURCES_ANDROID_SURFACE}
        )

        find_library(android-lib android)
        if(android-lib)
            target_link_libraries(${PROJECT_NAME} PRIVATE ${android-lib})
        endif()
    endif()

    if(DEV_MODE)
        target_compile_definitions(
            ${PROJECT_NAME}
            PRIVATE
            DEV
        )
    endif()

    # 08b. Packaging & consumability
    include(GNUInstallDirs)

    install(TARGETS ${PROJECT_NAME}
        EXPORT ${PROJECT_NAME}Targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )

    install(DIRECTORY ${HEADERS_DIR}/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

    install(EXPORT ${PROJECT_NAME}Targets
        FILE ${PROJECT_NAME}Targets.cmake
        NAMESPACE ${PROJECT_NAME}::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}
    )

    include(CMakePackageConfigHelpers)
    configure_package_config_file(
        cmake/${PROJECT_NAME}Config.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}Config.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}
    )
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
    )
    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}Config.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}
    )

    # CPack packaging
    set(CPACK_PACKAGE_NAME "${PROJECT_NAME}")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
    set(CPACK_PACKAGE_HOMEPAGE_URL "${PROJECT_HOMEPAGE_URL}")
    set(CPACK_PACKAGE_VENDOR "ETIB Corporation")
    set(CPACK_PACKAGE_CONTACT "clement-antoine.xavier@epitech.eu")
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
    include(CPack)
endif()

# 09. Documentations

if(BUILD_ALL_DOCS OR BUILD_DOCS_ONLY)
    message(STATUS "Building documentation...")
    include(cmake/Docs.cmake)
    add_subdirectory(docs)
else()
    message(STATUS "Skipping documentation...")
endif()

# 10. Tests

if(BUILD_TESTING)
    message(STATUS "Building tests...")
    add_subdirectory(tests)
else()
    message(STATUS "Skipping tests...")
endif()

# 11. Benchmarks

if(BUILD_BENCHMARKS)
    message(STATUS "Building benchmarks...")
    add_subdirectory(benchmarks)
endif()

# 12. Examples

add_subdirectory(examples)
