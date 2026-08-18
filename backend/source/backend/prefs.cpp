#include "prefs.hpp"

#include <sol/sol.hpp>

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace spe
{
    namespace
    {
        // A canonical, comparable rendering of a scalar Lua value. Numbers use
        // the same integer/`%.14g` shape as the writer, so a value that
        // round-trips through us does not show up as a spurious diff.
        std::string render_scalar(const sol::object& v)
        {
            switch (v.get_type())
            {
                case sol::type::boolean:
                    return v.as<bool>() ? "true" : "false";
                case sol::type::string:
                    return v.as<std::string>();
                case sol::type::number:
                {
                    const double d = v.as<double>();
                    if (d == std::floor(d) && std::abs(d) < 9.0e15)
                        return std::to_string(static_cast<long long>(d));
                    char buf[32];
                    std::snprintf(buf, sizeof(buf), "%.14g", d);
                    return std::string{buf};
                }
                case sol::type::table:
                    return "{table}";
                default:
                    return "nil";
            }
        }
        // The active profile table: profile.profiles[profile.current].
        sol::table active_profile(sol::state& lua, const std::filesystem::path& path)
        {
            sol::optional<sol::table> profile = lua["profile"];
            if (!profile)
            {
                throw std::runtime_error{path.string() + ": no 'profile' table found"};
            }

            const int current = (*profile)["current"].get_or(1);
            sol::optional<sol::table> profiles = (*profile)["profiles"];
            if (!profiles)
            {
                throw std::runtime_error{path.string() + ": 'profile.profiles' is missing"};
            }

            sol::optional<sol::table> prof = (*profiles)[current];
            if (!prof)
            {
                throw std::runtime_error{path.string() + ": profile index " + std::to_string(current) +
                                         " does not exist"};
            }
            return *prof;
        }

        std::map<std::string, std::string> read_keybinds(const sol::table& profile)
        {
            std::map<std::string, std::string> keybinds;

            sol::optional<sol::table> keymap = profile["UserKeyMap"];
            if (!keymap)
            {
                return keybinds;
            }

            for (const auto& [key, value] : *keymap)
            {
                if (key.is<std::string>() && value.is<std::string>())
                {
                    keybinds.emplace(key.as<std::string>(), value.as<std::string>());
                }
            }
            return keybinds;
        }

        // UserKeyActions: name -> { category = ..., action = ..., order = ... }.
        // Only category+action matter for comparison; `order` is display sugar
        // that differs freely between installs.
        std::map<std::string, std::string> read_key_actions(const sol::table& profile)
        {
            std::map<std::string, std::string> actions;

            sol::optional<sol::table> table = profile["UserKeyActions"];
            if (!table)
            {
                return actions;
            }

            for (const auto& [key, value] : *table)
            {
                if (!key.is<std::string>() || value.get_type() != sol::type::table)
                {
                    continue;
                }
                const sol::table def = value.as<sol::table>();
                const std::string category = def["category"].get_or(std::string{});
                const std::string action = def["action"].get_or(std::string{});
                actions.emplace(key.as<std::string>(), category.empty() ? action : category + " | " + action);
            }
            return actions;
        }

        // teamColorSettings.colors is { Player = {...}, Allies = {...}, ... },
        // each a 1-based array of "aarrggbb" strings. Flatten to "Allies[3]" keys
        // so each slot diffs and syncs independently.
        std::map<std::string, std::string> read_colors(const sol::table& profile)
        {
            std::map<std::string, std::string> colors;

            sol::optional<sol::table> settings = profile["teamColorSettings"];
            if (!settings)
            {
                return colors;
            }

            for (const char* flag : {"autoEnable", "changeColorsInScore"})
            {
                const sol::object v = (*settings)[flag];
                if (v.valid() && v.get_type() != sol::type::lua_nil)
                {
                    colors.emplace(flag, render_scalar(v));
                }
            }

            sol::optional<sol::table> groups = (*settings)["colors"];
            if (!groups)
            {
                return colors;
            }

            for (const char* group : {"Player", "Allies", "Enemies", "Neutral"})
            {
                sol::optional<sol::table> list = (*groups)[group];
                if (!list)
                {
                    continue;
                }
                for (std::size_t i = 1; i <= list->size(); ++i)
                {
                    const sol::object v = (*list)[i];
                    if (v.get_type() == sol::type::string)
                    {
                        colors.emplace(std::string{group} + "[" + std::to_string(i) + "]", v.as<std::string>());
                    }
                }
            }
            return colors;
        }

        // options: a flat map of scalars (a couple of nested tables exist; they
        // are rendered as "{table}" and are not individually syncable).
        std::map<std::string, std::string> read_options(const sol::table& profile)
        {
            std::map<std::string, std::string> options;

            sol::optional<sol::table> table = profile["options"];
            if (!table)
            {
                return options;
            }

            for (const auto& [key, value] : *table)
            {
                if (key.is<std::string>())
                {
                    options.emplace(key.as<std::string>(), render_scalar(value));
                }
            }
            return options;
        }

        // active_mods is a top-level global (not per-profile): uid -> boolean.
        std::map<std::string, std::string> read_active_mods(sol::state& lua)
        {
            std::map<std::string, std::string> mods;

            sol::optional<sol::table> table = lua["active_mods"];
            if (!table)
            {
                return mods;
            }

            for (const auto& [key, value] : *table)
            {
                if (key.is<std::string>())
                {
                    mods.emplace(key.as<std::string>(), render_scalar(value));
                }
            }
            return mods;
        }

        // Common header for a template entry: pulls name/icon and the
        // templateData table. Returns false if there is no templateData.
        bool template_header(const sol::table& entry, BuildTemplate& out, sol::optional<sol::table>& data_out)
        {
            out.name = entry["name"].get_or(std::string{});
            out.icon = entry["icon"].get_or(std::string{});
            data_out = entry["templateData"];
            return data_out.has_value();
        }

        // Factory templates: templateData is a list of { id = ..., count = ... }.
        std::vector<BuildTemplate> read_factory_templates(const sol::table& profile)
        {
            std::vector<BuildTemplate> templates;

            sol::optional<sol::table> factory = profile["build_templates_factory"];
            if (!factory)
            {
                return templates;
            }

            for (std::size_t i = 1; i <= factory->size(); ++i)
            {
                sol::optional<sol::table> entry = (*factory)[i];
                if (!entry)
                {
                    continue;
                }

                BuildTemplate tmpl;
                sol::optional<sol::table> data;
                if (!template_header(*entry, tmpl, data))
                {
                    templates.push_back(std::move(tmpl));
                    continue;
                }

                for (std::size_t j = 1; j <= data->size(); ++j)
                {
                    sol::optional<sol::table> item = (*data)[j];
                    if (!item)
                    {
                        continue;
                    }
                    const std::string id = (*item)["id"].get_or(std::string{});
                    const int count = (*item)["count"].get_or(0);
                    tmpl.parts.push_back(id + " x" + std::to_string(count));
                }

                templates.push_back(std::move(tmpl));
            }
            return templates;
        }

        // Grid templates: templateData starts with two numbers (width, height)
        // followed by building entries { id, blueprintHash, x, y }.
        std::vector<BuildTemplate> read_grid_templates(const sol::table& profile)
        {
            std::vector<BuildTemplate> templates;

            sol::optional<sol::table> grid = profile["build_templates"];
            if (!grid)
            {
                return templates;
            }

            for (std::size_t i = 1; i <= grid->size(); ++i)
            {
                sol::optional<sol::table> entry = (*grid)[i];
                if (!entry)
                {
                    continue;
                }

                BuildTemplate tmpl;
                sol::optional<sol::table> data;
                if (!template_header(*entry, tmpl, data))
                {
                    templates.push_back(std::move(tmpl));
                    continue;
                }

                // Leading width/height, if present, become the first "part".
                if (data->size() >= 2 && (*data)[1].is<int>() && (*data)[2].is<int>())
                {
                    const int w = (*data)[1];
                    const int h = (*data)[2];
                    tmpl.parts.push_back("size " + std::to_string(w) + "x" + std::to_string(h));
                }

                for (std::size_t j = 1; j <= data->size(); ++j)
                {
                    sol::optional<sol::table> building = (*data)[j];
                    if (!building)
                    {
                        continue; // skip the leading width/height numbers
                    }
                    // Positional layout: [1]=id, [2]=blueprintHash, [3]=x, [4]=y.
                    const std::string id = (*building)[1].get_or(std::string{});
                    const int x = (*building)[3].get_or(0);
                    const int y = (*building)[4].get_or(0);
                    tmpl.parts.push_back(id + " @" + std::to_string(x) + "," + std::to_string(y));
                }

                templates.push_back(std::move(tmpl));
            }
            return templates;
        }
    }

    Prefs load_prefs(const std::filesystem::path& path)
    {
        if (!std::filesystem::exists(path))
        {
            throw std::runtime_error{"prefs file not found: " + path.string()};
        }

        sol::state lua;
        lua.open_libraries(sol::lib::base, sol::lib::table, sol::lib::string, sol::lib::math);

        const auto result = lua.safe_script_file(path.string(), sol::script_pass_on_error);
        if (!result.valid())
        {
            const sol::error err = result;
            throw std::runtime_error{"failed to load " + path.string() + ": " + err.what()};
        }

        const sol::table profile = active_profile(lua, path);

        Prefs prefs;
        prefs.keybinds = read_keybinds(profile);
        prefs.grid_templates = read_grid_templates(profile);
        prefs.factory_templates = read_factory_templates(profile);
        prefs.key_actions = read_key_actions(profile);
        prefs.colors = read_colors(profile);
        prefs.options = read_options(profile);
        prefs.active_mods = read_active_mods(lua);
        return prefs;
    }
}
