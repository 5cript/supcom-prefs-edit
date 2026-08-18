# Lua: sol2 supports Lua 5.1-5.4 (and LuaJIT) but NOT 5.5 yet, so we must land on
# a 5.4 install. The .pc file is named differently per distribution:
#   Arch          -> lua5.4.pc      (package "lua54")
#   Debian/Ubuntu -> lua5.4.pc      (package "liblua5.4-dev")
#   Fedora        -> lua.pc         (only if the system Lua is 5.4)
#   MSYS2         -> lua.pc         (mingw-w64-*-lua, currently 5.4.x)
# pkg_search_module takes the first module that exists, so the explicitly
# versioned names come first and the generic "lua" is only a fallback.
find_package(PkgConfig REQUIRED)
pkg_search_module(LUA REQUIRED IMPORTED_TARGET
    lua5.4
    lua-5.4
    lua54
    lua
)

# The generic "lua" fallback could be any version; sol2 fails to compile against
# 5.5, so reject it here where the message is still understandable.
if (LUA_VERSION VERSION_LESS "5.1" OR LUA_VERSION VERSION_GREATER_EQUAL "5.5")
    message(FATAL_ERROR
        "Found Lua ${LUA_VERSION} (${LUA_MODULE_NAME}), but sol2 requires 5.1-5.4. "
        "Install the 5.4 development package (Arch: lua54, Debian: liblua5.4-dev)."
    )
endif()
