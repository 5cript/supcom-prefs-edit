#pragma once

#include "prefs.hpp"

#include <shared/prefs_diff_dto.hpp>

#include <map>
#include <ostream>
#include <string>

namespace spe
{
    // Compares the keybinds and build templates of two prefs and writes a
    // human-readable report to `out`. `label_a` / `label_b` name the two sides.
    // Returns true if any differences were found.
    bool diff_prefs(const Prefs& a, const Prefs& b, const std::string& label_a, const std::string& label_b,
                    std::ostream& out);

    // Structured diff for the GUI: only differing entries, grouped into sections
    // in fixed order. `pathA`/`pathB` are echoed into the result. `mod_names`
    // maps a mod uid to its display name (from the mods directory) so the Mods
    // section shows names instead of uids; unknown uids fall back to the uid.
    dto::DiffResult build_diff(const Prefs& a, const Prefs& b, const std::string& pathA, const std::string& pathB,
                               const std::map<std::string, std::string>& mod_names = {});
}
