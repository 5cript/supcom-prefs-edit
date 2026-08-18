#include <frontend/main_page.hpp>

#include <nui/core.hpp>
#include <nui/window.hpp>
#include <nui/frontend/dom/dom.hpp>
#include <nui/frontend/rpc_client.hpp>

#include <chrono>
#include <memory>

static std::unique_ptr<MainPage> mainPage{};
static std::unique_ptr<Nui::Dom::Dom> dom{};

extern "C" void frontendMain()
{
    mainPage = std::make_unique<MainPage>();
    dom = std::make_unique<Nui::Dom::Dom>();
    dom->setBody(mainPage->render());

    // Wait until the backend RPC hub is ready (this also triggers the backend's
    // onRpcAliveMessage, which registers the RPC functions), then load the diff.
    Nui::RpcClient::awaitRpcAvailable(
        [](bool timeout) {
            if (!timeout && mainPage)
            {
                mainPage->loadPaths();
                mainPage->reload();
            }
        },
        std::chrono::seconds(10));
}

EMSCRIPTEN_BINDINGS(supcom_prefs_edit_frontend)
{
    emscripten::function("main", &frontendMain);
}
#include <nui/frontend/bindings.hpp>
