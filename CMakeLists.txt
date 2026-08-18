cmake_minimum_required(VERSION 3.28)

project(supcom-prefs-edit VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/_cmake/common_options.cmake)

# The GUI executable; its sources are attached per-branch (frontend WASM vs
# native backend host). The CLI is a separate native-only target.
add_executable(supcom-prefs-edit)
set_common_options(supcom-prefs-edit)

set(PREJS_FILE ${CMAKE_CURRENT_LIST_DIR}/frontend/source/frontend/js/module.js)

# Nui must be available in BOTH configurations: the native (outer) build and the
# emscripten (inner) build re-run this same CMakeLists. The inner build takes the
# EMSCRIPTEN branch and needs Nui's nui-frontend target + nui_prepare_emscripten_target.
include(${CMAKE_CURRENT_LIST_DIR}/_cmake/dependencies/nui.cmake)

# Shared DTOs (header-only) -- needed by both the native and emscripten builds.
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/shared)

# The frontend (WASM) and backend (native) are two builds of this same tree.
# The native side links sol2/lua/glaze, which must NEVER leak into the EMSCRIPTEN branch.
if (EMSCRIPTEN)
    include(${CMAKE_CURRENT_LIST_DIR}/_cmake/dependencies/nlohmann.cmake)   # frontend nlohmann (Nui omits it for WASM)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/frontend/source/frontend)
else()
    include(${CMAKE_CURRENT_LIST_DIR}/_cmake/dependencies.cmake)       # sol2/lua/glaze (native only)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/backend/source/backend)
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/cli)

    option(SPE_BUILD_TESTS "Build the native unit tests" ON)
    if (SPE_BUILD_TESTS)
        enable_testing()
        include(${CMAKE_CURRENT_LIST_DIR}/_cmake/dependencies/gtest.cmake)
        add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/tests)
    endif()
endif()
