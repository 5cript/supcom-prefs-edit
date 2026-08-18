# Native backend logic, compiled into a static lib shared by the GUI (main.cpp)
# and the CLI smoke target (cli/main.cpp). Everything here is NATIVE-ONLY: it
# depends on sol2/lua/glaze/filesystem, which do not exist in the WASM frontend.
add_library(spe-backend STATIC
    config.cpp
    prefs.cpp
    diff.cpp
    mods.cpp
    prefs_writer.cpp
)
set_common_options(spe-backend)

target_include_directories(spe-backend PUBLIC ${CMAKE_CURRENT_LIST_DIR})

# diff.cpp includes the shared DTO header, which needs nlohmann_json. Nui's copy
# is scoped to its own subtree, so resolve it ourselves for this native lib.
find_package(nlohmann_json REQUIRED)

target_link_libraries(spe-backend PUBLIC
    sol2::sol2
    glaze::glaze
    spe-lua
    spe-shared
    nlohmann_json::nlohmann_json
)

# --- GUI executable (native host that opens the webview window) -------------
target_sources(${PROJECT_NAME} PRIVATE main.cpp app.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE spe-backend nui-backend spe-shared)

# nui-backend pulls in Boost.Asio, whose Winsock initializer references
# WSAStartup/WSACleanup. Asio's usual auto-linking pragma is MSVC-only, so under
# clang/mingw the sockets libraries have to be named explicitly.
if (WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE ws2_32 mswsock)
endif()
set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

# Build the WASM frontend (separate emscripten configure of this same tree, which
# takes the EMSCRIPTEN branch). bin2hpp turns the bundled frontend into the
# <index.hpp> consumed by main.cpp. Guarded so native-only iteration is possible.
if (NOT OMIT_FRONTEND_BUILD)
    include(ProcessorCount)
    ProcessorCount(nproc)
    nui_add_emscripten_target(
        TARGET
            ${PROJECT_NAME}
        PREJS
            ${PREJS_FILE}
        SOURCE_DIR
            ${CMAKE_SOURCE_DIR}
        CMAKE_OPTIONS
            -DCMAKE_BUILD_TYPE=Release
            -DNUI_FETCH_BOOST_DESCRIBE=ON
            -DNUI_FETCH_BOOST_MP11=ON
            -DNUI_FETCH_BOOST_PREPROCESSOR=ON
            -DNUI_FETCH_NLOHMANN_JSON=ON
            -DNUI_FIND_NLOHMANN_JSON=OFF
            -DNUI_FETCH_INTERVAL_TREE=ON
            -DNUI_FETCH_FMT=ON
            -DNUI_FIND_FMT=OFF
            -DNUI_FETCH_TRAITS=ON
        BUILD_OPTIONS
            -- -j${nproc}
    )
endif()
