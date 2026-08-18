#pragma once

#include "config.hpp"

#include <shared/prefs_diff_dto.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace spe
{
    // Loads a Game.prefs fully (every global it defines) and re-serializes it
    // back to valid Lua. With no edits this should round-trip: the game (and our
    // own loader) reads the output identically. Used by the round-trip self-test.
    std::string load_and_serialize(const std::filesystem::path& path);

    // Applies the staged operations to the two configured prefs files. For each
    // file that actually changes: writes a counted backup (Game.prefs.bak.N)
    // first, then atomically replaces the file with the re-serialized result.
    dto::CommitResult commit_operations(const Config& cfg, const std::vector<dto::Operation>& ops);

    // Returns the reorderable templates (grid + factory) of a file, in file order.
    dto::TemplateSet load_template_set(const std::filesystem::path& path);

    // Rewrites the template arrays of one configured file into the requested
    // order. Writes a counted backup first, and only writes if the order changed.
    dto::CommitResult reorder_templates(const Config& cfg, const dto::ReorderRequest& request);

    // Every mod known for one file: those installed in cfg.mods_dir (with their
    // mod_info.lua metadata) plus any active_mods uid with no mod installed.
    dto::ModSet load_mod_set(const Config& cfg, dto::Side side);

    // Rewrites one file's active_mods to exactly the requested uids. Writes a
    // counted backup first, and only writes if the enabled set actually changed.
    dto::CommitResult apply_mods(const Config& cfg, const dto::ModApplyRequest& request);
}
