#include "plugins/common/ui_pack/delays.h"

#include "plugins/common/ui_pack/json_fields.h"
#include "plugins/common/ui_pack/style_cache.h"

namespace cdpack {

namespace {

void read(const nlohmann::json& doc, Delays& out, std::vector<std::string>& errors) {
    const Fields root(doc, "commun/delais.json", "", errors);
    float v = 0;
    {
        const Fields f = root.child("cd");
        if (f.num("appui_long_ms", v, 0, 600000)) {
            out.cd.longPress = Ms(static_cast<long long>(v));
        }
        if (f.num("impulsion_ms", v, 0, 600000)) {
            out.cd.momentaryPulse = Ms(static_cast<long long>(v));
        }
        if (f.num("compte_a_rebours_arret_ms", v, 0, 600000)) {
            out.cd.powerOffCountdown = Ms(static_cast<long long>(v));
        }
        if (f.num("detection_disque_ms", v, 0, 600000)) {
            out.cd.powerOnDetect = Ms(static_cast<long long>(v));
        }
        if (f.num("ecoute_bluetooth_ms", v, 0, 600000)) {
            out.cd.btListenWindow = Ms(static_cast<long long>(v));
        }
        if (f.num("clignotement_bluetooth_ms", v, 0, 600000)) {
            out.cd.btBlink = Ms(static_cast<long long>(v));
        }
        if (f.num("delai_popup_bluetooth_ms", v, 0, 600000)) {
            out.cd.btPopupTimeout = Ms(static_cast<long long>(v));
        }
        if (f.num("garde_liste_bluetooth_ms", v, 0, 600000)) {
            out.cd.btListGuard = Ms(static_cast<long long>(v));
        }
        if (f.num("message_ms", v, 0, 600000)) {
            out.cd.message = Ms(static_cast<long long>(v));
        }
        if (f.num("spectre_ms", v, 0, 600000)) {
            out.cd.spectrum = Ms(static_cast<long long>(v));
        }
    }
    {
        const Fields f = root.child("tuner");
        if (f.num("appui_long_ms", v, 0, 600000)) {
            out.tuner.longPress = Ms(static_cast<long long>(v));
        }
        if (f.num("accord_ms", v, 0, 600000)) {
            out.tuner.tune = Ms(static_cast<long long>(v));
        }
        if (f.num("message_ms", v, 0, 600000)) {
            out.tuner.message = Ms(static_cast<long long>(v));
        }
        if (f.num("voyant_enregistrement_ms", v, 0, 600000)) {
            out.tuner.recordLed = Ms(static_cast<long long>(v));
        }
        if (f.num("accueil_ms", v, 0, 600000)) {
            out.tuner.splash = Ms(static_cast<long long>(v));
        }
        if (f.num("sauvegarde_ms", v, 0, 600000)) {
            out.tuner.save = Ms(static_cast<long long>(v));
        }
        if (f.num("crans_rapides", v, 0, 1000)) {
            out.tuner.fastNotches = static_cast<int>(v);
        }
        if (f.num("pas_rapide", v, 0, 1000)) {
            out.tuner.fastStep = static_cast<int>(v);
        }
        if (f.num("degres_cran", v, 0, 1000)) {
            out.tuner.notchDegrees = static_cast<int>(v);
        }
    }
    {
        const Fields f = root.child("usb");
        if (f.num("retour_repos_ms", v, 0, 600000)) {
            out.usb.idleReturn = Ms(static_cast<long long>(v));
        }
        if (f.num("proposition_reprise_ms", v, 0, 600000)) {
            out.usb.resumePrompt = Ms(static_cast<long long>(v));
        }
        if (f.num("volume_affiche_ms", v, 0, 600000)) {
            out.usb.volumeShown = Ms(static_cast<long long>(v));
        }
        if (f.num("erreur_affichee_ms", v, 0, 600000)) {
            out.usb.errorShown = Ms(static_cast<long long>(v));
        }
        if (f.num("saisie_conservee_ms", v, 0, 600000)) {
            out.usb.typedKeep = Ms(static_cast<long long>(v));
        }
        if (f.num("appui_long_ms", v, 0, 600000)) {
            out.usb.longPress = Ms(static_cast<long long>(v));
        }
        if (f.num("sauvegarde_reprise_ms", v, 0, 600000)) {
            out.usb.resumeSave = Ms(static_cast<long long>(v));
        }
        if (f.num("spectre_ms", v, 0, 600000)) {
            out.usb.spectrum = Ms(static_cast<long long>(v));
        }
        if (f.num("rafraichissement_index_ms", v, 0, 600000)) {
            out.usb.indexRefresh = Ms(static_cast<long long>(v));
        }
        if (f.num("pas_volume", v, 0, 1000)) {
            out.usb.volumeStep = static_cast<int>(v);
        }
    }
}

} // namespace

const Delays& delays() {
    return cachedStyle<Delays>("commun/delais.json", &read);
}

} // namespace cdpack
