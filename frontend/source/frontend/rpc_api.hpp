#pragma once

#include <shared/prefs_diff_dto.hpp>

#include <functional>
#include <vector>

namespace spe::rpc
{
    // Calls the backend "Prefs::loadDiff" and delivers the parsed result.
    void loadDiff(std::function<void(dto::DiffResult)> onResult);

    // Sends the staged operations to "Prefs::commit" and delivers the result.
    void commit(std::vector<dto::Operation> const& ops, std::function<void(dto::CommitResult)> onResult);

    // Loads one file's templates in order (side: 0 = A, 1 = B) for the reorder tab.
    void loadTemplates(int side, std::function<void(dto::TemplateSet)> onResult);

    // Sends a new template order to "Templates::reorder".
    void reorderTemplates(dto::ReorderRequest const& request, std::function<void(dto::CommitResult)> onResult);

    // Loads the mod catalogue plus one file's enabled state (side: 0 = A, 1 = B).
    void loadMods(int side, std::function<void(dto::ModSet)> onResult);

    // Writes one file's active_mods to exactly the requested set of uids.
    void applyMods(dto::ModApplyRequest const& request, std::function<void(dto::CommitResult)> onResult);

    // Reads the three configured paths (as stored, tilde unexpanded).
    void loadConfig(std::function<void(dto::PathConfig)> onResult);

    // Persists the three configured paths and echoes back what was stored.
    void saveConfig(dto::PathConfig const& config, std::function<void(dto::PathConfig)> onResult);
}
