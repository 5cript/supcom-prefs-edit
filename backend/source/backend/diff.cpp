#include "diff.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace spe
{
    namespace
    {
        std::string render_parts(const std::vector<std::string>& parts)
        {
            std::string s = "[";
            for (std::size_t i = 0; i < parts.size(); ++i)
            {
                if (i != 0)
                {
                    s += ", ";
                }
                s += parts[i];
            }
            s += "]";
            return s;
        }

        std::string render_template(const BuildTemplate& t)
        {
            return "icon=" + t.icon + " " + render_parts(t.parts);
        }

        bool diff_keybinds(const Prefs& a, const Prefs& b, const std::string& la, const std::string& lb,
                           std::ostream& out)
        {
            bool any = false;
            out << "== Keybinds ==\n";

            for (const auto& [key, action] : a.keybinds)
            {
                const auto it = b.keybinds.find(key);
                if (it == b.keybinds.end())
                {
                    out << "  only in " << la << ": " << key << " = " << action << "\n";
                    any = true;
                }
                else if (it->second != action)
                {
                    out << "  changed: " << key << " : " << action << " (" << la << ")  ->  " << it->second << " ("
                        << lb << ")\n";
                    any = true;
                }
            }

            for (const auto& [key, action] : b.keybinds)
            {
                if (!a.keybinds.contains(key))
                {
                    out << "  only in " << lb << ": " << key << " = " << action << "\n";
                    any = true;
                }
            }

            if (!any)
            {
                out << "  (identical)\n";
            }
            return any;
        }

        // Generic template-section diff, keyed by template name.
        bool diff_template_section(const std::string& title, const std::vector<BuildTemplate>& a,
                                   const std::vector<BuildTemplate>& b, const std::string& la, const std::string& lb,
                                   std::ostream& out)
        {
            out << "== " << title << " ==\n";

            if (a.empty() && b.empty())
            {
                out << "  (not present in either file)\n";
                return false;
            }

            std::map<std::string, const BuildTemplate*> by_name_a;
            std::map<std::string, const BuildTemplate*> by_name_b;
            for (const auto& t : a)
            {
                by_name_a.emplace(t.name, &t);
            }
            for (const auto& t : b)
            {
                by_name_b.emplace(t.name, &t);
            }

            bool any = false;
            for (const auto& [name, ta] : by_name_a)
            {
                const auto it = by_name_b.find(name);
                if (it == by_name_b.end())
                {
                    out << "  only in " << la << ": " << name << "  " << render_template(*ta) << "\n";
                    any = true;
                }
                else if (ta->parts != it->second->parts || ta->icon != it->second->icon)
                {
                    out << "  changed: " << name << "\n";
                    out << "      " << la << ": " << render_template(*ta) << "\n";
                    out << "      " << lb << ": " << render_template(*it->second) << "\n";
                    any = true;
                }
            }

            for (const auto& [name, tb] : by_name_b)
            {
                if (!by_name_a.contains(name))
                {
                    out << "  only in " << lb << ": " << name << "  " << render_template(*tb) << "\n";
                    any = true;
                }
            }

            if (!any)
            {
                out << "  (identical)\n";
            }
            return any;
        }
    }

    bool diff_prefs(const Prefs& a, const Prefs& b, const std::string& label_a, const std::string& label_b,
                    std::ostream& out)
    {
        const bool kb = diff_keybinds(a, b, label_a, label_b, out);
        out << "\n";
        const bool grid =
            diff_template_section("Build templates", a.grid_templates, b.grid_templates, label_a, label_b, out);
        out << "\n";
        const bool factory = diff_template_section("Build templates (factory)", a.factory_templates,
                                                   b.factory_templates, label_a, label_b, out);
        return kb || grid || factory;
    }

    namespace
    {
        // Keybinds -> DiffEntry list (only differing keys).
        std::vector<dto::DiffEntry> keybind_entries(const Prefs& a, const Prefs& b)
        {
            std::vector<dto::DiffEntry> entries;
            for (const auto& [key, action] : a.keybinds)
            {
                const auto it = b.keybinds.find(key);
                if (it == b.keybinds.end())
                {
                    entries.push_back({dto::Section::Keybinds, dto::DiffKind::OnlyInA, key, action, "", ""});
                }
                else if (it->second != action)
                {
                    entries.push_back({dto::Section::Keybinds, dto::DiffKind::Changed, key, action, it->second, ""});
                }
            }
            for (const auto& [key, action] : b.keybinds)
            {
                if (!a.keybinds.contains(key))
                {
                    entries.push_back({dto::Section::Keybinds, dto::DiffKind::OnlyInB, key, "", action, ""});
                }
            }
            return entries;
        }

        // Templates (grid or factory) -> DiffEntry list (only differing names).
        std::vector<dto::DiffEntry> template_entries(dto::Section section, const std::vector<BuildTemplate>& a,
                                                     const std::vector<BuildTemplate>& b)
        {
            std::map<std::string, const BuildTemplate*> by_name_a;
            std::map<std::string, const BuildTemplate*> by_name_b;
            for (const auto& t : a)
            {
                by_name_a.emplace(t.name, &t);
            }
            for (const auto& t : b)
            {
                by_name_b.emplace(t.name, &t);
            }

            std::vector<dto::DiffEntry> entries;
            for (const auto& [name, ta] : by_name_a)
            {
                const auto it = by_name_b.find(name);
                if (it == by_name_b.end())
                {
                    entries.push_back({section, dto::DiffKind::OnlyInA, name, render_template(*ta), "", ""});
                }
                else if (ta->parts != it->second->parts || ta->icon != it->second->icon)
                {
                    entries.push_back(
                        {section, dto::DiffKind::Changed, name, render_template(*ta), render_template(*it->second), ""});
                }
            }
            for (const auto& [name, tb] : by_name_b)
            {
                if (!by_name_a.contains(name))
                {
                    entries.push_back({section, dto::DiffKind::OnlyInB, name, "", render_template(*tb), ""});
                }
            }
            return entries;
        }
    }

    namespace
    {
        // Diff of any flat string->string section (key actions, colors, options,
        // mods). `label_of` supplies the optional display caption for a key.
        std::vector<dto::DiffEntry> map_entries(dto::Section section, const std::map<std::string, std::string>& a,
                                                const std::map<std::string, std::string>& b,
                                                const std::function<std::string(const std::string&)>& label_of)
        {
            std::vector<dto::DiffEntry> entries;
            for (const auto& [key, va] : a)
            {
                const auto it = b.find(key);
                if (it == b.end())
                {
                    entries.push_back({section, dto::DiffKind::OnlyInA, key, va, "", label_of(key)});
                }
                else if (it->second != va)
                {
                    entries.push_back({section, dto::DiffKind::Changed, key, va, it->second, label_of(key)});
                }
            }
            for (const auto& [key, vb] : b)
            {
                if (!a.contains(key))
                {
                    entries.push_back({section, dto::DiffKind::OnlyInB, key, "", vb, label_of(key)});
                }
            }
            return entries;
        }

        std::string no_label(const std::string&)
        {
            return {};
        }
    }

    dto::DiffResult build_diff(const Prefs& a, const Prefs& b, const std::string& pathA, const std::string& pathB,
                               const std::map<std::string, std::string>& mod_names)
    {
        const auto mod_label = [&mod_names](const std::string& uid) -> std::string {
            const auto it = mod_names.find(uid);
            return it == mod_names.end() ? std::string{} : it->second;
        };

        dto::DiffResult result;
        result.pathA = pathA;
        result.pathB = pathB;
        result.ok = true;
        result.sections = {
            {dto::Section::Keybinds, keybind_entries(a, b)},
            {dto::Section::GridTemplates, template_entries(dto::Section::GridTemplates, a.grid_templates, b.grid_templates)},
            {dto::Section::FactoryTemplates,
             template_entries(dto::Section::FactoryTemplates, a.factory_templates, b.factory_templates)},
            {dto::Section::KeyActions, map_entries(dto::Section::KeyActions, a.key_actions, b.key_actions, no_label)},
            {dto::Section::Colors, map_entries(dto::Section::Colors, a.colors, b.colors, no_label)},
            {dto::Section::GameOptions, map_entries(dto::Section::GameOptions, a.options, b.options, no_label)},
            {dto::Section::Mods, map_entries(dto::Section::Mods, a.active_mods, b.active_mods, mod_label)},
        };
        return result;
    }
}
