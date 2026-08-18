# supcom-prefs-edit

A diff and sync tool for Supreme Commander: Forged Alliance `Game.prefs` files.

If you play across two setups -- a Windows install and a Linux/FAF one, a desktop and a
laptop, or just a working copy and a backup -- your keybinds, build templates, team colours
and mod selection drift apart. `Game.prefs` is a single large Lua table, so keeping the two
in sync by hand means editing Lua by hand. This tool shows you exactly what differs and lets
you copy individual entries in either direction.

## AI disclaimer

**This entire codebase was written by Claude** (Anthropic's model, via
[Claude Code](https://claude.com/claude-code)), working from prompts and review by a human
author. No part of the implementation was hand-written.

Treat it accordingly: it is tested (see [`tests/`](tests/)) and it backs up every file before
touching it, but it has not had the scrutiny of a human-authored codebase. Read the code
before trusting it with prefs you care about, and keep your own backups.

## What it does

The GUI has three tabs, all operating on the two files chosen in the path bar at the top.

**Diff** -- a side-by-side comparison across every comparable area of the file:

| Section | What it covers |
| --- | --- |
| Keybinds | `UserKeyMap` -- the key-combo-to-action bindings |
| Key Actions | `UserKeyActions` -- the action definitions modded keybinds point at. A keybind is dead without its action definition, so both are shown |
| Team Colors | `teamColorSettings` -- rendered with a real colour swatch, alpha included |
| Game Options | `options` -- graphics, audio and UI settings |
| Active Mods | `active_mods` -- mod uids, resolved to readable mod names via the mods directory |
| Build Templates | `build_templates` and `build_templates_factory`, compared in full (parts and icon) |

Each differing row gets `>` (copy A to B), `<` (copy B to A) and `x` (remove) buttons, and
each section has bulk "all >", "< all" and "clear" actions. Nothing is written until you
press **Commit** -- until then you are just staging operations.

**Mods** -- toggle `active_mods` for either file against the catalogue of mods actually
installed in your mods directory, with names, authors and versions read from each
`mod_info.lua`. Mods listed in the prefs file but not installed are flagged.

**Reorder** -- drag-and-drop the order of build templates, which is otherwise not editable
in-game.

## Safety

Writes go through a Lua-aware writer rather than a re-serialization of the whole file:
everything you did not touch stays byte-identical. Before any write, the target is copied to
a counted backup next to it (`Game.prefs.bak.1`, `.bak.2`, ...), so no backup is ever
overwritten.

The Mods tab additionally refuses to write an empty `active_mods` unless the mod list was
actually loaded first -- "no mods enabled" is a real choice, but "the list never loaded" must
not silently wipe your mod selection.

## Installing

Download the archive for your platform from the
[Actions artifacts](https://github.com/5cript/supcom-prefs-edit/actions) of a tagged build
and unpack it anywhere. The frontend is compiled into the executable, so there is nothing to
install -- run `supcom-prefs-edit` (or `supcom-prefs-edit.exe`) from the unpacked directory.

Linux needs `webkitgtk-6.0` present; Windows needs the WebView2 runtime, which ships with
Windows 11 and current Windows 10.

## Configuration

Both prefs files and the mods directory are picked in the path bar at the top of the window,
using native file dialogs, and are saved as you choose them. They can also be typed in
directly, and a leading `~` is expanded to your home directory.

They are persisted to:

- Linux: `$XDG_CONFIG_HOME/supcom-prefs-edit/config.json`, else `~/.config/supcom-prefs-edit/config.json`
- Windows: `%APPDATA%\supcom-prefs-edit\config.json`

## Building from source

Requirements: CMake 3.28+, a C++23 compiler (clang is what CI uses), Ninja, Node.js (CI uses
24), Python 3, and Lua 5.4 development files -- sol2 does not support 5.5. Everything else -- Nui, sol2, glaze, nlohmann/json,
GoogleTest and the Emscripten SDK -- is fetched by CMake.

```sh
# Arch
pacman -S cmake ninja clang lld nodejs pkgconf lua54 webkitgtk-6.0 python

# MSYS2 (clang64 shell)
pacman -S mingw-w64-clang-x86_64-{clang,cmake,ninja,lld,pkgconf,python,lua}
```

```sh
cmake -B build/clang_release -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build/clang_release
ctest --test-dir build/clang_release --output-on-failure
```

The build configures itself twice: once natively for the backend, and once through Emscripten
for the WASM frontend, which is then embedded into the native executable. Pass
`-DOMIT_FRONTEND_BUILD=ON` to skip the Emscripten half while iterating on backend code.

`scripts/package.sh <build-dir> <version> [out-dir]` produces the same archive the CI jobs
upload.

## CLI

`spe-cli` runs the same backend without the GUI:

```sh
spe-cli                       # print the diff of the two configured files
spe-cli --selftest-roundtrip  # verify the serializer round-trips a file unchanged
spe-cli --selftest-commit     # exercise the commit path on temp copies
```

## Layout

```
backend/    native logic: parsing, diffing, the Lua-aware writer, config
frontend/   the Nui/WASM UI
shared/     header-only DTOs crossing the RPC boundary
cli/        native CLI over the same backend
tests/      GoogleTest suite for the commit and diff paths
```

The GUI is [Nui](https://github.com/NuiCpp/Nui): the frontend is C++ compiled to WebAssembly,
talking to the native backend over RPC, rendered in a system webview.
