#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace cdpui {

// Fenêtre WebView. create/bind/navigate/run/destroy : thread principal.
// stop() et push*() : appelables depuis n'importe quel thread.
class WebBridge {
public:
    // Reçoit le tableau JSON des arguments, retourne une valeur JSON
    using Handler = std::function<std::string(const std::string& argsJson)>;

    WebBridge();
    ~WebBridge();
    WebBridge(const WebBridge&) = delete;
    WebBridge& operator=(const WebBridge&) = delete;

    bool create(bool debug, const std::string& title, int width, int height, std::string& error);
    bool bind(const std::string& name, Handler handler);
    void navigateToFile(const std::filesystem::path& file);
    // Changement de page demandé depuis n'importe quel thread
    void navigateLater(const std::filesystem::path& file);
    void run();       // bloque jusqu'à la fermeture
    void destroy();

    void toggleFullscreen();   // thread graphique uniquement
    void stop();

    // Les envois en attente sont fusionnés : seul le plus récent part
    void pushState(std::string json);
    void pushSpectrum(std::string json);
    void pushCover(std::string json);

    static std::string fileUrl(const std::filesystem::path& file);

private:
    struct State;
    void schedule(std::string State::* slot, std::string json);

    std::shared_ptr<State> state_;
};

} // namespace cdpui
