#include "rpc_api.hpp"

#include <nui/frontend/rpc_client.hpp>
#include <nui/frontend/val.hpp>

#include <nlohmann/json.hpp>

#include <exception>
#include <string>
#include <utility>
#include <vector>

namespace spe::rpc
{
    void loadDiff(std::function<void(dto::DiffResult)> onResult)
    {
        Nui::RpcClient::callWithBackChannel(
            "Prefs::loadDiff",
            [onResult = std::move(onResult)](Nui::val response) {
                dto::DiffResult result;
                try
                {
                    // The backend ships the DiffResult as a JSON string.
                    const auto payload = response.as<std::string>();
                    result = nlohmann::json::parse(payload).get<dto::DiffResult>();
                }
                catch (std::exception const& e)
                {
                    result.ok = false;
                    result.error = std::string{"frontend parse error: "} + e.what();
                }
                onResult(std::move(result));
            });
    }

    void commit(std::vector<dto::Operation> const& ops, std::function<void(dto::CommitResult)> onResult)
    {
        const std::string payload = nlohmann::json(ops).dump();
        Nui::RpcClient::callWithBackChannel(
            "Prefs::commit",
            [onResult = std::move(onResult)](Nui::val response) {
                dto::CommitResult result;
                try
                {
                    result = nlohmann::json::parse(response.as<std::string>()).get<dto::CommitResult>();
                }
                catch (std::exception const& e)
                {
                    result.ok = false;
                    result.error = std::string{"frontend parse error: "} + e.what();
                }
                onResult(std::move(result));
            },
            payload);
    }

    void loadTemplates(int side, std::function<void(dto::TemplateSet)> onResult)
    {
        Nui::RpcClient::callWithBackChannel(
            "Templates::load",
            [onResult = std::move(onResult)](Nui::val response) {
                dto::TemplateSet set;
                try
                {
                    set = nlohmann::json::parse(response.as<std::string>()).get<dto::TemplateSet>();
                }
                catch (std::exception const& e)
                {
                    set.ok = false;
                    set.error = std::string{"frontend parse error: "} + e.what();
                }
                onResult(std::move(set));
            },
            side);
    }

    void loadMods(int side, std::function<void(dto::ModSet)> onResult)
    {
        Nui::RpcClient::callWithBackChannel(
            "Mods::load",
            [onResult = std::move(onResult)](Nui::val response) {
                dto::ModSet set;
                try
                {
                    set = nlohmann::json::parse(response.as<std::string>()).get<dto::ModSet>();
                }
                catch (std::exception const& e)
                {
                    set.ok = false;
                    set.error = std::string{"frontend parse error: "} + e.what();
                }
                onResult(std::move(set));
            },
            side);
    }

    void applyMods(dto::ModApplyRequest const& request, std::function<void(dto::CommitResult)> onResult)
    {
        const std::string payload = nlohmann::json(request).dump();
        Nui::RpcClient::callWithBackChannel(
            "Mods::apply",
            [onResult = std::move(onResult)](Nui::val response) {
                dto::CommitResult result;
                try
                {
                    result = nlohmann::json::parse(response.as<std::string>()).get<dto::CommitResult>();
                }
                catch (std::exception const& e)
                {
                    result.ok = false;
                    result.error = std::string{"frontend parse error: "} + e.what();
                }
                onResult(std::move(result));
            },
            payload);
    }

    void loadConfig(std::function<void(dto::PathConfig)> onResult)
    {
        Nui::RpcClient::callWithBackChannel(
            "Config::load",
            [onResult = std::move(onResult)](Nui::val response) {
                dto::PathConfig config;
                try
                {
                    config = nlohmann::json::parse(response.as<std::string>()).get<dto::PathConfig>();
                }
                catch (std::exception const& e)
                {
                    config.ok = false;
                    config.error = std::string{"frontend parse error: "} + e.what();
                }
                onResult(std::move(config));
            });
    }

    void saveConfig(dto::PathConfig const& config, std::function<void(dto::PathConfig)> onResult)
    {
        const std::string payload = nlohmann::json(config).dump();
        Nui::RpcClient::callWithBackChannel(
            "Config::save",
            [onResult = std::move(onResult)](Nui::val response) {
                dto::PathConfig stored;
                try
                {
                    stored = nlohmann::json::parse(response.as<std::string>()).get<dto::PathConfig>();
                }
                catch (std::exception const& e)
                {
                    stored.ok = false;
                    stored.error = std::string{"frontend parse error: "} + e.what();
                }
                onResult(std::move(stored));
            },
            payload);
    }

    void reorderTemplates(dto::ReorderRequest const& request, std::function<void(dto::CommitResult)> onResult)
    {
        const std::string payload = nlohmann::json(request).dump();
        Nui::RpcClient::callWithBackChannel(
            "Templates::reorder",
            [onResult = std::move(onResult)](Nui::val response) {
                dto::CommitResult result;
                try
                {
                    result = nlohmann::json::parse(response.as<std::string>()).get<dto::CommitResult>();
                }
                catch (std::exception const& e)
                {
                    result.ok = false;
                    result.error = std::string{"frontend parse error: "} + e.what();
                }
                onResult(std::move(result));
            },
            payload);
    }
}
