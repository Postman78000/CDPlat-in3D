#pragma once

// Séquences d'insertion et de retrait de la clé USB (§10, EF-ANI-03 à 08). Machine à
// états pure : aucune dépendance au GPU, au système ni à l'horloge. Toutes les valeurs
// sont fonction du temps `nowMs` passé par l'appelant, ce qui rend la séquence
// indépendante de la cadence d'affichage. Les distances sont en millimètres, mesurées
// de l'extrémité du connecteur à l'entrée du port ; l'échelle de la mise en page est
// donnée par kUnitsPerMm.

#include <string>

namespace usbsurf {

// La façade mesure environ 150 mm pour 1024 unités de mise en page (§10, décision de
// l'auteur du 2 décembre 2026)
constexpr float kUnitsPerMm = 1024.0f / 150.0f;

// Constantes des sections « sequence » et « cle » de appareils/usb/*.json (EF-ANI-05), sans valeur
// par défaut : le pack les fournit, leur absence est une erreur (EF-JSON-06)
struct KeySequenceConfig {
    // Durées, en millisecondes
    float recoilMs{};       // recul et rotation (insertion et retrait)
    float appearMs{};       // apparition en fondu
    float approachMs{};     // approche, en arc
    float insertMs{};       // insertion et « clic »
    float returnMs{};       // retour de l'appareil
    float extractMs{};      // retrait : extraction du port
    float awayMs{};         // retrait : éloignement avec fondu

    // Orientation en fin de recul (la rotation du tiroir CD est de −45° et +30°) [P17]
    float yawDeg{};
    float pitchDeg{};

    // Distances, en millimètres
    float startDistanceMm{};     // la clé apparaît à cette distance devant le port
    float approachDistanceMm{};    // fin de l'approche, avant l'entrée
    float insertDepthMm{};     // enfoncement final de l'extrémité dans le port
    float overshootMm{};        // dépassement avant le « clic »
    float arcMm{};                 // élévation de l'arc d'approche
    float clickAt{};            // part de l'insertion où la clé atteint le fond

    // Modèle de la clé (EF-ANI-01) et du port (EF-ANI-02), en millimètres
    float bodyLengthMm{};
    float bodyWidthMm{};
    float bodyThicknessMm{};
    float connectorLengthMm{};
    float connectorWidthMm{};
    float connectorThicknessMm{};
    float ledDiameterMm{};
    float portWidthMm{};
    float portHeightMm{};
    float portDepthMm{};
};

enum class KeyMotion { None, Insert, Remove };

enum class KeyPhase { Idle, Recoil, Appear, Approach, Insert, Extract, Away, Return };

// Position de la clé à un instant donné
struct KeyPose {
    bool visible{false};
    float alpha{1};          // fondu : 0 transparent, 1 opaque
    float distanceMm{0};     // extrémité du connecteur ; positif : devant le port, négatif : dedans
    float arcMm{0};          // décalage vertical de l'arc d'approche
    bool ledOn{false};       // LED de la clé
};

class KeySequence {
public:
    void configure(const KeySequenceConfig& config) { config_ = config; }
    const KeySequenceConfig& config() const { return config_; }

    // Lance la séquence ; remplace celle qui est en cours
    void start(KeyMotion motion, double nowMs);
    // Saute à l'état final (EF-ANI-06)
    void finish();

    KeyMotion motion() const { return motion_; }
    bool running(double nowMs) const;
    double durationMs(KeyMotion motion) const;
    KeyPhase phase(double nowMs) const;

    // 0 : de face ; 1 : reculé et tourné (adouci)
    float recoil(double nowMs) const;
    // true pendant le retour de l'appareil
    bool returning(double nowMs) const { return phase(nowMs) == KeyPhase::Return; }
    // Position de la clé ; après la fin : au repos (insérée, ou absente après un retrait)
    KeyPose pose(double nowMs) const;
    // Instant du « clic » de l'insertion ; négatif : aucune insertion
    double clickAtMs() const;

    // Position d'une clé au repos
    KeyPose restPose(bool inserted) const;

private:
    // Début de la phase donnée, depuis le début de la séquence
    double phaseStart(KeyPhase phase) const;
    double phaseLength(KeyPhase phase) const;

    KeySequenceConfig config_;
    KeyMotion motion_{KeyMotion::None};
    double start_{0};
    bool done_{true};
};

// Suit la clé de la vue et joue les séquences qui conviennent : insertion quand une clé arrive,
// retrait quand elle part ou qu'une autre la remplace (le retrait d'abord, l'insertion au
// tour suivant). Les changements qui arrivent pendant une séquence attendent sa fin, et seul
// le dernier état compte : une clé retirée avant que son insertion ne soit montrée n'en
// produit aucune (EF-ANI-07). Sans `animate`, l'état suit la vue sans animation.
class KeyShow {
public:
    void configure(const KeySequenceConfig& config) { sequence_.configure(config); }

    // Fait avancer le suivi. `name` : nom de la clé de la vue. true : le « clic » de
    // l'insertion est dû maintenant
    bool update(double nowMs, bool hasKey, const std::string& id, const std::string& name,
                bool animate);
    // Un contact : termine la séquence en cours. true : une séquence tournait, le contact est
    // consommé (EF-ANI-06)
    bool skip(double nowMs);
    // Saute à l'état final, sans consommer de contact (changement d'appareil, veille)
    void settle();

    bool running(double nowMs) const { return sequence_.running(nowMs); }
    float recoil(double nowMs) const { return sequence_.recoil(nowMs); }
    bool returning(double nowMs) const { return sequence_.returning(nowMs); }
    // Position de la clé : pendant la séquence, ou au repos
    KeyPose pose(double nowMs) const;
    // Nom gravé sur la clé montrée (celle qui part garde son nom)
    const std::string& name() const { return name_; }
    bool shown() const { return shown_; }

private:
    KeySequence sequence_;
    bool shown_{false};        // la clé est, ou sera une fois la séquence jouée, en place
    std::string id_;
    std::string name_;
    bool clickPending_{false};
};

} // namespace usbsurf
