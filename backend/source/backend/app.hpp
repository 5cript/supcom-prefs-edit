#pragma once

#include <nui/window.hpp>
#include <nui/backend/rpc_hub.hpp>

#include <mutex>

namespace spe
{
    // Owns the webview window and the RPC hub, registers the backend RPC API,
    // and runs the event loop.
    class App
    {
      public:
        App();

        void run();

      private:
        void onRpcAlive();
        void registerRpc();

        Nui::Window window_;
        Nui::RpcHub hub_;
        std::once_flag rpcInitialized_;
    };
}
