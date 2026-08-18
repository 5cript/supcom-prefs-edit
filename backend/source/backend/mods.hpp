#pragma once

#include <shared/prefs_diff_dto.hpp>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace spe
{
    // Scans a mods directory (one subdirectory per mod, each holding a
    // mod_info.lua) and returns the metadata of every mod found, keyed by uid.
    // A missing or unreadable directory yields an empty map rather than throwing:
    // the mod catalogue is a nicety, and the prefs files remain usable without it.
    std::map<std::string, dto::ModInfo> scan_installed_mods(const std::filesystem::path& mods_dir);
}
