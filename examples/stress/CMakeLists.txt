add_executable(stress
    main.cpp
)

target_link_libraries(stress PRIVATE
    evan-examples
)

evan_add_example_assets(stress)
