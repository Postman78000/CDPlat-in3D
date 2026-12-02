#pragma once

// Réseau remplacé pour les tests des pochettes : des réponses enregistrées, par morceau d'adresse.
// Aucun appel réel (§12)

#include "usb/cover/http.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace usbtest {

std::string urlDecode(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size()) {
            out.push_back(static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16)));
            i += 2;
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

// Réseau remplacé : réponses par morceau d'adresse (décodée), dans l'ordre pour chaque route
class FakeHttp : public cdpusb::IHttpClient {
public:
    struct Call {
        std::string url;
        std::string userAgent;
        std::string accept;
        std::chrono::steady_clock::time_point at;
    };
    struct Route {
        std::string contains;
        std::vector<cdpusb::HttpResponse> replies;
        size_t next{0};
        int hits{0};
    };

    void on(const std::string& contains, std::vector<cdpusb::HttpResponse> replies) {
        std::lock_guard<std::mutex> lock(mutex_);
        // Les routes ajoutées en dernier priment : un test précise le comportement par défaut
        routes_.insert(routes_.begin(), {contains, std::move(replies), 0, 0});
    }
    void ok(const std::string& contains, const std::string& body) { on(contains, {{200, body}}); }

    cdpusb::HttpResponse get(const cdpusb::HttpRequest& request, const std::atomic<bool>*) override {
        std::function<void()> hook;
        cdpusb::HttpResponse reply;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const std::string url = urlDecode(request.url);
            calls_.push_back({url, request.userAgent, request.accept, std::chrono::steady_clock::now()});
            bool matched = false;
            for (Route& route : routes_) {
                // « $texte » : l'adresse se termine par ce texte
                const bool suffix = !route.contains.empty() && route.contains[0] == '$';
                const std::string wanted = suffix ? route.contains.substr(1) : route.contains;
                const bool matches = suffix ? url.size() >= wanted.size() &&
                                                  url.compare(url.size() - wanted.size(), wanted.size(), wanted) == 0
                                            : url.find(wanted) != std::string::npos;
                if (!matches) {
                    continue;
                }
                reply = route.replies[std::min(route.next, route.replies.size() - 1)];
                ++route.next;
                ++route.hits;
                matched = true;
                break;
            }
            if (!matched) {
                // Une recherche sans résultat ; une image absente
                reply = url.find("/ws/2/") != std::string::npos ? cdpusb::HttpResponse{200, "{\"count\":0}"}
                                                              : cdpusb::HttpResponse{404, ""};
            }
            hook = first_ && calls_.size() == 1 ? hold_ : std::function<void()>();
        }
        if (hook) {
            hook();
        }
        return reply;
    }

    // Retient la première requête jusqu'à ce que le test la libère
    void holdFirst(std::function<void()> hold) {
        std::lock_guard<std::mutex> lock(mutex_);
        hold_ = std::move(hold);
        first_ = true;
    }

    std::vector<Call> calls() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return calls_;
    }
    size_t count() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return calls_.size();
    }
    // Nombre d'appels dont l'adresse contient ce texte
    size_t countContaining(const std::string& text) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return static_cast<size_t>(std::count_if(calls_.begin(), calls_.end(), [&](const Call& c) {
            return c.url.find(text) != std::string::npos;
        }));
    }

private:
    mutable std::mutex mutex_;
    std::vector<Route> routes_;
    std::vector<Call> calls_;
    std::function<void()> hold_;
    bool first_{false};
};

} // namespace usbtest
