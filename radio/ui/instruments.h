#pragma once

// Réglages de la balistique des instruments du tuner, lus dans la section « instruments » de
// appareils/tuner/scene.json (le code n'en porte aucune valeur).

namespace webradio {

struct InstrumentSettings {
    double vuStep{};         // pas d'intégration du VU-mètre, en secondes
    double vuDamping{};
    double vuPulsation{};
    double vuMinDb{};
    double vuMaxDb{};
    double dialPulsation{};  // aiguille du cadran
};

const InstrumentSettings& instrumentSettings();

} // namespace webradio
