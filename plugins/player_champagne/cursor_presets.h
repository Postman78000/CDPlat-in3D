#ifndef CURSOR_PRESETS_H
#define CURSOR_PRESETS_H

#include "cursor_smoothing.h"

/**
 * Présets de configuration pour différents cas d'usage
 */
namespace CursorPresets {
    
    /**
     * Profil "Ultra Lisse" - Pour interfaces tactiles lentes
     * Bon pour: Résines, écrans tactiles avec latence élevée
     */
    inline CursorSmoothing::Config createUltraSmooth() {
        CursorSmoothing::Config cfg;
        cfg.smoothFactor = 0.08f;
        cfg.accelerationFactor = 1.2f;
        cfg.maxVelocity = 35.0f;
        cfg.enableSmoothing = true;
        cfg.enableAcceleration = false;
        return cfg;
    }

    /**
     * Profil "Équilibré" (Par défaut) - Usage général
     * Bon pour: Souris USB normales, écrans tactiles standard
     */
    inline CursorSmoothing::Config createBalanced() {
        CursorSmoothing::Config cfg;
        cfg.smoothFactor = 0.15f;
        cfg.accelerationFactor = 1.5f;
        cfg.maxVelocity = 50.0f;
        cfg.enableSmoothing = true;
        cfg.enableAcceleration = true;
        return cfg;
    }

    /**
     * Profil "Gaming" - Réactif avec accélération
     * Bon pour: Interfaces interactives, jeux
     */
    inline CursorSmoothing::Config createGaming() {
        CursorSmoothing::Config cfg;
        cfg.smoothFactor = 0.22f;
        cfg.accelerationFactor = 1.8f;
        cfg.maxVelocity = 65.0f;
        cfg.enableSmoothing = true;
        cfg.enableAcceleration = true;
        return cfg;
    }

    /**
     * Profil "Directional" - Minimal smoothing, movement direct
     * Bon pour: Contrôles directionnels, interfaces discrètes
     */
    inline CursorSmoothing::Config createDirectional() {
        CursorSmoothing::Config cfg;
        cfg.smoothFactor = 0.30f;
        cfg.accelerationFactor = 1.3f;
        cfg.maxVelocity = 45.0f;
        cfg.enableSmoothing = true;
        cfg.enableAcceleration = false;
        return cfg;
    }

    /**
     * Profil "Rawest" - Sans lissage (debug only)
     * Bon pour: Debug, tester mouvement brut
     */
    inline CursorSmoothing::Config createRaw() {
        CursorSmoothing::Config cfg;
        cfg.enableSmoothing = false;
        cfg.enableAcceleration = false;
        return cfg;
    }

    /**
     * Profil "Trackpad" - Très fluide avec haute accélération
     * Bon pour: Trackpads, pavés tactiles
     */
    inline CursorSmoothing::Config createTrackpad() {
        CursorSmoothing::Config cfg;
        cfg.smoothFactor = 0.12f;
        cfg.accelerationFactor = 2.2f;
        cfg.maxVelocity = 80.0f;
        cfg.enableSmoothing = true;
        cfg.enableAcceleration = true;
        return cfg;
    }

    /**
     * Profil "Tactile" - Pour tactile responsive
     * Bon pour: Écrans tactiles, interfaces mobiles
     */
    inline CursorSmoothing::Config createTouchscreen() {
        CursorSmoothing::Config cfg;
        cfg.smoothFactor = 0.18f;
        cfg.accelerationFactor = 1.4f;
        cfg.maxVelocity = 55.0f;
        cfg.enableSmoothing = true;
        cfg.enableAcceleration = true;
        return cfg;
    }

}  // namespace CursorPresets

/**
 * Helper pour appliquer un preset à un MouseInput
 */
inline void applyCursorPreset(MouseInput& mouse, const std::string& preset) {
    CursorSmoothing::Config cfg;
    
    if (preset == "ultra_smooth") {
        cfg = CursorPresets::createUltraSmooth();
    } else if (preset == "balanced") {
        cfg = CursorPresets::createBalanced();
    } else if (preset == "gaming") {
        cfg = CursorPresets::createGaming();
    } else if (preset == "directional") {
        cfg = CursorPresets::createDirectional();
    } else if (preset == "raw") {
        cfg = CursorPresets::createRaw();
    } else if (preset == "trackpad") {
        cfg = CursorPresets::createTrackpad();
    } else if (preset == "touchscreen") {
        cfg = CursorPresets::createTouchscreen();
    } else {
        return;  // Unknown preset
    }
    
    mouse.getCursorSmoothingConfig() = cfg;
}

#endif // CURSOR_PRESETS_H
