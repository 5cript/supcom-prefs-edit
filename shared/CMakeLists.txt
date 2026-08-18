# Header-only DTOs shared by the native backend and the WASM frontend.
# Only the include path is provided here. nlohmann_json (the DTO header's only
# dependency) is supplied by each consumer: the frontend gets it via nui-frontend,
# the native backend via its own find_package (see backend CMakeLists).
add_library(spe-shared INTERFACE)
target_include_directories(spe-shared INTERFACE ${CMAKE_CURRENT_LIST_DIR}/include)
