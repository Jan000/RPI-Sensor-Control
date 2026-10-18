#include "api/server.hpp"

#include <drogon/WebSocketController.h>
#include <drogon/drogon.h>
#include <spdlog/spdlog.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>

#include "api/json.hpp"

namespace destillator::api {
namespace {

using drogon::HttpRequestPtr;
using drogon::HttpResponsePtr;
using drogon::HttpStatusCode;
using Callback = std::function<void(const HttpResponsePtr&)>;
using nlohmann::json;

constexpr std::string_view kApiPrefix = "/api/";
constexpr std::string_view kHealthPath = "/api/v1/health";
constexpr std::string_view kSetupUrl = "http://10.42.0.1/#/setup";

/// Ohne Token erreichbar, wenn die Anfrage aus dem Einrichtungs-Hotspot kommt.
bool isSetupEndpoint(const HttpRequestPtr& req) {
    const auto& path = req->path();
    const auto method = req->method();
    return (method == drogon::Get &&
            (path == kHealthPath || path == "/api/v1/status" || path == "/api/v1/network/wifi")) ||
           (method == drogon::Post && path == "/api/v1/network/wifi/connect");
}

/// Host-Header ohne Port.
std::string_view hostOf(const HttpRequestPtr& req) {
    std::string_view host = req->getHeader("host");
    return host.substr(0, host.find(':'));
}

HttpResponsePtr jsonResponse(const json& body, HttpStatusCode code = drogon::k200OK) {
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(code);
    resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
    resp->setBody(body.dump(-1, ' ', false, json::error_handler_t::replace));
    resp->addHeader("Cache-Control", "no-store");
    return resp;
}

HttpResponsePtr errorResponse(HttpStatusCode code, std::string_view message) {
    return jsonResponse({{"error", message}}, code);
}

HttpResponsePtr notFound(std::string_view what) {
    return errorResponse(drogon::k404NotFound, std::string{what} + " nicht gefunden");
}

/// Request-Body als JSON-Objekt; wirft RuleError (→ 400) bei ungültigem JSON.
json body(const HttpRequestPtr& req) {
    try {
        auto j = json::parse(req->body());
        if (!j.is_object()) {
            throw RuleError("JSON-Objekt erwartet");
        }
        return j;
    } catch (const json::parse_error&) {
        throw RuleError("Ungültiges JSON");
    }
}

template <typename T>
T bodyField(const json& j, const char* key) {
    if (!j.contains(key)) {
        throw RuleError(std::string{"Feld '"} + key + "' fehlt");
    }
    try {
        return j.at(key).get<T>();
    } catch (const json::exception&) {
        throw RuleError(std::string{"Feld '"} + key + "' hat falschen Datentyp");
    }
}

std::string bearerToken(const HttpRequestPtr& req) {
    const auto& header = req->getHeader("authorization");
    constexpr std::string_view kPrefix = "Bearer ";
    if (header.starts_with(kPrefix)) {
        return header.substr(kPrefix.size());
    }
    // WebSocket-Clients (Browser) können keine Header setzen → Query-Parameter.
    return req->getParameter("token");
}

std::string validName(const json& j) {
    auto name = bodyField<std::string>(j, "name");
    if (name.empty() || name.size() > 60) {
        throw RuleError("'name' muss 1-60 Zeichen lang sein");
    }
    return name;
}

/// Führt ``fn`` auf dem Core-Executor aus und beantwortet die Anfrage mit dem Ergebnis.
template <typename Fn>
void onExecutor(Executor& ex, Callback&& cb, Fn fn) {
    ex.post([cb = std::move(cb), fn = std::move(fn)] {
        try {
            cb(fn());
        } catch (const RuleError& e) {
            cb(errorResponse(drogon::k400BadRequest, e.what()));
        } catch (const std::exception& e) {
            spdlog::error("API-Fehler: {}", e.what());
            cb(errorResponse(drogon::k500InternalServerError, "Interner Fehler"));
        }
    });
}

json snapshot(app::Runtime& rt) {
    json channels = json::array();
    for (const auto& c : rt.sensors().channels()) {
        channels.push_back(toJson(c));
    }
    json relays = json::array();
    for (const auto& r : rt.relays().relays()) {
        relays.push_back(toJson(r));
    }
    json rules = json::array();
    for (const auto& r : rt.rules().rules()) {
        rules.push_back(toJson(r));
    }
    json alarms = json::array();
    for (const auto& a : rt.alarms().active()) {
        alarms.push_back(toJson(a));
    }
    return {{"channels", channels}, {"relays", relays}, {"rules", rules}, {"alarms", alarms}};
}

std::optional<double> cpuTemperature() {
    std::ifstream in{"/sys/class/thermal/thermal_zone0/temp"};
    double milli = 0;
    if (in >> milli) {
        return milli / 1000.0;
    }
    return std::nullopt;
}

std::string hostname() {
    std::array<char, 256> buf{};
    if (::gethostname(buf.data(), buf.size() - 1) == 0) {
        return buf.data();
    }
    return "unknown";
}

/// Live-Ereignisse per WebSocket. Beim Verbinden kommt zuerst ein vollständiger Snapshot.
class EventSocket final : public drogon::WebSocketController<EventSocket, false> {
public:
    explicit EventSocket(app::Runtime& rt) : rt_(rt) {}

    void handleNewMessage(const drogon::WebSocketConnectionPtr& /*conn*/, std::string&& /*msg*/,
                          const drogon::WebSocketMessageType& /*type*/) override {
        // Der Stream ist rein lesend; Befehle laufen über die REST-API.
    }

    void handleNewConnection(const HttpRequestPtr& /*req*/,
                             const drogon::WebSocketConnectionPtr& conn) override {
        auto subscription = std::make_shared<std::atomic<EventBus::SubscriptionId>>(0);
        conn->setContext(subscription);
        conn->setPingMessage("", std::chrono::seconds{30});
        rt_.core().post([this, conn, subscription] {
            if (!conn->connected()) {
                return;
            }
            conn->send(json{{"type", "snapshot"}, {"data", snapshot(rt_)}}.dump());
            *subscription = rt_.bus().subscribe([weak = std::weak_ptr{conn}](const Event& e) {
                if (auto c = weak.lock(); c && c->connected()) {
                    c->send(toJson(e).dump());
                }
            });
        });
    }

    void handleConnectionClosed(const drogon::WebSocketConnectionPtr& conn) override {
        auto subscription = conn->getContext<std::atomic<EventBus::SubscriptionId>>();
        if (subscription) {
            // Wird nach der Anmeldung ausgeführt (gleicher Executor, FIFO).
            rt_.core().post([this, subscription] { rt_.bus().unsubscribe(*subscription); });
        }
    }

    WS_PATH_LIST_BEGIN
    WS_PATH_ADD("/api/v1/ws");
    WS_PATH_LIST_END

private:
    app::Runtime& rt_;
};

}  // namespace

Server::Server(app::Runtime& runtime) : rt_(runtime) {
}

template <typename Fn>
void Server::onNetwork(Callback&& cb, Fn fn) {
    rt_.net().post([cb = std::move(cb), fn = std::move(fn)] {
        try {
            cb(fn());
        } catch (const sys::NoWifiAdapter& e) {
            cb(errorResponse(drogon::k503ServiceUnavailable, e.what()));
        } catch (const sys::NetworkError& e) {
            cb(errorResponse(drogon::k422UnprocessableEntity, e.what()));
        } catch (const std::exception& e) {
            spdlog::error("Netzwerk-API-Fehler: {}", e.what());
            cb(errorResponse(drogon::k500InternalServerError, "Interner Fehler"));
        }
    });
}

void Server::registerAccessControl() {
    const bool authEnabled = rt_.config().auth.enabled;
    if (!authEnabled) {
        spdlog::warn("API-Authentifizierung ist deaktiviert (auth.enabled = false)");
    }
    const auto setupPort = static_cast<std::uint16_t>(rt_.config().network.setupPort);
    drogon::app().registerPreRoutingAdvice([this, authEnabled, setupPort](
                                               const HttpRequestPtr& req,
                                               drogon::AdviceCallback&& stop,
                                               drogon::AdviceChainCallback&& pass) {
        const auto& path = req->path();
        bool setupAllowed = false;
        if (req->localAddr().toPort() == setupPort) {
            // Einrichtungs-Port: nur aus dem Hotspot (nicht über Kabel/LAN/Tailscale).
            if (req->localAddr().toIp() != sys::kAccessPointAddress) {
                stop(errorResponse(drogon::k403Forbidden, "Nur im Einrichtungs-WLAN erreichbar"));
                return;
            }
            rt_.wifi().noteActivity(std::chrono::steady_clock::now());
            // Captive Portal: Alle Namen zeigen per DNS auf den Pi -> zur Einrichtungsseite.
            if (hostOf(req) != sys::kAccessPointAddress) {
                auto resp = drogon::HttpResponse::newRedirectionResponse(std::string{kSetupUrl});
                resp->addHeader("Cache-Control", "no-store");
                stop(resp);
                return;
            }
            setupAllowed = !path.starts_with(kApiPrefix) || isSetupEndpoint(req);
        }
        if (setupAllowed || !authEnabled || !path.starts_with(kApiPrefix) || path == kHealthPath ||
            req->method() == drogon::Options) {
            pass();
            return;
        }
        if (!rt_.tokens().verifyToken(bearerToken(req))) {
            auto resp = errorResponse(drogon::k401Unauthorized, "Zugangs-Token fehlt/ungültig");
            resp->addHeader("WWW-Authenticate", "Bearer");
            stop(resp);
            return;
        }
        pass();
    });
}

void Server::registerRoutes() {
    auto& app = drogon::app();
    using drogon::Delete;
    using drogon::Get;
    using drogon::Patch;
    using drogon::Post;
    using drogon::Put;
    auto& core = rt_.core();
    const auto started = std::chrono::steady_clock::now();

    // --- System --------------------------------------------------------------------
    app.registerHandler(std::string{kHealthPath},
                        [](const HttpRequestPtr&, Callback&& cb) {
                            cb(jsonResponse({{"status", "ok"}, {"version", DESTILLATOR_VERSION}}));
                        },
                        {Get});

    app.registerHandler(
        "/api/v1/system",
        [this, started](const HttpRequestPtr&, Callback&& cb) {
            const auto cpu = cpuTemperature();
            cb(jsonResponse({
                {"version", DESTILLATOR_VERSION},
                {"hostname", hostname()},
                {"uptime_s", std::chrono::duration_cast<std::chrono::seconds>(
                                 std::chrono::steady_clock::now() - started)
                                 .count()},
                {"hal_backend",
                 rt_.config().hal.backend == HalConfig::Backend::Mock ? "mock" : "hardware"},
                {"cpu_temperature", cpu ? json(*cpu) : json(nullptr)},
                {"notifications", rt_.config().notify.ntfy.enabled ? "ntfy" : "none"},
            }));
        },
        {Get});

    app.registerHandler("/api/v1/state",
                        [this, &core](const HttpRequestPtr&, Callback&& cb) {
                            onExecutor(core, std::move(cb),
                                       [this] { return jsonResponse(snapshot(rt_)); });
                        },
                        {Get});

    // --- Kanäle --------------------------------------------------------------------
    app.registerHandler("/api/v1/channels",
                        [this, &core](const HttpRequestPtr&, Callback&& cb) {
                            onExecutor(core, std::move(cb), [this] {
                                json out = json::array();
                                for (const auto& c : rt_.sensors().channels()) {
                                    out.push_back(toJson(c));
                                }
                                return jsonResponse(out);
                            });
                        },
                        {Get});

    app.registerHandler(
        "/api/v1/channels/{id}",
        [this, &core](const HttpRequestPtr& req, Callback&& cb, const std::string& id) {
            onExecutor(core, std::move(cb), [this, req, id] {
                const auto name = validName(body(req));
                if (!rt_.sensors().rename(id, name)) {
                    return notFound("Kanal");
                }
                return jsonResponse(toJson(*rt_.sensors().channel(id)));
            });
        },
        {Patch});

    app.registerHandler(
        "/api/v1/channels/{id}/history",
        [this](const HttpRequestPtr& req, Callback&& cb, const std::string& id) {
            const auto now = std::chrono::system_clock::now();
            const auto param = [&req](const char* key, std::int64_t fallback) {
                const auto& v = req->getParameter(key);
                try {
                    return v.empty() ? fallback : std::stoll(v);
                } catch (const std::exception&) {
                    throw RuleError(std::string{"Parameter '"} + key + "' ungültig");
                }
            };
            try {
                const auto to = param("to", toUnixMillis(now));
                const auto from = param("from", to - 3'600'000);
                const auto points =
                    static_cast<int>(std::clamp<std::int64_t>(param("points", 500), 10, 2000));
                onExecutor(rt_.io(), std::move(cb), [this, id, from, to, points] {
                    json out = json::array();
                    for (const auto& p : rt_.history().query(id, fromUnixMillis(from),
                                                             fromUnixMillis(to), points)) {
                        out.push_back(toJson(p));
                    }
                    return jsonResponse({{"channel_id", id},
                                         {"columns", {"ts", "avg", "min", "max"}},
                                         {"points", out}});
                });
            } catch (const RuleError& e) {
                cb(errorResponse(drogon::k400BadRequest, e.what()));
            }
        },
        {Get});

    // --- Relais --------------------------------------------------------------------
    app.registerHandler("/api/v1/relays",
                        [this, &core](const HttpRequestPtr&, Callback&& cb) {
                            onExecutor(core, std::move(cb), [this] {
                                json out = json::array();
                                for (const auto& r : rt_.relays().relays()) {
                                    out.push_back(toJson(r));
                                }
                                return jsonResponse(out);
                            });
                        },
                        {Get});

    app.registerHandler(
        "/api/v1/relays/{id}",
        [this, &core](const HttpRequestPtr& req, Callback&& cb, const std::string& id) {
            onExecutor(core, std::move(cb), [this, req, id] {
                const auto name = validName(body(req));
                if (!rt_.relays().rename(id, name)) {
                    return notFound("Relais");
                }
                return jsonResponse(toJson(*rt_.relays().relay(id)));
            });
        },
        {Patch});

    app.registerHandler(
        "/api/v1/relays/{id}/state",
        [this, &core](const HttpRequestPtr& req, Callback&& cb, const std::string& id) {
            onExecutor(core, std::move(cb), [this, req, id] {
                const auto on = bodyField<bool>(body(req), "on");
                switch (rt_.relays().set(id, on, SwitchSource::User)) {
                    case RelayService::Result::UnknownRelay:
                        return notFound("Relais");
                    case RelayService::Result::HardwareError:
                        return errorResponse(drogon::k503ServiceUnavailable, "Hardwarefehler");
                    case RelayService::Result::Ok:
                    case RelayService::Result::Ignored:
                        break;
                }
                return jsonResponse(toJson(*rt_.relays().relay(id)));
            });
        },
        {Put});

    app.registerHandler(
        "/api/v1/relays/{id}/mode",
        [this, &core](const HttpRequestPtr& req, Callback&& cb, const std::string& id) {
            onExecutor(core, std::move(cb), [this, req, id] {
                const auto mode = relayModeFromString(bodyField<std::string>(body(req), "mode"));
                if (!mode) {
                    throw RuleError("'mode' muss 'auto' oder 'manual' sein");
                }
                if (rt_.relays().setMode(id, *mode) == RelayService::Result::UnknownRelay) {
                    return notFound("Relais");
                }
                return jsonResponse(toJson(*rt_.relays().relay(id)));
            });
        },
        {Put});

    // --- Regeln --------------------------------------------------------------------
    app.registerHandler("/api/v1/rules",
                        [this, &core](const HttpRequestPtr& req, Callback&& cb) {
                            onExecutor(core, std::move(cb), [this, req] {
                                if (req->method() == drogon::Post) {
                                    auto rule = body(req).get<Rule>();
                                    rule.id.clear();  // IDs vergibt der Server
                                    return jsonResponse(toJson(rt_.rules().upsert(std::move(rule))),
                                                        drogon::k201Created);
                                }
                                json out = json::array();
                                for (const auto& r : rt_.rules().rules()) {
                                    out.push_back(toJson(r));
                                }
                                return jsonResponse(out);
                            });
                        },
                        {Get, Post});

    app.registerHandler(
        "/api/v1/rules/{id}",
        [this, &core](const HttpRequestPtr& req, Callback&& cb, const std::string& id) {
            onExecutor(core, std::move(cb), [this, req, id] {
                auto& rules = rt_.rules();
                if (!rules.rule(id)) {
                    return notFound("Regel");
                }
                switch (req->method()) {
                    case drogon::Put: {
                        auto rule = body(req).get<Rule>();
                        rule.id = id;
                        return jsonResponse(toJson(rules.upsert(std::move(rule))));
                    }
                    case drogon::Delete:
                        rules.remove(id);
                        return jsonResponse({{"deleted", id}});
                    default:
                        return jsonResponse(toJson(*rules.rule(id)));
                }
            });
        },
        {Get, Put, Delete});

    // --- Alarme --------------------------------------------------------------------
    app.registerHandler("/api/v1/alarms",
                        [this, &core](const HttpRequestPtr& req, Callback&& cb) {
                            const bool activeOnly = req->getParameter("active") == "1";
                            onExecutor(core, std::move(cb), [this, activeOnly] {
                                json out = json::array();
                                const auto alarms = activeOnly ? rt_.alarms().active()
                                                               : rt_.alarmLog().recentAlarms(100);
                                for (const auto& a : alarms) {
                                    out.push_back(toJson(a));
                                }
                                return jsonResponse(out);
                            });
                        },
                        {Get});

    app.registerHandler("/api/v1/alarms/{id}/ack",
                        [this, &core](const HttpRequestPtr&, Callback&& cb, const std::string& id) {
                            onExecutor(core, std::move(cb), [this, id] {
                                std::int64_t alarmId = 0;
                                try {
                                    alarmId = std::stoll(id);
                                } catch (const std::exception&) {
                                    return notFound("Alarm");
                                }
                                if (!rt_.alarms().acknowledge(alarmId)) {
                                    return notFound("Aktiver Alarm");
                                }
                                return jsonResponse({{"acknowledged", alarmId}});
                            });
                        },
                        {Post});

    app.registerHandler(
        "/api/v1/notifications/test",
        [this](const HttpRequestPtr&, Callback&& cb) {
            rt_.notifier().notify({.title = "Destillator",
                                   .message = "Testbenachrichtigung – Push funktioniert.",
                                   .severity = Severity::Info});
            cb(jsonResponse({{"queued", true}}, drogon::k202Accepted));
        },
        {Post});

    // --- Status, Netzwerk -----------------------------------------------------------
    // Uhrzeit-Quelle und Netzwerkstatus für die Kopfzeile (aus dem Zwischenspeicher, sofort).
    app.registerHandler("/api/v1/status",
                        [this](const HttpRequestPtr&, Callback&& cb) {
                            const auto& wifi = rt_.wifi();
                            json last = nullptr;
                            if (const auto r = wifi.lastConnect()) {
                                last = {{"ssid", r->ssid},
                                        {"ok", r->ok},
                                        {"message", r->message},
                                        {"at", toUnixMillis(r->at)}};
                            }
                            cb(jsonResponse({{"time", toJson(sys::readTimeStatus())},
                                             {"network", toJson(wifi.status())},
                                             {"ap",
                                              {{"enabled", wifi.config().apEnabled},
                                               {"active", wifi.status().apActive},
                                               {"ssid", wifi.config().ap.ssid}}},
                                             {"last_connect", last}}));
                        },
                        {Get});

    app.registerHandler("/api/v1/network/wifi",
                        [this](const HttpRequestPtr& req, Callback&& cb) {
                            const bool rescan = req->getParameter("rescan") == "1";
                            onNetwork(std::move(cb), [this, rescan] {
                                json out = json::array();
                                for (const auto& n : rt_.wifi().networks(rescan)) {
                                    out.push_back(toJson(n));
                                }
                                return jsonResponse(out);
                            });
                        },
                        {Get});

    app.registerHandler(
        "/api/v1/network/wifi/connect",
        [this](const HttpRequestPtr& req, Callback&& cb) {
            try {
                const auto j = body(req);
                auto ssid = bodyField<std::string>(j, "ssid");
                auto password =
                    j.contains("password") ? bodyField<std::string>(j, "password") : std::string{};
                if (ssid.empty() || ssid.size() > 32) {
                    throw RuleError("'ssid' muss 1-32 Zeichen lang sein");
                }
                if (rt_.wifi().status().apActive) {
                    // Der Hotspot wird für den Versuch abgeschaltet – das
                    // Handy verliert die Verbindung. Daher sofort antworten.
                    rt_.net().post([this, ssid, password] {
                        try {
                            rt_.wifi().connect(ssid, password, rt_.net().now());
                        } catch (const sys::NetworkError& e) {
                            spdlog::warn("WLAN-Einrichtung: {}", e.what());
                        }
                    });
                    cb(jsonResponse({{"pending", true}, {"ssid", ssid}}, drogon::k202Accepted));
                    return;
                }
                onNetwork(std::move(cb),
                          [this, ssid = std::move(ssid), password = std::move(password)] {
                              rt_.wifi().connect(ssid, password, rt_.net().now());
                              return jsonResponse(toJson(rt_.wifi().status()));
                          });
            } catch (const RuleError& e) {
                cb(errorResponse(drogon::k400BadRequest, e.what()));
            }
        },
        {Post});

    app.registerHandler("/api/v1/network/wifi/forget",
                        [this](const HttpRequestPtr& req, Callback&& cb) {
                            try {
                                auto ssid = bodyField<std::string>(body(req), "ssid");
                                onNetwork(std::move(cb), [this, ssid = std::move(ssid)] {
                                    rt_.wifi().forget(ssid);
                                    return jsonResponse(toJson(rt_.wifi().status()));
                                });
                            } catch (const RuleError& e) {
                                cb(errorResponse(drogon::k400BadRequest, e.what()));
                            }
                        },
                        {Post});

    // Hotspot-Zugangsdaten (für die Anzeige am Display) und manuelles Starten/Beenden.
    app.registerHandler("/api/v1/network/ap",
                        [this](const HttpRequestPtr& req, Callback&& cb) {
                            if (req->method() == drogon::Get) {
                                const auto& w = rt_.wifi();
                                cb(jsonResponse({{"enabled", w.config().apEnabled},
                                                 {"active", w.status().apActive},
                                                 {"ssid", w.config().ap.ssid},
                                                 {"password", w.config().ap.password},
                                                 {"address", sys::kAccessPointAddress}}));
                                return;
                            }
                            try {
                                const auto active = bodyField<bool>(body(req), "active");
                                if (!rt_.wifi().config().apEnabled) {
                                    throw RuleError("Einrichtungs-Hotspot ist nicht konfiguriert");
                                }
                                onNetwork(std::move(cb), [this, active] {
                                    rt_.wifi().setAccessPoint(active, rt_.net().now());
                                    return jsonResponse(toJson(rt_.wifi().status()));
                                });
                            } catch (const RuleError& e) {
                                cb(errorResponse(drogon::k400BadRequest, e.what()));
                            }
                        },
                        {Get, Post});

    // --- Zugangs-Tokens ------------------------------------------------------------
    app.registerHandler("/api/v1/tokens",
                        [this](const HttpRequestPtr& req, Callback&& cb) {
                            try {
                                if (req->method() == drogon::Post) {
                                    auto [info, token] =
                                        rt_.tokens().createToken(validName(body(req)));
                                    auto j = toJson(info);
                                    j["token"] = token;  // nur bei der Erstellung sichtbar
                                    cb(jsonResponse(j, drogon::k201Created));
                                    return;
                                }
                                json out = json::array();
                                for (const auto& t : rt_.tokens().tokens()) {
                                    out.push_back(toJson(t));
                                }
                                cb(jsonResponse(out));
                            } catch (const RuleError& e) {
                                cb(errorResponse(drogon::k400BadRequest, e.what()));
                            }
                        },
                        {Get, Post});

    app.registerHandler(
        "/api/v1/tokens/{id}",
        [this](const HttpRequestPtr&, Callback&& cb, const std::string& id) {
            try {
                if (rt_.tokens().revokeToken(std::stoll(id))) {
                    cb(jsonResponse({{"deleted", std::stoll(id)}}));
                    return;
                }
            } catch (const std::exception&) {  // NOLINT(bugprone-empty-catch): → 404
            }
            cb(notFound("Token"));
        },
        {Delete});

    app.registerController(std::make_shared<EventSocket>(rt_));
}

void Server::run(const std::function<void()>& onReady) {
    const auto& cfg = rt_.config().server;
    auto& app = drogon::app();
    app.setLogLevel(trantor::Logger::kWarn)
        .addListener(cfg.host, static_cast<std::uint16_t>(cfg.port))
        .setThreadNum(static_cast<std::size_t>(std::max(1, cfg.threads)))
        .setDocumentRoot(cfg.webRoot.string())
        .setHomePage("index.html")
        .setClientMaxBodySize(64 * 1024)
        // Keine Datei-Uploads; Drogon legt das Verzeichnis trotzdem an → beschreibbares Ziel
        .setUploadPath((std::filesystem::temp_directory_path() / "destillator-uploads").string())
        .setIdleConnectionTimeout(120)
        .enableServerHeader(false)
        .setGzipStatic(true)
        .enableGzip(true)
        .registerBeginningAdvice([onReady, &cfg] {
            spdlog::info("HTTP-Server lauscht auf {}:{}", cfg.host, cfg.port);
            onReady();
        });
    // Index nicht cachen (neue UI-Versionen sofort sichtbar), Assets mit Hash im Namen schon.
    app.registerPostHandlingAdvice([](const HttpRequestPtr& req, const HttpResponsePtr& resp) {
        const auto& path = req->path();
        if (path == "/" || path.ends_with(".html")) {
            resp->addHeader("Cache-Control", "no-cache");
        } else if (path.starts_with("/assets/")) {
            resp->addHeader("Cache-Control", "public, max-age=31536000, immutable");
        }
    });
    if (rt_.wifi().config().apEnabled) {
        // Einrichtungsseite im Hotspot. Auf allen Adressen gebunden (10.42.0.1 existiert erst,
        // wenn der Hotspot läuft); Anfragen an andere Adressen weist die Zugriffskontrolle ab.
        const auto port = static_cast<std::uint16_t>(rt_.config().network.setupPort);
        app.addListener("0.0.0.0", port);
        spdlog::info("Einrichtungsseite im Hotspot: http://{}:{}", sys::kAccessPointAddress, port);
    }
    registerAccessControl();
    registerRoutes();
    app.run();
}

}  // namespace destillator::api
