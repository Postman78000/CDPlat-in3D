#ifndef CURSOR_SMOOTHING_H
#define CURSOR_SMOOTHING_H

#include <cmath>
#include <algorithm>

/**
 * Gestion fluide du curseur avec interpolation et accélération
 * Améliore la fluidité et réduit les saccades
 */
class CursorSmoothing {
public:
    // Configuration de lissage
    struct Config {
        float smoothFactor = 0.85f;           // Facteur de lissage position (0.0-1.0), plus haut = plus réactif
        float accelerationFactor = 1.5f;      // Facteur d'accélération
        float maxVelocity = 5000.0f;          // Vitesse max (pixels par seconde)
        bool enableSmoothing = true;
        bool enableAcceleration = true;       // Activé pour meilleure fluidité
        int lastUpdateFrameCount = 0;         // Frame du dernier update
    };

    CursorSmoothing(int screenWidth = 1024, int screenHeight = 600)
        : screenWidth_(screenWidth), screenHeight_(screenHeight)
        , smoothedX_(screenWidth / 2.0f)
        , smoothedY_(screenHeight / 2.0f)
        , velocityX_(0.0f), velocityY_(0.0f)
        , lastX_(screenWidth / 2), lastY_(screenHeight / 2)
        , frameCount_(0) {}

    void setScreenDimensions(int width, int height) {
        screenWidth_ = width;
        screenHeight_ = height;
        // Réinitialiser à la position centrale
        smoothedX_ = width / 2.0f;
        smoothedY_ = height / 2.0f;
    }

    /**
     * Met à jour la position lissée du curseur
     * @param targetX Position cible en X
     * @param targetY Position cible en Y
     * @param deltaTime Temps écoulé en secondes
     * @return true si la position a changé
     */
    bool updatePosition(int targetX, int targetY, float deltaTime) {
        frameCount_++;

        // Clamp cible aux limites
        targetX = std::max(0, std::min(targetX, screenWidth_ - 1));
        targetY = std::max(0, std::min(targetY, screenHeight_ - 1));

        bool positionChanged = false;

        if (config_.enableSmoothing) {
            // Calculer la distance à parcourir
            float deltaX = targetX - smoothedX_;
            float deltaY = targetY - smoothedY_;
            
            // Distance totale
            float distance = std::sqrt(deltaX * deltaX + deltaY * deltaY);
            
            // Appliquer un amortissement adaptif
            // Plus la distance est grande, plus on accélère vers la cible
            float factor = config_.smoothFactor;
            
            // Accélération adaptative: plus on est loin, plus on va vite
            if (distance > 5.0f && config_.enableAcceleration) {
                factor = std::min(1.0f, factor * (1.0f + distance * 0.05f));
            }
            
            // Interpolation lissée
            float newSmoothedX = smoothedX_ + deltaX * factor;
            float newSmoothedY = smoothedY_ + deltaY * factor;
            
            // Calculer la vélocité pour référence
            if (deltaTime > 0.0f) {
                velocityX_ = (newSmoothedX - smoothedX_) / deltaTime;
                velocityY_ = (newSmoothedY - smoothedY_) / deltaTime;
            }

            // Clamp position lissée
            newSmoothedX = std::max(0.0f, std::min(newSmoothedX, static_cast<float>(screenWidth_ - 1)));
            newSmoothedY = std::max(0.0f, std::min(newSmoothedY, static_cast<float>(screenHeight_ - 1)));

            // Vérifier changement
            int oldX = static_cast<int>(smoothedX_);
            int oldY = static_cast<int>(smoothedY_);

            smoothedX_ = newSmoothedX;
            smoothedY_ = newSmoothedY;

            positionChanged = (oldX != getX() || oldY != getY());
        } else {
            // Mode sans lissage - mise à jour directe
            int oldX = getX();
            int oldY = getY();

            smoothedX_ = static_cast<float>(targetX);
            smoothedY_ = static_cast<float>(targetY);

            positionChanged = (oldX != targetX || oldY != targetY);
        }

        lastX_ = targetX;
        lastY_ = targetY;

        return positionChanged;
    }

    /**
     * Obtient la position X lissée du curseur
     */
    int getX() const {
        return static_cast<int>(smoothedX_ + 0.5f);  // Rounding
    }

    /**
     * Obtient la position Y lissée du curseur
     */
    int getY() const {
        return static_cast<int>(smoothedY_ + 0.5f);  // Rounding
    }

    /**
     * Réinitialise le curseur à une position
     */
    void reset(int x, int y) {
        smoothedX_ = static_cast<float>(x);
        smoothedY_ = static_cast<float>(y);
        lastX_ = x;
        lastY_ = y;
        velocityX_ = 0.0f;
        velocityY_ = 0.0f;
        frameCount_ = 0;
    }

    /**
     * Obtient la vélocité actuelle
     */
    float getVelocity() const {
        return std::sqrt(velocityX_ * velocityX_ + velocityY_ * velocityY_);
    }

    // Accesseur de configuration
    Config& getConfig() { return config_; }
    const Config& getConfig() const { return config_; }

    // Setters pratiques
    void setSmoothing(bool enable) { config_.enableSmoothing = enable; }
    void setAcceleration(bool enable) { config_.enableAcceleration = enable; }
    void setSmoothFactor(float factor) { config_.smoothFactor = std::max(0.01f, std::min(factor, 1.0f)); }

private:
    int screenWidth_;
    int screenHeight_;

    // État du curseur lissé
    float smoothedX_;
    float smoothedY_;
    float velocityX_;
    float velocityY_;

    // Dernière position cible reçue
    int lastX_;
    int lastY_;

    // Compteur de frames pour statistiques
    unsigned long frameCount_;

    Config config_;
};

#endif // CURSOR_SMOOTHING_H
