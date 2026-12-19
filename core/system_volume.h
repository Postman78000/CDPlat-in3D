#pragma once

// Volume de l'appareil physique (système), commun au lecteur de CD, au tuner et au lecteur USB.
// Quand il est accessible, le bouton de volume des appareils le lit et le règle, et leur gain
// interne reste à 100. Sinon, chaque appareil garde son propre volume logiciel.

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace cdp {

// Ce que voient les contrôleurs. Appelable depuis n'importe quel fil, sans attente
class ISystemVolume {
public:
    struct State {
        int level{-1};         // 0 à 100 ; -1 : volume du système inaccessible
        unsigned revision{0};  // change à chaque nouveau niveau, d'où qu'il vienne
    };
    virtual ~ISystemVolume() = default;
    virtual State state() const = 0;
    virtual void setLevel(int level) = 0;
};

// Accès au mixeur d'une plateforme, utilisé par un seul fil
class IVolumeBackend {
public:
    virtual ~IVolumeBackend() = default;
    virtual int read() = 0;             // 0 à 100 ; -1 : inaccessible
    virtual void write(int level) = 0;  // lève aussi la coupure du système si level > 0
};

// Fil qui applique les réglages et relève les changements faits en dehors du programme.
// Le niveau demandé est conservé même si le mixeur l'arrondit (Android : une quinzaine de crans)
class SystemVolumeSync : public ISystemVolume {
public:
    using Factory = std::function<std::unique_ptr<IVolumeBackend>()>;

    // `factory` est appelée sur le fil de synchronisation (COM, JNI) ; attend la première lecture.
    // `startLevel` (0 à 100) est imposé au mixeur dès qu'il est lu ; -1 : niveau du mixeur conservé
    SystemVolumeSync(Factory factory, std::chrono::milliseconds period, int startLevel = -1);
    ~SystemVolumeSync() override;
    SystemVolumeSync(const SystemVolumeSync&) = delete;
    SystemVolumeSync& operator=(const SystemVolumeSync&) = delete;

    State state() const override;
    void setLevel(int level) override;

private:
    void run(const Factory& factory, std::chrono::milliseconds period, int startLevel);

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    State state_;
    int pending_{-1};  // réglage à appliquer
    bool ready_{false};
    bool stop_{false};
    std::thread thread_;
};

// Volume imposé au démarrage par CDPLAT_IN3D_START_VOLUME (0 à 100) ; -1 : aucun.
// Valeur « memoire » (image Raspberry) : le dernier niveau réglé, 0 la première fois
int startVolume();

// Mode « memoire » : enregistre le niveau, commun aux trois appareils ; sinon sans effet
void rememberVolume(int level);
// Mode « memoire » : vrai si le niveau commun a changé depuis `seen` ; il est alors dans `level`
bool followRemembered(unsigned& seen, int& level);

// Plafond du volume : CDPLAT_IN3D_HDMI_LIMIT (image Raspberry) quand le son sort par HDMI,
// sinon 100. Certains écrans s'éteignent à plein volume
int volumeLimit();
void setVolumeLimit(int limit);    // essais : impose le plafond ; -1 : retour à la détection
// Niveau ramené entre 0 et le plafond ; un dépassement demandé est à signaler à l'utilisateur
int limitVolume(int level);
// Vrai une fois après un dépassement refusé
bool takeVolumeWarning();

// Volume de cet appareil, partagé par tous les appareils du programme. Nul si
// CDPLAT_IN3D_SYSTEM_VOLUME vaut 0 (tests) ou si la plateforme n'a pas de mixeur
std::shared_ptr<ISystemVolume> deviceVolume();

// Suivi du volume du système par un contrôleur
class VolumeLink {
public:
    VolumeLink() = default;
    explicit VolumeLink(std::shared_ptr<ISystemVolume> system) : system_(std::move(system)) {}

    bool linked() const { return system_ && system_->state().level >= 0; }
    // Gain interne à appliquer pour le niveau affiché
    int gain(int level) const { return linked() ? 100 : level; }

    // Vrai si un niveau nouveau est arrivé depuis le dernier appel ; il est alors dans `level`
    bool follow(int& level) {
        const ISystemVolume::State now = system_ ? system_->state() : ISystemVolume::State{};
        if (now.level < 0) {
            if (!followRemembered(remembered_, level)) {    // sans mixeur (HDMI du Raspberry)
                return false;
            }
            level = limitVolume(level);
            return true;
        }
        if (now.revision == seen_) {
            return false;
        }
        seen_ = now.revision;
        level = limitVolume(now.level);
        if (level != now.level) {       // monté en dehors du programme
            set(level);
        }
        rememberVolume(level);
        return true;
    }

    // Réglage fait dans le programme
    void set(int level) {
        rememberVolume(level);
        if (linked()) {
            system_->setLevel(std::clamp(level, 0, 100));
            seen_ = system_->state().revision;
        }
    }

private:
    std::shared_ptr<ISystemVolume> system_;
    unsigned seen_{0};
    unsigned remembered_{0};
};

} // namespace cdp
