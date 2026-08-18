# nlohmann_json for the EMSCRIPTEN (frontend) build. Nui only provides nlohmann
# in its native/backend branch, so the WASM frontend must fetch it itself for the
# shared DTO header. Header-only, so the cross-compile cost is just headers.
# (The native build resolves nlohmann via find_package instead -- see backend.)
include(FetchContent)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.12.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(nlohmann_json)
