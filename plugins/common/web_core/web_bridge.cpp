#include "web_bridge.h"
#include "core/platform.h"
#include "core/platform_paths.h"

#ifdef _MSC_VER
  #pragma warning(push, 0)
#endif
#include "webview/webview.h"
#ifdef _MSC_VER
  #pragma warning(pop)
#endif

#include <cctype>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace cdpui {

struct WebBridge::State {
    std::mutex mutex;
    std::unique_ptr<webview::webview> view;
    bool closed{false};
    bool flushScheduled{false};
    std::string nextState, nextSpectrum, nextCover;
    bool fullscreen{false};
#if CDP_OS_WINDOWS
    WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
    LONG_PTR style{0};
#endif

    // Exécuté sur le thread graphique
    void flush() {
        std::string state, spectrum, cover;
        {
            std::lock_guard<std::mutex> lock(mutex);
            flushScheduled = false;
            if (closed) {
                return;
            }
            state.swap(nextState);
            spectrum.swap(nextSpectrum);
            cover.swap(nextCover);
        }
        if (!state.empty()) {
            view->eval("window.cdp && window.cdp.onState(" + state + ");");
        }
        if (!cover.empty()) {
            view->eval("window.cdp && window.cdp.onCover(" + cover + ");");
        }
        if (!spectrum.empty()) {
            view->eval("window.cdp && window.cdp.onSpectrum(" + spectrum + ");");
        }
    }
};

WebBridge::WebBridge() : state_(std::make_shared<State>()) {
}

WebBridge::~WebBridge() {
    destroy();
}

bool WebBridge::create(bool debug, const std::string& title, int width, int height,
                       std::string& error) {
    try {
        auto view = std::make_unique<webview::webview>(debug, nullptr);
        if (!view->window().ok() || !view->set_title(title).ok()) {
            error = "initialisation de la fenêtre WebView impossible";
            return false;
        }
        // Retour non contrôlé : avec WebKitGTK, webview 0.12.0 applique la
        // taille puis signale toujours « Invalid hint »
        view->set_size(width, height, WEBVIEW_HINT_NONE);
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->view = std::move(view);
        state_->closed = false;
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

bool WebBridge::bind(const std::string& name, Handler handler) {
    if (!state_->view) {
        return false;
    }
    return state_->view
        ->bind(name, [handler = std::move(handler)](std::string args) { return handler(args); })
        .ok();
}

std::string WebBridge::fileUrl(const std::filesystem::path& file) {
    std::error_code ec;
    std::string path = std::filesystem::absolute(file, ec).generic_u8string();
    std::string url = "file://";
    if (path.empty() || path[0] != '/') {
        url += '/';       // file:///C:/...
    }
    for (const unsigned char c : path) {
        if (std::isalnum(c) || std::strchr("/-_.~:", c)) {
            url += static_cast<char>(c);
        } else {
            char encoded[4];
            std::snprintf(encoded, sizeof(encoded), "%%%02X", c);
            url += encoded;
        }
    }
    return url;
}

void WebBridge::navigateToFile(const std::filesystem::path& file) {
    if (state_->view) {
        state_->view->navigate(fileUrl(file));
    }
}

void WebBridge::navigateLater(const std::filesystem::path& file) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->closed || !state_->view) {
        return;
    }
    // Les envois destinés à l'ancienne page sont abandonnés
    state_->nextState.clear();
    state_->nextSpectrum.clear();
    state_->nextCover.clear();
    webview::webview* view = state_->view.get();
    view->dispatch([view, url = fileUrl(file)] { view->navigate(url); });
}

void WebBridge::run() {
    if (!state_->view) {
        return;
    }
    state_->view->run();
    // La boucle est finie : plus aucun envoi
    std::lock_guard<std::mutex> lock(state_->mutex);
    state_->closed = true;
}

void WebBridge::destroy() {
    std::unique_ptr<webview::webview> view;
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->closed = true;
        view = std::move(state_->view);
    }
    // Détruit hors verrou : la destruction peut traiter des envois en attente
}

void WebBridge::stop() {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->closed || !state_->view) {
        return;
    }
    // terminate() doit s'exécuter sur le thread graphique : sous Windows il
    // appelle PostQuitMessage, qui ne vise que le thread appelant
    webview::webview* view = state_->view.get();
    view->dispatch([view] { view->terminate(); });
}

void WebBridge::schedule(std::string State::* slot, std::string json) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->closed || !state_->view) {
        return;
    }
    (*state_).*slot = std::move(json);
    if (!state_->flushScheduled) {
        state_->flushScheduled = true;
        const std::shared_ptr<State> state = state_;
        state_->view->dispatch([state] { state->flush(); });
    }
}

void WebBridge::pushState(std::string json) {
    schedule(&State::nextState, std::move(json));
}

void WebBridge::pushSpectrum(std::string json) {
    schedule(&State::nextSpectrum, std::move(json));
}

void WebBridge::pushCover(std::string json) {
    schedule(&State::nextCover, std::move(json));
}

void WebBridge::toggleFullscreen() {
    if (!state_->view) {
        return;
    }
    const auto handle = state_->view->window();
    if (!handle.ok()) {
        return;
    }
    state_->fullscreen = !state_->fullscreen;
#if CDP_OS_LINUX
    GtkWindow* window = GTK_WINDOW(handle.value());
    if (state_->fullscreen) {
        gtk_window_fullscreen(window);
    } else {
        gtk_window_unfullscreen(window);
    }
#elif CDP_OS_WINDOWS
    HWND window = static_cast<HWND>(handle.value());
    if (state_->fullscreen) {
        MONITORINFO monitor{sizeof(MONITORINFO)};
        state_->style = GetWindowLongPtrW(window, GWL_STYLE);
        if (GetWindowPlacement(window, &state_->placement) &&
            GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
            SetWindowLongPtrW(window, GWL_STYLE,
                              (state_->style & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW)) |
                                  static_cast<LONG_PTR>(WS_POPUP));
            const RECT& area = monitor.rcMonitor;
            SetWindowPos(window, HWND_TOP, area.left, area.top, area.right - area.left,
                         area.bottom - area.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    } else {
        SetWindowLongPtrW(window, GWL_STYLE, state_->style);
        SetWindowPlacement(window, &state_->placement);
        SetWindowPos(window, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
#endif
}

} // namespace cdpui
