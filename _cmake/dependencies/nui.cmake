# Nui (C++ WASM GUI framework). Pulled via FetchContent (its own deps + emsdk are
# fetched transitively by Nui's CMake). Pinned to v3.5.1 to match the nui-sftp
# reference. NATIVE branch only -- the EMSCRIPTEN sub-build gets Nui from the
# inner configure that nui_add_emscripten_target() launches.
include(FetchContent)
FetchContent_Declare(
    nui
    GIT_REPOSITORY https://github.com/NuiCpp/Nui.git
    GIT_TAG        e1cd217739a18db315805ca40e960256658a83f4   # v3.5.1
)
FetchContent_MakeAvailable(nui)
