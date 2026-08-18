# Glaze: extremely fast, C++23, compile-time-reflection JSON library. Used for
# the program's config file. Header-only -> interface target glaze::glaze.
include(FetchContent)
FetchContent_Declare(
    glaze
    GIT_REPOSITORY https://github.com/stephenberry/glaze.git
    GIT_TAG        v7.8.2
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(glaze)
