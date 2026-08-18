# sol2: header-only C++ binding for Lua. Not in the official Arch repos, so we
# fetch it. Header-only -> interface target sol2::sol2.
# NOTE: stay on >= 3.5.0 -- v3.3.0 fails to compile under GCC 16.
include(FetchContent)
FetchContent_Declare(
    sol2
    GIT_REPOSITORY https://github.com/ThePhD/sol2.git
    GIT_TAG        v3.5.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(sol2)
