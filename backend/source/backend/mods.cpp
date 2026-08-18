#include "mods.hpp"

#include <sol/sol.hpp>

#include <exception>
#include <string>

namespace spe
{
    namespace
    {
        // mod_info.lua is a plain Lua script of global assignments (name, uid,
        // version, author, ...). Run it in a sandbox and read the globals back.
        bool read_mod_info(const std::filesystem::path& file, dto::ModInfo& out)
        {
            sol::state lua;
            lua.open_libraries(sol::lib::base, sol::lib::table, sol::lib::string, sol::lib::math);

            sol::environment env{lua, sol::create, lua.globals()};
            const auto result = lua.safe_script_file(file.string(), env, sol::script_pass_on_error);
            if (!result.valid())
                return false;

            out.uid = env["uid"].get_or(std::string{});
            if (out.uid.empty())
                return false;

            out.name = env["name"].get_or(std::string{});
            out.author = env["author"].get_or(std::string{});
            out.description = env["description"].get_or(std::string{});
            out.version = env["version"].get_or(0);
            out.uiOnly = env["ui_only"].get_or(false);
            out.installed = true;
            if (out.name.empty())
                out.name = out.uid;
            return true;
        }
    }

    std::map<std::string, dto::ModInfo> scan_installed_mods(const std::filesystem::path& mods_dir)
    {
        std::map<std::string, dto::ModInfo> mods;

        std::error_code ec;
        if (!std::filesystem::is_directory(mods_dir, ec))
            return mods;

        for (const auto& entry : std::filesystem::directory_iterator{mods_dir, ec})
        {
            if (!entry.is_directory())
                continue;

            const auto info_file = entry.path() / "mod_info.lua";
            if (!std::filesystem::exists(info_file))
                continue;

            dto::ModInfo info;
            try
            {
                if (read_mod_info(info_file, info))
                    mods.emplace(info.uid, std::move(info));
            }
            catch (std::exception const&)
            {
                // A single broken mod_info.lua must not sink the whole catalogue.
            }
        }
        return mods;
    }
}
