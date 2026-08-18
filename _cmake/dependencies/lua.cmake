# Lua for sol2, which supports 5.1-5.4 but NOT 5.5.
#
# Distributions disagree both on the .pc name and on what "lua" currently means:
#   Arch          -> lua5.4.pc  (package "lua54"); plain "lua" is already 5.5
#   Debian/Ubuntu -> lua5.4.pc  (package "liblua5.4-dev")
#   MSYS2         -> lua.pc, and as of 2026 that is 5.5 -- unusable for sol2
#
# So: use a system Lua when one in the supported range is installed, and
# otherwise build 5.4 from upstream source. Either way consumers link the single
# target `spe-lua` and get the headers with it.

find_package(PkgConfig REQUIRED)
pkg_search_module(LUA QUIET IMPORTED_TARGET
    lua5.4
    lua-5.4
    lua54
    lua
)

if (LUA_FOUND AND LUA_VERSION VERSION_GREATER_EQUAL "5.1" AND LUA_VERSION VERSION_LESS "5.5")
    message(STATUS "Lua: using system ${LUA_MODULE_NAME} ${LUA_VERSION}")
    add_library(spe-lua INTERFACE)
    target_link_libraries(spe-lua INTERFACE PkgConfig::LUA)
else()
    if (LUA_FOUND)
        message(STATUS "Lua: system ${LUA_MODULE_NAME} is ${LUA_VERSION}, which sol2 does not support -- building 5.4 instead")
    else()
        message(STATUS "Lua: none found on the system -- building 5.4 from source")
    endif()

    # Upstream ships a Makefile, not CMake, so FetchContent only unpacks the
    # sources here and the library is defined below.
    include(FetchContent)
    FetchContent_Declare(
        lua_upstream
        URL      https://www.lua.org/ftp/lua-5.4.8.tar.gz
        URL_HASH SHA256=4f18ddae154e793e46eeab727c59ef1c0c0c2b744e7b94219710d76f530629ae
    )
    FetchContent_MakeAvailable(lua_upstream)

    # Lua is C; the project itself only declares CXX.
    enable_language(C)

    file(GLOB SPE_LUA_SOURCES "${lua_upstream_SOURCE_DIR}/src/*.c")
    # lua.c is the standalone interpreter's main() and luac.c the compiler's --
    # both would collide with ours.
    list(REMOVE_ITEM SPE_LUA_SOURCES
        "${lua_upstream_SOURCE_DIR}/src/lua.c"
        "${lua_upstream_SOURCE_DIR}/src/luac.c"
    )

    add_library(spe-lua STATIC ${SPE_LUA_SOURCES})
    target_include_directories(spe-lua SYSTEM PUBLIC "${lua_upstream_SOURCE_DIR}/src")
    set_target_properties(spe-lua PROPERTIES POSITION_INDEPENDENT_CODE ON)

    # Upstream's platform switches. Readline is only used by lua.c, which we
    # excluded, so LUA_USE_LINUX costs us nothing extra beyond libm/libdl.
    if (APPLE)
        target_compile_definitions(spe-lua PRIVATE LUA_USE_MACOSX)
    elseif (UNIX)
        target_compile_definitions(spe-lua PRIVATE LUA_USE_LINUX)
        target_link_libraries(spe-lua PUBLIC m ${CMAKE_DL_LIBS})
    endif()
endif()
