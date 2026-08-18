#pragma once

#include <filesystem>
#include <string>

namespace spe
{
    // Persisted program configuration. Glaze reflects these members directly,
    // so field names here are exactly the JSON keys -- no metadata required.
    //
    // The defaults only have to be plausible: every path is pickable from the
    // GUI's path bar (file/directory dialogs) and saved back here.
    struct Config
    {
        // The two Game.prefs files to compare. A leading "~" is expanded to the
        // user's home directory at use time (see expand_tilde).
        std::string prefs_path_a = "data/Game.prefs";
#ifdef _WIN32
        std::string prefs_path_b =
            "~/AppData/Local/Gas Powered Games/Supreme Commander Forged Alliance/Game.prefs";
#else
        std::string prefs_path_b =
            "~/faf-linux/prefix/drive_c/users/steamuser/AppData/Local/"
            "Gas Powered Games/Supreme Commander Forged Alliance/Game.prefs";
#endif

        // Where the installed mods live (one subdirectory per mod, each with a
        // mod_info.lua). Used to resolve the uids in active_mods to real names.
#ifdef _WIN32
        std::string mods_dir =
            "~/Documents/My Games/Gas Powered Games/Supreme Commander Forged Alliance/mods";
#else
        std::string mods_dir = "~/My Games/Gas Powered Games/Supreme Commander Forged Alliance/mods";
#endif
    };

    // Expands a leading "~" (or "~/...") in a path to $HOME. Paths without a
    // leading tilde are returned unchanged.
    std::filesystem::path expand_tilde(const std::string& path);

    // Resolves $XDG_CONFIG_HOME/supcom-prefs-edit/config.json
    // (falling back to ~/.config/...).
    std::filesystem::path config_file_path();

    // Loads the config from disk. If the file does not exist it is created with
    // default values first. Returns the loaded (or default) config.
    Config load_config();

    // Writes the config to config_file_path(), creating parent dirs as needed.
    void save_config(const Config& config);
}
