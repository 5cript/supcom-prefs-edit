#pragma once

// Data-transfer objects crossing the RPC boundary between the native backend
// and the WASM frontend. Header-only: the only dependency is nlohmann/json,
// which Nui provides on both sides. NOTHING native-only (sol2/lua/glaze/fs)
// may be referenced here.

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace spe::dto
{
    // The comparable areas of a Game.prefs, in fixed display order.
    enum class Section
    {
        Keybinds = 0,
        GridTemplates = 1,
        FactoryTemplates = 2,
        // profile.profiles[n].UserKeyActions: the action definitions that modded
        // keybinds refer to. A keybind is dead without its action definition.
        KeyActions = 3,
        // profile.profiles[n].teamColorSettings: ARGB hex strings.
        Colors = 4,
        // profile.profiles[n].options: graphics / audio / UI settings.
        GameOptions = 5,
        // Top-level active_mods: mod uid -> enabled.
        Mods = 6,
    };

    enum class DiffKind
    {
        OnlyInA = 0,
        OnlyInB = 1,
        Changed = 2,
    };

    enum class Side
    {
        A = 0,
        B = 1,
    };

    enum class OpType
    {
        Copy = 0,   // copy this entry to the OTHER side (add or overwrite)
        Remove = 1, // remove this entry
    };

    // One differing entry. `key` identifies it within its section: the key combo
    // for keybinds, the template `name` for templates, the mod uid for mods, the
    // option name for game options, "Allies[3]" for colors. valueA/valueB are the
    // rendered strings (empty when absent on that side). `label` is an optional
    // friendlier caption for the key (a mod's name for its uid); empty means
    // "display the key itself".
    struct DiffEntry
    {
        Section section{};
        DiffKind kind{};
        std::string key;
        std::string valueA;
        std::string valueB;
        std::string label;
    };

    struct SectionDiff
    {
        Section section{};
        std::vector<DiffEntry> entries;
    };

    struct DiffResult
    {
        std::string pathA;
        std::string pathB;
        std::vector<SectionDiff> sections;
        bool ok{true};
        std::string error;
    };

    // A staged mutation produced by the frontend, applied by the backend on commit.
    struct Operation
    {
        Section section{};
        std::string key;
        OpType type{};
        Side source{};        // the side the user acted from
        bool bothSides{false}; // Remove: also remove from the other side if present
    };

    struct CommitResult
    {
        bool ok{false};
        std::string error;
        std::vector<std::string> backupsCreated;
        std::vector<std::string> filesWritten;
    };

    // The ordered template names of one section (used by the reorder tab).
    struct TemplateOrder
    {
        Section section{};
        std::vector<std::string> names;
    };

    // All reorderable templates of one file, in current file order.
    struct TemplateSet
    {
        std::string path;
        bool ok{true};
        std::string error;
        std::vector<TemplateOrder> sections;
    };

    // A request to rewrite one file's template arrays into the given order.
    struct ReorderRequest
    {
        Side side{};
        std::vector<TemplateOrder> sections;
    };

    // One mod, as shown on the Mods tab. Metadata (name/author/...) comes from
    // the mod's mod_info.lua in the mods directory; `enabled` comes from the
    // prefs file's active_mods table. A mod listed in active_mods with no
    // matching mod_info.lua is reported with installed = false.
    struct ModInfo
    {
        std::string uid;
        std::string name;
        std::string author;
        std::string description;
        int version{0};
        bool uiOnly{false};
        bool installed{true};
        bool enabled{false};
    };

    // Every mod relevant to one prefs file: installed ones plus any orphaned
    // active_mods entries. Sorted enabled-first, then by name.
    struct ModSet
    {
        std::string path;
        std::string modsDir;
        bool ok{true};
        std::string error;
        std::vector<ModInfo> mods;
    };

    // The three configured paths, as they are stored in config.json (i.e. still
    // possibly containing a leading "~"). The frontend edits these through the
    // path bar and hands them straight back for saving.
    struct PathConfig
    {
        std::string prefsPathA;
        std::string prefsPathB;
        std::string modsDir;
        bool ok{true};
        std::string error;
    };

    // A request to rewrite one file's active_mods to exactly this set of uids.
    // An empty `enabled` disables every mod, which is indistinguishable from "the
    // mod list never loaded" -- and silently wiping active_mods is exactly the
    // accident worth preventing. So the backend rejects an empty set unless the
    // frontend explicitly confirms it meant it.
    struct ModApplyRequest
    {
        Side side{};
        std::vector<std::string> enabled;
        bool allowEmpty{false};
    };

    // --- JSON (nlohmann) -----------------------------------------------------
    // Enums serialize as their integer value; keep frontend/backend in lockstep.

    inline void to_json(nlohmann::json& j, DiffEntry const& e)
    {
        j = nlohmann::json{
            {"section", static_cast<int>(e.section)},
            {"kind", static_cast<int>(e.kind)},
            {"key", e.key},
            {"valueA", e.valueA},
            {"valueB", e.valueB},
            {"label", e.label},
        };
    }
    inline void from_json(nlohmann::json const& j, DiffEntry& e)
    {
        e.section = static_cast<Section>(j.at("section").get<int>());
        e.kind = static_cast<DiffKind>(j.at("kind").get<int>());
        j.at("key").get_to(e.key);
        j.at("valueA").get_to(e.valueA);
        j.at("valueB").get_to(e.valueB);
        j.at("label").get_to(e.label);
    }

    inline void to_json(nlohmann::json& j, SectionDiff const& s)
    {
        j = nlohmann::json{
            {"section", static_cast<int>(s.section)},
            {"entries", s.entries},
        };
    }
    inline void from_json(nlohmann::json const& j, SectionDiff& s)
    {
        s.section = static_cast<Section>(j.at("section").get<int>());
        j.at("entries").get_to(s.entries);
    }

    inline void to_json(nlohmann::json& j, DiffResult const& r)
    {
        j = nlohmann::json{
            {"pathA", r.pathA},
            {"pathB", r.pathB},
            {"sections", r.sections},
            {"ok", r.ok},
            {"error", r.error},
        };
    }
    inline void from_json(nlohmann::json const& j, DiffResult& r)
    {
        j.at("pathA").get_to(r.pathA);
        j.at("pathB").get_to(r.pathB);
        j.at("sections").get_to(r.sections);
        j.at("ok").get_to(r.ok);
        j.at("error").get_to(r.error);
    }

    inline void to_json(nlohmann::json& j, Operation const& o)
    {
        j = nlohmann::json{
            {"section", static_cast<int>(o.section)},
            {"key", o.key},
            {"type", static_cast<int>(o.type)},
            {"source", static_cast<int>(o.source)},
            {"bothSides", o.bothSides},
        };
    }
    inline void from_json(nlohmann::json const& j, Operation& o)
    {
        o.section = static_cast<Section>(j.at("section").get<int>());
        j.at("key").get_to(o.key);
        o.type = static_cast<OpType>(j.at("type").get<int>());
        o.source = static_cast<Side>(j.at("source").get<int>());
        j.at("bothSides").get_to(o.bothSides);
    }

    inline void to_json(nlohmann::json& j, CommitResult const& r)
    {
        j = nlohmann::json{
            {"ok", r.ok},
            {"error", r.error},
            {"backupsCreated", r.backupsCreated},
            {"filesWritten", r.filesWritten},
        };
    }
    inline void from_json(nlohmann::json const& j, CommitResult& r)
    {
        j.at("ok").get_to(r.ok);
        j.at("error").get_to(r.error);
        j.at("backupsCreated").get_to(r.backupsCreated);
        j.at("filesWritten").get_to(r.filesWritten);
    }

    inline void to_json(nlohmann::json& j, TemplateOrder const& t)
    {
        j = nlohmann::json{{"section", static_cast<int>(t.section)}, {"names", t.names}};
    }
    inline void from_json(nlohmann::json const& j, TemplateOrder& t)
    {
        t.section = static_cast<Section>(j.at("section").get<int>());
        j.at("names").get_to(t.names);
    }

    inline void to_json(nlohmann::json& j, TemplateSet const& s)
    {
        j = nlohmann::json{{"path", s.path}, {"ok", s.ok}, {"error", s.error}, {"sections", s.sections}};
    }
    inline void from_json(nlohmann::json const& j, TemplateSet& s)
    {
        j.at("path").get_to(s.path);
        j.at("ok").get_to(s.ok);
        j.at("error").get_to(s.error);
        j.at("sections").get_to(s.sections);
    }

    inline void to_json(nlohmann::json& j, ReorderRequest const& r)
    {
        j = nlohmann::json{{"side", static_cast<int>(r.side)}, {"sections", r.sections}};
    }
    inline void from_json(nlohmann::json const& j, ReorderRequest& r)
    {
        r.side = static_cast<Side>(j.at("side").get<int>());
        j.at("sections").get_to(r.sections);
    }

    inline void to_json(nlohmann::json& j, ModInfo const& m)
    {
        j = nlohmann::json{
            {"uid", m.uid},
            {"name", m.name},
            {"author", m.author},
            {"description", m.description},
            {"version", m.version},
            {"uiOnly", m.uiOnly},
            {"installed", m.installed},
            {"enabled", m.enabled},
        };
    }
    inline void from_json(nlohmann::json const& j, ModInfo& m)
    {
        j.at("uid").get_to(m.uid);
        j.at("name").get_to(m.name);
        j.at("author").get_to(m.author);
        j.at("description").get_to(m.description);
        j.at("version").get_to(m.version);
        j.at("uiOnly").get_to(m.uiOnly);
        j.at("installed").get_to(m.installed);
        j.at("enabled").get_to(m.enabled);
    }

    inline void to_json(nlohmann::json& j, ModSet const& s)
    {
        j = nlohmann::json{
            {"path", s.path}, {"modsDir", s.modsDir}, {"ok", s.ok}, {"error", s.error}, {"mods", s.mods}};
    }
    inline void from_json(nlohmann::json const& j, ModSet& s)
    {
        j.at("path").get_to(s.path);
        j.at("modsDir").get_to(s.modsDir);
        j.at("ok").get_to(s.ok);
        j.at("error").get_to(s.error);
        j.at("mods").get_to(s.mods);
    }

    inline void to_json(nlohmann::json& j, PathConfig const& c)
    {
        j = nlohmann::json{
            {"prefsPathA", c.prefsPathA},
            {"prefsPathB", c.prefsPathB},
            {"modsDir", c.modsDir},
            {"ok", c.ok},
            {"error", c.error},
        };
    }
    inline void from_json(nlohmann::json const& j, PathConfig& c)
    {
        j.at("prefsPathA").get_to(c.prefsPathA);
        j.at("prefsPathB").get_to(c.prefsPathB);
        j.at("modsDir").get_to(c.modsDir);
        j.at("ok").get_to(c.ok);
        j.at("error").get_to(c.error);
    }

    inline void to_json(nlohmann::json& j, ModApplyRequest const& r)
    {
        j = nlohmann::json{
            {"side", static_cast<int>(r.side)}, {"enabled", r.enabled}, {"allowEmpty", r.allowEmpty}};
    }
    inline void from_json(nlohmann::json const& j, ModApplyRequest& r)
    {
        r.side = static_cast<Side>(j.at("side").get<int>());
        j.at("enabled").get_to(r.enabled);
        j.at("allowEmpty").get_to(r.allowEmpty);
    }
}
