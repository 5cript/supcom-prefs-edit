# Native CLI: a zero-RPC smoke test of the same backend logic the GUI uses.
add_executable(spe-cli main.cpp)
set_common_options(spe-cli)
target_link_libraries(spe-cli PRIVATE spe-backend)
set_target_properties(spe-cli PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
