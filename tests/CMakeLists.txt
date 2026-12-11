# Enable testing
enable_testing()

# Set test directories
set(TEST_HEADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/headers")

# Explicit test source list (no file(GLOB)) for reproducible builds.
set(TEST_SOURCES
    sources/test_engine.cpp
    sources/test_backend_abstraction.cpp
    sources/test_desktop_backend.cpp
    sources/test_swapchain_view.cpp
    sources/test_swapchain_format.cpp
    sources/test_gputexture.cpp
    sources/test_gpumaterial.cpp
    sources/test_deferred_deletion_queue.cpp
    sources/test_error.cpp
    sources/test_platform_ar.cpp
    sources/test_interaction_profile.cpp
    sources/test_ar_lifecycle.cpp
    sources/test_environment_blend_mode.cpp
    sources/test_xr_instance_functions.cpp
    sources/test_frustum.cpp
    sources/test_geometry_cache.cpp
    sources/test_memory_type.cpp
    sources/test_movement_event.cpp
    sources/test_pipeline_cache.cpp
    sources/test_shader_instancing.cpp
    sources/test_render_settings.cpp
    sources/test_render_target.cpp
    sources/test_present_mode.cpp
    sources/test_viewset.cpp
    sources/test_render_object.cpp
    sources/test_frame_slots.cpp
    sources/test_frame_stats.cpp
    sources/test_instance_transforms.cpp
    sources/test_multiview.cpp
    sources/test_object_registry.cpp
)

if(BUILD_DEBUG_RENDERER)
    list(APPEND TEST_SOURCES sources/test_debug_renderer.cpp)
endif()

# Fetch GoogleTest
include(FetchContent)
FetchContent_Declare(
    googletest
    SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/googletest
)
# Prevent GoogleTest from overriding our compiler/linker settings on Windows
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Create test executable
add_executable(test_${PROJECT_NAME} ${TEST_SOURCES})

# Configure include directories
target_include_directories(test_${PROJECT_NAME} PRIVATE
    ${TEST_HEADERS_DIR}
)

# Link libraries
target_link_libraries(test_${PROJECT_NAME} PRIVATE
    evan
    gtest_main
)

# Discover and register tests. Listing tests in a Windows Debug binary loads
# the PDB and can exceed the 5 s default used by CMake.
include(GoogleTest)
gtest_discover_tests(test_${PROJECT_NAME} DISCOVERY_TIMEOUT 60)
