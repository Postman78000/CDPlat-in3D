#pragma once

// Décide quand ouvrir ou libérer le disque, d'après la présence d'un média
// relevée à intervalles réguliers (environ une fois par seconde).

namespace cdp {

class MediaWatch {
public:
    enum class Action { None, Load, Unload };

    // Un lecteur qui lance le disque peut le dire présent avant d'être lisible
    static constexpr int kMaxOpenAttempts = 15;
    // Évite de libérer le disque sur une seule réponse négative
    static constexpr int kMissesBeforeUnload = 2;

    Action poll(bool present, bool loaded) {
        if (loaded) {
            failures_ = 0;
            if (present) {
                misses_ = 0;
                handled_ = true;
                return Action::None;
            }
            if (++misses_ < kMissesBeforeUnload) {
                return Action::None;
            }
            misses_ = 0;
            handled_ = false;
            return Action::Unload;
        }
        misses_ = 0;
        if (!present) {
            handled_ = false;
            failures_ = 0;
            return Action::None;
        }
        if (handled_) {
            // Disque resté dans le lecteur (éjection sans effet, ou illisible)
            return Action::None;
        }
        handled_ = true;
        return Action::Load;
    }

    // Après un Load sans succès : nouvel essai au prochain relevé, dans la limite
    void openFailed() {
        if (++failures_ < kMaxOpenAttempts) {
            handled_ = false;
        }
    }

private:
    bool handled_{false};
    int failures_{0};
    int misses_{0};
};

} // namespace cdp
