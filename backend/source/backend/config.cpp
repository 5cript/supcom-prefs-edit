#include "config.hpp"

#include <glaze/glaze.hpp>

#include <cstdlib>
#include <stdexcept>

namespace spe
{
    namespace
    {
        // $HOME, or -- on Windows, where a native build has no HOME unless it was
        // started from a unix-y shell -- $USERPROFILE. Empty if neither is set.
        std::string home_dir()
        {
            if (const char* home = std::getenv("HOME"); home && *home)
            {
                return home;
            }
#ifdef _WIN32
            if (const char* profile = std::getenv("USERPROFILE"); profile && *profile)
            {
                return profile;
            }
#endif
            return {};
        }

        std::filesystem::path config_dir()
        {
#ifdef _WIN32
            // The Windows equivalent of XDG_CONFIG_HOME.
            if (const char* appdata = std::getenv("APPDATA"); appdata && *appdata)
            {
                return std::filesystem::path{appdata} / "supcom-prefs-edit";
            }
#endif
            if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
            {
                return std::filesystem::path{xdg} / "supcom-prefs-edit";
            }

            if (const auto home = home_dir(); !home.empty())
            {
                return std::filesystem::path{home} / ".config" / "supcom-prefs-edit";
            }

            throw std::runtime_error{"cannot resolve config directory: neither XDG_CONFIG_HOME nor HOME is set"};
        }
    }

    std::filesystem::path expand_tilde(const std::string& path)
    {
        if (path.empty() || path.front() != '~')
        {
            return std::filesystem::path{path};
        }

        const auto home = home_dir();
        if (home.empty())
        {
            throw std::runtime_error{"cannot expand '~' in path: HOME is not set"};
        }

        // "~" -> home, "~/rest" -> home/rest. Anything else (e.g. "~user") is
        // left untouched since we cannot resolve other users' homes here.
        if (path.size() == 1)
        {
            return std::filesystem::path{home};
        }
        if (path[1] == '/')
        {
            return std::filesystem::path{home} / path.substr(2);
        }
        return std::filesystem::path{path};
    }

    std::filesystem::path config_file_path()
    {
        return config_dir() / "config.json";
    }

    void save_config(const Config& config)
    {
        const auto path = config_file_path();
        std::filesystem::create_directories(path.parent_path());

        std::string buffer;
        if (const auto ec = glz::write_file_json<glz::opts{.prettify = true}>(config, path.string(), buffer))
        {
            throw std::runtime_error{"failed to write config to " + path.string()};
        }
    }

    Config load_config()
    {
        const auto path = config_file_path();

        if (!std::filesystem::exists(path))
        {
            Config defaults{};
            save_config(defaults);
            return defaults;
        }

        Config config{};
        std::string buffer;
        if (const auto ec = glz::read_file_json(config, path.string(), buffer))
        {
            throw std::runtime_error{"failed to parse config at " + path.string() + ": " +
                                     glz::format_error(ec, buffer)};
        }

        return config;
    }
}
