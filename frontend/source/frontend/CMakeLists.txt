# EMSCRIPTEN (WASM) build: frontend sources are attached to the shared executable
# target. Links nui-frontend ONLY -- never sol2/lua/glaze.
target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    main_page.cpp
    rpc_api.cpp
)

# nlohmann_json is header-only. We add its include dir rather than LINKING the
# target: nlohmann's interface COMPILE_DEFINITIONS are empty generator
# expressions under default options, and Nui's inline-JS extractor turns those
# into malformed lone "-D" flags ("macro name must be an identifier").
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/../../include
    ${nlohmann_json_SOURCE_DIR}/include
)

target_link_libraries(${PROJECT_NAME} PRIVATE nui-frontend spe-shared)

nui_prepare_emscripten_target(
    TARGET
        ${PROJECT_NAME}
    PARCEL_ARGS
    PREJS
        ${PREJS_FILE}
    EMSCRIPTEN_LINK_OPTIONS
        -sEXPORTED_FUNCTIONS=_frontendMain
        -O2
        -sALLOW_MEMORY_GROWTH=1
    EMSCRIPTEN_COMPILE_OPTIONS
        -O3
)
