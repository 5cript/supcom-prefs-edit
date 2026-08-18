#include "prefs_writer.hpp"

#include "config.hpp"
#include "mods.hpp"
#include "prefs.hpp"

#include <sol/sol.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace spe
{
    namespace
    {
        // ---- A fully-loaded prefs file (every global it defines) -------------
        struct LoadedPrefs
        {
            std::unique_ptr<sol::state> lua;
            sol::environment env;
            std::string lineEnding{"\n"};
        };

        std::string readFileRaw(const std::filesystem::path& path)
        {
            std::ifstream in(path, std::ios::binary);
            if (!in)
                throw std::runtime_error{"cannot open " + path.string()};
            std::ostringstream ss;
            ss << in.rdbuf();
            return ss.str();
        }

        std::string detectLineEnding(std::string const& bytes)
        {
            return bytes.find("\r\n") != std::string::npos ? "\r\n" : "\n";
        }

        LoadedPrefs load_full(const std::filesystem::path& path)
        {
            if (!std::filesystem::exists(path))
                throw std::runtime_error{"prefs file not found: " + path.string()};

            LoadedPrefs lp;
            lp.lua = std::make_unique<sol::state>();
            lp.lineEnding = detectLineEnding(readFileRaw(path));

            auto& lua = *lp.lua;
            lua.open_libraries(sol::lib::base, sol::lib::table, sol::lib::string, sol::lib::math);

            // Run the file inside a sandbox environment whose reads fall back to
            // the std libraries; writes (the file's global assignments) land in
            // `env`, so iterating env yields exactly the file-defined globals.
            lp.env = sol::environment(lua, sol::create, lua.globals());
            const auto result = lua.safe_script_file(path.string(), lp.env, sol::script_pass_on_error);
            if (!result.valid())
            {
                const sol::error err = result;
                throw std::runtime_error{"failed to load " + path.string() + ": " + err.what()};
            }
            return lp;
        }

        // ---- Lua serialization ---------------------------------------------
        const std::set<std::string>& luaKeywords()
        {
            static const std::set<std::string> kw{"and",   "break", "do",     "else",   "elseif", "end",
                                                  "false", "for",   "function", "goto", "if",     "in",
                                                  "local", "nil",   "not",    "or",     "repeat", "return",
                                                  "then",  "true",  "until",  "while"};
            return kw;
        }

        bool isIdentifier(std::string const& s)
        {
            if (s.empty())
                return false;
            if (!(std::isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_'))
                return false;
            for (char c : s)
            {
                if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_'))
                    return false;
            }
            return luaKeywords().find(s) == luaKeywords().end();
        }

        std::string quote(std::string const& s)
        {
            std::string out = "\"";
            for (char c : s)
            {
                switch (c)
                {
                    case '\\':
                        out += "\\\\";
                        break;
                    case '"':
                        out += "\\\"";
                        break;
                    case '\n':
                        out += "\\n";
                        break;
                    case '\r':
                        out += "\\r";
                        break;
                    case '\t':
                        out += "\\t";
                        break;
                    default:
                        out += c;
                }
            }
            out += "\"";
            return out;
        }

        std::string formatNumber(double d)
        {
            if (d == std::floor(d) && std::abs(d) < 9.0e15)
                return std::to_string(static_cast<long long>(d));
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.14g", d);
            return std::string{buf};
        }

        std::string indent(int depth)
        {
            return std::string(static_cast<std::size_t>(depth) * 4, ' ');
        }

        void serializeValue(sol::object const& v, int depth, std::string& out);

        std::string keyRepr(sol::object const& k)
        {
            if (k.get_type() == sol::type::number)
                return "[" + formatNumber(k.as<double>()) + "]";
            const std::string name = k.as<std::string>();
            return isIdentifier(name) ? name : "[" + quote(name) + "]";
        }

        void serializeTable(sol::table const& t, int depth, std::string& out)
        {
            const std::size_t n = t.size();

            // Collect keyed (non-array) entries for deterministic output.
            std::vector<std::pair<std::string, sol::object>> keyed; // sortKey -> value-with-key
            std::vector<std::pair<sol::object, sol::object>> keyedKV;
            for (auto const& kv : t)
            {
                const sol::object k = kv.first;
                if (k.get_type() == sol::type::number)
                {
                    const double d = k.as<double>();
                    const auto i = static_cast<long long>(d);
                    if (d == static_cast<double>(i) && i >= 1 && static_cast<std::size_t>(i) <= n)
                        continue; // part of the array section, emitted below
                }
                std::string sortKey = (k.get_type() == sol::type::string) ? "s:" + k.as<std::string>()
                                                                          : "n:" + formatNumber(k.as<double>());
                keyed.emplace_back(std::move(sortKey), kv.second);
                keyedKV.emplace_back(k, kv.second);
            }

            if (n == 0 && keyedKV.empty())
            {
                out += "{}";
                return;
            }

            out += "{\n";
            // Array part, in order.
            for (std::size_t i = 1; i <= n; ++i)
            {
                out += indent(depth + 1);
                serializeValue(sol::object{t[i]}, depth + 1, out);
                out += ",\n";
            }
            // Keyed part, sorted by sortKey.
            std::vector<std::size_t> order(keyedKV.size());
            for (std::size_t i = 0; i < order.size(); ++i)
                order[i] = i;
            std::sort(order.begin(), order.end(),
                      [&](std::size_t a, std::size_t b) { return keyed[a].first < keyed[b].first; });
            for (std::size_t idx : order)
            {
                out += indent(depth + 1);
                out += keyRepr(keyedKV[idx].first);
                out += " = ";
                serializeValue(keyedKV[idx].second, depth + 1, out);
                out += ",\n";
            }
            out += indent(depth);
            out += "}";
        }

        void serializeValue(sol::object const& v, int depth, std::string& out)
        {
            switch (v.get_type())
            {
                case sol::type::number:
                    out += formatNumber(v.as<double>());
                    break;
                case sol::type::string:
                    out += quote(v.as<std::string>());
                    break;
                case sol::type::boolean:
                    out += v.as<bool>() ? "true" : "false";
                    break;
                case sol::type::table:
                    serializeTable(v.as<sol::table>(), depth, out);
                    break;
                default:
                    out += "nil";
                    break;
            }
        }

        std::string serializeEnv(sol::environment const& env)
        {
            std::vector<std::pair<std::string, sol::object>> globals;
            for (auto const& kv : env)
            {
                if (kv.first.get_type() == sol::type::string)
                    globals.emplace_back(kv.first.as<std::string>(), kv.second);
            }
            std::sort(globals.begin(), globals.end(),
                      [](auto const& a, auto const& b) { return a.first < b.first; });

            std::string out;
            for (auto const& [name, value] : globals)
            {
                out += isIdentifier(name) ? name : "[" + quote(name) + "]";
                out += " = ";
                serializeValue(value, 0, out);
                out += "\n";
            }
            return out;
        }

        // ---- Operation application -----------------------------------------
        sol::table activeProfile(LoadedPrefs& lp)
        {
            sol::optional<sol::table> profile = lp.env["profile"];
            if (!profile)
                throw std::runtime_error{"no 'profile' table"};
            const int current = (*profile)["current"].get_or(1);
            sol::optional<sol::table> profiles = (*profile)["profiles"];
            if (!profiles)
                throw std::runtime_error{"no 'profile.profiles'"};
            sol::optional<sol::table> prof = (*profiles)[current];
            if (!prof)
                throw std::runtime_error{"profile index out of range"};
            return *prof;
        }

        const char* templateField(dto::Section s)
        {
            if (s == dto::Section::GridTemplates)
                return "build_templates";
            if (s == dto::Section::FactoryTemplates)
                return "build_templates_factory";
            return nullptr;
        }

        sol::object copyAcross(sol::object const& v, sol::state& tgt);

        sol::table copyTableAcross(sol::table const& src, sol::state& tgt)
        {
            sol::table dst = tgt.create_table();
            for (auto const& kv : src)
                dst[copyAcross(kv.first, tgt)] = copyAcross(kv.second, tgt);
            return dst;
        }

        sol::object copyAcross(sol::object const& v, sol::state& tgt)
        {
            switch (v.get_type())
            {
                case sol::type::number:
                    return sol::make_object(tgt, v.as<double>());
                case sol::type::string:
                    return sol::make_object(tgt, v.as<std::string>());
                case sol::type::boolean:
                    return sol::make_object(tgt, v.as<bool>());
                case sol::type::table:
                    return copyTableAcross(v.as<sol::table>(), tgt);
                default:
                    return sol::make_object(tgt, sol::lua_nil);
            }
        }

        sol::optional<sol::table> findByName(sol::table const& arr, std::string const& name)
        {
            for (std::size_t i = 1; i <= arr.size(); ++i)
            {
                sol::optional<sol::table> e = arr[i];
                if (e && (*e)["name"].get_or(std::string{}) == name)
                    return e;
            }
            return sol::nullopt;
        }

        sol::table ensureTable(sol::table parent, char const* field, sol::state& state)
        {
            sol::object o = parent[field];
            if (o.get_type() == sol::type::table)
                return o.as<sol::table>();
            sol::table t = state.create_table();
            parent[field] = t;
            return t;
        }

        void upsertTemplate(sol::table arr, std::string const& name, sol::table entry)
        {
            for (std::size_t i = 1; i <= arr.size(); ++i)
            {
                sol::optional<sol::table> e = arr[i];
                if (e && (*e)["name"].get_or(std::string{}) == name)
                {
                    arr[i] = entry;
                    return;
                }
            }
            arr[arr.size() + 1] = entry;
        }

        void removeTemplateByName(sol::table arr, std::string const& name)
        {
            std::vector<sol::object> kept;
            const std::size_t n = arr.size();
            for (std::size_t i = 1; i <= n; ++i)
            {
                sol::optional<sol::table> e = arr[i];
                if (e && (*e)["name"].get_or(std::string{}) == name)
                    continue;
                kept.push_back(sol::object{arr[i]});
            }
            for (std::size_t i = n; i >= 1; --i)
                arr[i] = sol::lua_nil;
            for (std::size_t j = 0; j < kept.size(); ++j)
                arr[j + 1] = kept[j];
        }

        // Reorders an array of template tables to match `desired` (by name).
        // Names not in `desired` keep their relative order at the end. Returns
        // true if the resulting order differs from the original.
        bool reorderArray(sol::table arr, std::vector<std::string> const& desired)
        {
            const std::size_t n = arr.size();
            std::vector<sol::object> entries;
            std::vector<std::string> names;
            entries.reserve(n);
            names.reserve(n);
            for (std::size_t i = 1; i <= n; ++i)
            {
                entries.push_back(sol::object{arr[i]});
                sol::optional<sol::table> e = arr[i];
                names.push_back(e ? (*e)["name"].get_or(std::string{}) : std::string{});
            }

            std::vector<sol::object> ordered;
            std::vector<bool> used(n, false);
            ordered.reserve(n);
            for (auto const& dn : desired)
            {
                for (std::size_t i = 0; i < n; ++i)
                {
                    if (!used[i] && names[i] == dn)
                    {
                        ordered.push_back(entries[i]);
                        used[i] = true;
                        break;
                    }
                }
            }
            for (std::size_t i = 0; i < n; ++i)
                if (!used[i])
                    ordered.push_back(entries[i]);

            std::vector<std::string> newNames;
            newNames.reserve(ordered.size());
            for (auto const& o : ordered)
                newNames.push_back(sol::table{o}["name"].get_or(std::string{}));
            if (newNames == names)
                return false;

            for (std::size_t i = n; i >= 1; --i)
                arr[i] = sol::lua_nil;
            for (std::size_t j = 0; j < ordered.size(); ++j)
                arr[j + 1] = ordered[j];
            return true;
        }

        // ---- Flat (non-template) sections ----------------------------------
        // Keybinds, key actions, game options, mods and colors are all "one
        // value at one place in a table". Locating that place is the only thing
        // that differs between them, so copy/remove are written once.
        struct Slot
        {
            sol::table container;
            sol::object key;
        };

        // The per-profile table a section's entries live in (nullptr if the
        // section is not a simple profile-level map).
        const char* profileField(dto::Section s)
        {
            switch (s)
            {
                case dto::Section::Keybinds:
                    return "UserKeyMap";
                case dto::Section::KeyActions:
                    return "UserKeyActions";
                case dto::Section::GameOptions:
                    return "options";
                default:
                    return nullptr;
            }
        }

        // "Allies[3]" -> ("Allies", 3). Anything else is a flag on
        // teamColorSettings itself (autoEnable, changeColorsInScore).
        bool parseColorKey(std::string const& key, std::string& group, int& index)
        {
            const auto open = key.find('[');
            if (open == std::string::npos || key.back() != ']')
                return false;
            group = key.substr(0, open);
            const std::string num = key.substr(open + 1, key.size() - open - 2);
            if (num.empty() || num.find_first_not_of("0123456789") != std::string::npos)
                return false;
            index = std::stoi(num);
            return true;
        }

        sol::optional<sol::table> subTable(sol::table parent, char const* field, sol::state& state, bool create)
        {
            const sol::object o = parent[field];
            if (o.get_type() == sol::type::table)
                return o.as<sol::table>();
            if (!create)
                return sol::nullopt;
            return ensureTable(parent, field, state);
        }

        sol::optional<Slot> resolveSlot(LoadedPrefs& lp, dto::Section section, std::string const& key, bool create)
        {
            sol::state& state = *lp.lua;

            if (section == dto::Section::Mods)
            {
                // active_mods is a top-level global, not part of any profile.
                const sol::object o = lp.env["active_mods"];
                if (o.get_type() == sol::type::table)
                    return Slot{o.as<sol::table>(), sol::make_object(state, key)};
                if (!create)
                    return sol::nullopt;
                sol::table created = state.create_table();
                lp.env["active_mods"] = created;
                return Slot{created, sol::make_object(state, key)};
            }

            sol::table prof = activeProfile(lp);

            if (const char* field = profileField(section))
            {
                auto table = subTable(prof, field, state, create);
                if (!table)
                    return sol::nullopt;
                return Slot{*table, sol::make_object(state, key)};
            }

            if (section == dto::Section::Colors)
            {
                auto settings = subTable(prof, "teamColorSettings", state, create);
                if (!settings)
                    return sol::nullopt;

                std::string group;
                int index = 0;
                if (!parseColorKey(key, group, index))
                    return Slot{*settings, sol::make_object(state, key)}; // autoEnable & co.

                auto colors = subTable(*settings, "colors", state, create);
                if (!colors)
                    return sol::nullopt;
                auto list = subTable(*colors, group.c_str(), state, create);
                if (!list)
                    return sol::nullopt;
                return Slot{*list, sol::make_object(state, index)};
            }

            return sol::nullopt;
        }

        // Copying single colour slots can leave gaps in a colour array (slot 5
        // copied into a file that had none). Lua's array part stops at the first
        // gap, so squeeze each group back to 1..n before writing.
        void compactColorArrays(LoadedPrefs& lp)
        {
            sol::table prof = activeProfile(lp);
            auto settings = subTable(prof, "teamColorSettings", *lp.lua, false);
            if (!settings)
                return;
            auto colors = subTable(*settings, "colors", *lp.lua, false);
            if (!colors)
                return;

            for (auto const& kv : *colors)
            {
                if (kv.second.get_type() != sol::type::table)
                    continue;
                sol::table list = kv.second.as<sol::table>();

                std::vector<sol::object> kept;
                for (int i = 1; i <= 64; ++i)
                {
                    const sol::object v = list[i];
                    if (v.get_type() == sol::type::string)
                        kept.push_back(v);
                }
                for (int i = 1; i <= 64; ++i)
                    list[i] = sol::lua_nil;
                for (std::size_t i = 0; i < kept.size(); ++i)
                    list[i + 1] = kept[i];
            }
        }

        void applyFlatOp(LoadedPrefs& src, LoadedPrefs& tgt, dto::Operation const& op)
        {
            if (op.type == dto::OpType::Copy)
            {
                auto from = resolveSlot(src, op.section, op.key, false);
                if (!from)
                    throw std::runtime_error{"source has no such entry: " + op.key};
                const sol::object value = from->container[from->key];
                if (value.get_type() == sol::type::lua_nil)
                    throw std::runtime_error{"source has no such entry: " + op.key};

                auto to = resolveSlot(tgt, op.section, op.key, true);
                if (!to)
                    throw std::runtime_error{"cannot place entry in target: " + op.key};
                to->container[to->key] = copyAcross(value, *tgt.lua);
            }
            else
            {
                auto at = resolveSlot(src, op.section, op.key, false);
                if (at)
                    at->container[at->key] = sol::lua_nil;
            }
        }

        void applyOp(LoadedPrefs& A, LoadedPrefs& B, dto::Operation const& op, bool& modA, bool& modB)
        {
            const bool sourceIsA = (op.source == dto::Side::A);
            LoadedPrefs& src = sourceIsA ? A : B;
            LoadedPrefs& tgt = sourceIsA ? B : A;
            const char* field = templateField(op.section);
            const bool isTemplate = (field != nullptr);

            if (op.type == dto::OpType::Copy)
            {
                if (isTemplate)
                {
                    sol::table srcProf = activeProfile(src);
                    sol::table tgtProf = activeProfile(tgt);
                    sol::optional<sol::table> srcArr = srcProf[field];
                    if (!srcArr)
                        throw std::runtime_error{std::string{"source has no "} + field};
                    auto entry = findByName(*srcArr, op.key);
                    if (!entry)
                        throw std::runtime_error{"template not found: " + op.key};
                    sol::table copied = copyTableAcross(*entry, *tgt.lua);
                    sol::table tgtArr = ensureTable(tgtProf, field, *tgt.lua);
                    upsertTemplate(tgtArr, op.key, copied);
                }
                else
                {
                    applyFlatOp(src, tgt, op);
                }
                (sourceIsA ? modB : modA) = true;
            }
            else // Remove
            {
                auto removeFrom = [&](LoadedPrefs& lp, bool& mod) {
                    if (isTemplate)
                    {
                        sol::table prof = activeProfile(lp);
                        sol::optional<sol::table> arr = prof[field];
                        if (arr)
                            removeTemplateByName(*arr, op.key);
                    }
                    else
                    {
                        applyFlatOp(lp, lp, op);
                    }
                    mod = true;
                };

                if (sourceIsA)
                    removeFrom(A, modA);
                else
                    removeFrom(B, modB);
                if (op.bothSides)
                {
                    if (sourceIsA)
                        removeFrom(B, modB);
                    else
                        removeFrom(A, modA);
                }
            }
        }

        // ---- File writing --------------------------------------------------
        std::filesystem::path nextBackupPath(const std::filesystem::path& file)
        {
            for (int n = 1;; ++n)
            {
                std::filesystem::path cand = file;
                cand += ".bak." + std::to_string(n);
                if (!std::filesystem::exists(cand))
                    return cand;
            }
        }

        std::string applyLineEnding(std::string const& content, std::string const& ending)
        {
            if (ending == "\n")
                return content;
            std::string out;
            out.reserve(content.size() + content.size() / 20);
            for (char c : content)
            {
                if (c == '\n')
                    out += "\r\n";
                else
                    out += c;
            }
            return out;
        }

        std::string writeWithBackup(const std::filesystem::path& path, std::string const& content,
                                    std::string const& ending)
        {
            const auto backup = nextBackupPath(path);
            std::filesystem::copy_file(path, backup);

            const std::string bytes = applyLineEnding(content, ending);
            std::filesystem::path tmp = path;
            tmp += ".tmp";
            {
                std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
                if (!out)
                    throw std::runtime_error{"cannot write " + tmp.string()};
                out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            }
            std::filesystem::rename(tmp, path); // same directory -> atomic
            return backup.string();
        }
    }

    std::string load_and_serialize(const std::filesystem::path& path)
    {
        LoadedPrefs lp = load_full(path);
        return serializeEnv(lp.env);
    }

    dto::TemplateSet load_template_set(const std::filesystem::path& path)
    {
        dto::TemplateSet set;
        set.path = path.string();
        try
        {
            const Prefs p = load_prefs(path);
            dto::TemplateOrder grid{dto::Section::GridTemplates, {}};
            for (auto const& t : p.grid_templates)
                grid.names.push_back(t.name);
            dto::TemplateOrder factory{dto::Section::FactoryTemplates, {}};
            for (auto const& t : p.factory_templates)
                factory.names.push_back(t.name);
            set.sections = {grid, factory};
            set.ok = true;
        }
        catch (std::exception const& e)
        {
            set.ok = false;
            set.error = e.what();
        }
        return set;
    }

    dto::ModSet load_mod_set(const Config& cfg, dto::Side side)
    {
        dto::ModSet set;
        const auto modsDir = expand_tilde(cfg.mods_dir);
        set.modsDir = modsDir.string();
        try
        {
            const auto path =
                (side == dto::Side::A) ? expand_tilde(cfg.prefs_path_a) : expand_tilde(cfg.prefs_path_b);
            set.path = path.string();

            const Prefs prefs = load_prefs(path);
            auto installed = scan_installed_mods(modsDir);

            for (auto& [uid, info] : installed)
            {
                const auto active = prefs.active_mods.find(uid);
                info.enabled = (active != prefs.active_mods.end() && active->second == "true");
                set.mods.push_back(info);
            }

            // Mods the file has enabled but that are not installed here: still
            // listed, so they can be seen (and switched off) rather than silently
            // ignored.
            for (auto const& [uid, value] : prefs.active_mods)
            {
                if (installed.contains(uid))
                    continue;
                dto::ModInfo orphan;
                orphan.uid = uid;
                orphan.name = uid;
                orphan.installed = false;
                orphan.enabled = (value == "true");
                set.mods.push_back(std::move(orphan));
            }

            // Enabled first, then alphabetically: what is on is what matters.
            std::sort(set.mods.begin(), set.mods.end(), [](dto::ModInfo const& x, dto::ModInfo const& y) {
                if (x.enabled != y.enabled)
                    return x.enabled;
                return x.name < y.name;
            });
            set.ok = true;
        }
        catch (std::exception const& e)
        {
            set.ok = false;
            set.error = e.what();
        }
        return set;
    }

    dto::CommitResult apply_mods(const Config& cfg, const dto::ModApplyRequest& request)
    {
        dto::CommitResult result;
        try
        {
            // Wiping every mod is almost always an accident (an unloaded list, a
            // failed RPC), and the user only finds out next time they launch the
            // game. Make it impossible to do by omission.
            if (request.enabled.empty() && !request.allowEmpty)
                throw std::runtime_error{
                    "refusing to disable every mod: the mod list looks unloaded. Reload the Mods tab and try again."};

            const auto path = (request.side == dto::Side::A) ? expand_tilde(cfg.prefs_path_a)
                                                             : expand_tilde(cfg.prefs_path_b);

            LoadedPrefs lp = load_full(path);

            // Desired state: exactly these uids true, everything else gone.
            const std::set<std::string> desired{request.enabled.begin(), request.enabled.end()};

            const sol::object existing = lp.env["active_mods"];
            sol::table active = (existing.get_type() == sol::type::table) ? existing.as<sol::table>()
                                                                          : lp.lua->create_table();
            lp.env["active_mods"] = active;

            std::set<std::string> current;
            for (auto const& kv : active)
            {
                if (kv.first.get_type() == sol::type::string && kv.second.get_type() == sol::type::boolean &&
                    kv.second.as<bool>())
                    current.insert(kv.first.as<std::string>());
            }

            if (current != desired)
            {
                for (auto const& uid : current)
                    active[uid] = sol::lua_nil;
                for (auto const& uid : desired)
                    active[uid] = true;

                result.backupsCreated.push_back(writeWithBackup(path, serializeEnv(lp.env), lp.lineEnding));
                result.filesWritten.push_back(path.string());
            }
            result.ok = true;
        }
        catch (std::exception const& e)
        {
            result.ok = false;
            result.error = e.what();
        }
        return result;
    }

    dto::CommitResult reorder_templates(const Config& cfg, const dto::ReorderRequest& request)
    {
        dto::CommitResult result;
        try
        {
            const auto path =
                (request.side == dto::Side::A) ? expand_tilde(cfg.prefs_path_a) : expand_tilde(cfg.prefs_path_b);

            LoadedPrefs lp = load_full(path);
            sol::table prof = activeProfile(lp);

            bool modified = false;
            for (auto const& order : request.sections)
            {
                const char* field = templateField(order.section);
                if (!field)
                    continue;
                sol::optional<sol::table> arr = prof[field];
                if (!arr)
                    continue;
                if (reorderArray(*arr, order.names))
                    modified = true;
            }

            if (modified)
            {
                result.backupsCreated.push_back(writeWithBackup(path, serializeEnv(lp.env), lp.lineEnding));
                result.filesWritten.push_back(path.string());
            }
            result.ok = true;
        }
        catch (std::exception const& e)
        {
            result.ok = false;
            result.error = e.what();
        }
        return result;
    }

    dto::CommitResult commit_operations(const Config& cfg, const std::vector<dto::Operation>& ops)
    {
        dto::CommitResult result;
        try
        {
            const auto pathA = expand_tilde(cfg.prefs_path_a);
            const auto pathB = expand_tilde(cfg.prefs_path_b);

            LoadedPrefs A = load_full(pathA);
            LoadedPrefs B = load_full(pathB);

            bool modA = false;
            bool modB = false;
            bool colorsTouched = false;
            for (auto const& op : ops)
            {
                applyOp(A, B, op, modA, modB);
                colorsTouched = colorsTouched || op.section == dto::Section::Colors;
            }

            if (colorsTouched)
            {
                if (modA)
                    compactColorArrays(A);
                if (modB)
                    compactColorArrays(B);
            }

            if (modA)
            {
                result.backupsCreated.push_back(writeWithBackup(pathA, serializeEnv(A.env), A.lineEnding));
                result.filesWritten.push_back(pathA.string());
            }
            if (modB)
            {
                result.backupsCreated.push_back(writeWithBackup(pathB, serializeEnv(B.env), B.lineEnding));
                result.filesWritten.push_back(pathB.string());
            }
            result.ok = true;
        }
        catch (std::exception const& e)
        {
            result.ok = false;
            result.error = e.what();
        }
        return result;
    }
}
