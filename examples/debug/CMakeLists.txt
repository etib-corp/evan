add_executable(debug
    main.cpp
)

target_link_libraries(debug PRIVATE
    evan-examples
)

evan_add_example_assets(debug)
