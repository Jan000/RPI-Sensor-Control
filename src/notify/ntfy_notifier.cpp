#include "notify/ntfy_notifier.hpp"

#include <curl/curl.h>
#include <spdlog/spdlog.h>

#include <memory>
#include <nlohmann/json.hpp>

namespace destillator::notify {
namespace {

constexpr std::size_t kMaxQueue = 100;
constexpr int kMaxAttempts = 5;

int priorityOf(Severity s) {
    switch (s) {
        case Severity::Info:
            return 3;
        case Severity::Warning:
            return 4;
        case Severity::Critical:
            return 5;
    }
    return 3;
}

std::string tagOf(Severity s) {
    switch (s) {
        case Severity::Info:
            return "white_check_mark";
        case Severity::Warning:
            return "warning";
        case Severity::Critical:
            return "rotating_light";
    }
    return "bell";
}

std::size_t discardBody(char* /*ptr*/, std::size_t size, std::size_t nmemb, void* /*userdata*/) {
    return size * nmemb;
}

struct CurlDeleter {
    void operator()(CURL* c) const { curl_easy_cleanup(c); }
};
struct SlistDeleter {
    void operator()(curl_slist* l) const { curl_slist_free_all(l); }
};

}  // namespace

NtfyNotifier::NtfyNotifier(NtfyConfig config) : config_(std::move(config)) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    thread_ = std::thread([this] { run(); });
}

NtfyNotifier::~NtfyNotifier() {
    {
        const std::lock_guard lock{mutex_};
        stopping_ = true;
    }
    cv_.notify_all();
    thread_.join();
    curl_global_cleanup();
}

void NtfyNotifier::notify(const Notification& notification) {
    {
        const std::lock_guard lock{mutex_};
        if (queue_.size() >= kMaxQueue) {
            spdlog::warn("ntfy-Warteschlange voll – älteste Benachrichtigung verworfen");
            queue_.pop_front();
        }
        queue_.push_back(notification);
    }
    cv_.notify_one();
}

std::string NtfyNotifier::payload(const Notification& n) const {
    return nlohmann::json{
        {"topic", config_.topic},      {"title", n.title},
        {"message", n.message},        {"priority", priorityOf(n.severity)},
        {"tags", {tagOf(n.severity)}},
    }
        .dump();
}

void NtfyNotifier::run() {
    std::unique_lock lock{mutex_};
    while (true) {
        cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
        if (queue_.empty()) {
            return;  // stopping_ und nichts mehr zu tun
        }
        auto n = std::move(queue_.front());
        queue_.pop_front();
        lock.unlock();

        bool ok = false;
        for (int attempt = 1; attempt <= kMaxAttempts && !ok; ++attempt) {
            ok = send(n);
            if (!ok && attempt < kMaxAttempts) {
                // Exponentielles Backoff (2, 4, 8, 16 s), beim Beenden sofort abbrechen.
                std::unique_lock waitLock{mutex_};
                if (cv_.wait_for(waitLock, std::chrono::seconds{1 << attempt},
                                 [this] { return stopping_; })) {
                    break;
                }
            }
        }
        if (!ok) {
            spdlog::error("ntfy: Benachrichtigung '{}' konnte nicht zugestellt werden", n.title);
        }
        lock.lock();
    }
}

bool NtfyNotifier::send(const Notification& notification) const {
    const std::unique_ptr<CURL, CurlDeleter> curl{curl_easy_init()};
    if (!curl) {
        return false;
    }
    const auto body = payload(notification);
    curl_slist* rawHeaders = curl_slist_append(nullptr, "Content-Type: application/json");
    if (!config_.token.empty()) {
        rawHeaders =
            curl_slist_append(rawHeaders, ("Authorization: Bearer " + config_.token).c_str());
    }
    const std::unique_ptr<curl_slist, SlistDeleter> headers{rawHeaders};

    // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg): libcurl-API ist variadisch
    curl_easy_setopt(curl.get(), CURLOPT_URL, config_.server.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, discardBody);
    const auto rc = curl_easy_perform(curl.get());
    long status = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
    // NOLINTEND(cppcoreguidelines-pro-type-vararg)

    if (rc != CURLE_OK) {
        spdlog::warn("ntfy: Verbindung fehlgeschlagen: {}", curl_easy_strerror(rc));
        return false;
    }
    if (status < 200 || status >= 300) {
        spdlog::warn("ntfy: Server antwortet mit HTTP {}", status);
        return status >= 400 && status < 500 && status != 429;  // Client-Fehler nicht wiederholen
    }
    spdlog::info("ntfy: '{}' gesendet", notification.title);
    return true;
}

void LogNotifier::notify(const Notification& n) {
    spdlog::info("Benachrichtigung (kein Push konfiguriert): {} – {}", n.title, n.message);
}

}  // namespace destillator::notify
