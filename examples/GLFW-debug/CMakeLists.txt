add_executable(GLFW-debug
    main.cpp
)

target_link_libraries(GLFW-debug PRIVATE
    evan
)

add_custom_command(TARGET GLFW-debug POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_CURRENT_SOURCE_DIR}/textures
    $<TARGET_FILE_DIR:GLFW-debug>/textures
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_CURRENT_SOURCE_DIR}/shaders
    $<TARGET_FILE_DIR:GLFW-debug>/shaders
)
