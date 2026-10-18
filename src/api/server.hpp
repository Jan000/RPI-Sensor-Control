#pragma once

#include <functional>

#include "app/runtime.hpp"

namespace destillator::api {

/// HTTP-/WebSocket-Server (Drogon): REST-API unter /api/v1, Live-Ereignisse unter
/// /api/v1/ws und die Web-UI als statische Dateien.
class Server {
public:
    explicit Server(app::Runtime& runtime);

    /// Blockiert bis SIGINT/SIGTERM. ``onReady`` läuft, sobald der Server lauscht.
    void run(const std::function<void()>& onReady);

private:
    void registerAuth();
    void registerRoutes();

    app::Runtime& rt_;
};

}  // namespace destillator::api
