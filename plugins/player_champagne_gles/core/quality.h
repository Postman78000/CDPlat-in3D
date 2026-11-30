#pragma once

// Niveaux de qualité (§7.2) et décisions de repli (§3.4)

#include <string>
#include <vector>

namespace cdp3d {

enum class Quality { Low = 0, Medium = 1, High = 2 };

const char* qualityName(Quality quality);
// "low", "medium" ou "high" ; false pour toute autre valeur (dont "auto")
bool parseQuality(const std::string& text, Quality& out);
// Choix d'après GL_RENDERER
Quality qualityForRenderer(const std::string& glRenderer);
// Rendu logiciel (llvmpipe, softpipe, SwiftShader, WARP)
bool isSoftwareRenderer(const std::string& glRenderer);

// Valeur du centile p (0..1) ; 0 pour une série vide
double percentile(std::vector<double> values, double p);

// Au démarrage : la 3D est abandonnée si le temps médian dépasse ce seuil
constexpr double kMaxStartupMedianMs = 33.0;

// Abaisse la qualité quand le 95e centile dépasse 20 ms pendant 5 s de suite
class QualityMonitor {
public:
    // Intervalle entre deux images d'un rendu continu. true : abaisser d'un cran
    bool addFrame(double nowMs, double frameMs);
    // Le rendu s'est arrêté : l'intervalle suivant ne mesure rien
    void reset();

private:
    std::vector<double> window_;
    double windowStart_{-1};
    int slowWindows_{0};
};

} // namespace cdp3d
