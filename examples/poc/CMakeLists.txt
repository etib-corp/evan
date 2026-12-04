add_executable(poc
    main.cpp
)

target_link_libraries(poc PRIVATE
    evan-examples
)

evan_add_example_assets(poc)
