add_executable(xr-linux
    main.cpp
)

target_link_libraries(xr-linux PRIVATE
    evan-examples
)

evan_add_example_assets(xr-linux)
