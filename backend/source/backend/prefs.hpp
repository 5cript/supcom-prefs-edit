#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace spe
{
    // A single build template. Game.prefs stores two flavours that share this
    // shape but differ in their item data:
    //   - factory templates (build_templates_factory): named "(1)".."(n)",
    //     items are {id, count} build-order steps.
    //   - grid templates (build_templates): named e.g. "Point Defense",
    //     items are positioned buildings {id @ x,y}.
    // `parts` holds a canonical, order-preserving string per item so the two
    // flavours can be compared uniformly.
    struct BuildTemplate
    {
        std::string name;
        std::string icon;
        std::vector<std::string> parts;
    };

    // The slice of a Game.prefs we care about, from the active profile
    // (profile.profiles[profile.current]).
    struct Prefs
    {
        // Key combo (e.g. "Ctrl-Shift-4") -> action (e.g. "fac_group4").
        std::map<std::string, std::string> keybinds;

        // build_templates: grid/positional templates (present in both clients).
        std::vector<BuildTemplate> grid_templates;

        // build_templates_factory: factory build-order templates (not always
        // present -- e.g. the FAF client may not store these).
        std::vector<BuildTemplate> factory_templates;

        // UserKeyActions: action name -> "category | lua". These are the action
        // definitions that modded keybinds in UserKeyMap point at; a keybind
        // whose action is undefined in the target file does nothing.
        std::map<std::string, std::string> key_actions;

        // teamColorSettings, flattened: "Allies[3]" -> "ff9161ff", plus the
        // "autoEnable" / "changeColorsInScore" flags -> "true"/"false".
        std::map<std::string, std::string> colors;

        // options: graphics/audio/UI settings, rendered as canonical scalars.
        std::map<std::string, std::string> options;

        // active_mods (top-level, not per-profile): mod uid -> "true"/"false".
        std::map<std::string, std::string> active_mods;
    };

    // Loads and executes a Game.prefs (a Lua script) and extracts keybinds and
    // build templates. Throws std::runtime_error on a missing file or Lua error.
    Prefs load_prefs(const std::filesystem::path& path);
}
