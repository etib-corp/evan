add_executable(base
    main.cpp
)

target_link_libraries(base PRIVATE
    evan-examples
)

evan_add_example_assets(base)
