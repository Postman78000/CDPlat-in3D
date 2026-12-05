// Réglages d'apparence du pack (J4) : camera, séquences, pile, finitions, qualité et scènes des
// trois appareils sont lus sans erreur, avec les valeurs d'origine ; les hauteurs de pointage du
// lecteur USB sont celles de son dessin (EF-SCN-06).
// Exigences couvertes : EF-DIV-01, EF-DIV-02, EF-DIV-03, EF-FIN-01, EF-FIN-02, EF-FRT-04, EF-SCN-01, EF-SCN-03, EF-SCN-05
#include "test_check.h"

#include "plugins/common/ui_pack/key_bindings.h"

#include "gles_core/ui_settings.h"
#include "../plugins/player_champagne_gles/core/scene_config.h"
#include "radio/surface/radio_style.h"
#include "usb/surface/usb_interaction.h"
#include "usb/surface/usb_style.h"

using namespace cdp3d;

int main() {
    const CameraConfig& camera = packCamera();
    CHECK(camera.fovDeg == 10 && camera.pitchDeg == 4 && !camera.parallax && camera.idleAmplitudeDeg == 1.5f);
    const SequenceConfig& sequence = packSequence();
    CHECK(sequence.recoilMs == 1000 && sequence.yawDeg == -45 && sequence.bodyColor.r > 0);
    const PileSettings& pile = pileSettings();
    CHECK(pile.margin == 30 && pile.footHeight == 40 && pile.pauseMs == 600);
    CHECK(pileFormat(kCompactFormat).height == 1080);
    CHECK(qualitySettings(Quality::Low).cornerSegments == 4 && !qualitySettings(Quality::Low).halo);
    CHECK(qualitySettings(Quality::High).finishSize == 2048 && qualitySettings(Quality::Medium).halo);
    CHECK(finishStyle(Finish::Black).buttonTone == 1.35f && finishStyle(Finish::Champagne).base.r > 0.7f);
    CHECK(cdp3d::sceneConstants().popupZ == 60 && cdp3d::sceneConstants().ringDelayMs == 250);
    CHECK(settingsErrors().empty());

    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(loadSceneBase(layout, config, error));
    CHECK(config.facadeShape.thickness == 18 && config.tray.discMm == 120 && config.animations.pressMs == 70);
    CHECK(layout.lcdFrame.w == 552 && layout.slider.knobWidth == 40);

    CHECK(radio3d::radioStyle().keyHeight == 12 && radio3d::radioStyle().lineHeight == 41.5f);
    const usbsurf::UsbSceneStyle& usb = usbsurf::usbStyle();
    CHECK(usb.keyHeight == 12 && usb.scrollSpeed == 40);
    // Une seule source pour le dessin et le pointage
    CHECK(usbsurf::height::key() == usb.keyHeight && usbsurf::height::modeKey() == usb.modeHeight);
    // Raccourcis clavier (EF-DIV-02) : touches exactes avant classes, contexte par appareil
    CHECK(cdpack::keyCommand("cd", "principal", " ") == "lecture" && cdpack::keyCommand("cd", "ctrl", "q") == "quitter");
    CHECK(cdpack::keyCommand("tuner", "principal", "3") == "memoire" && cdpack::keyCommand("tuner", "pays", "k") == "lettre");
    CHECK(cdpack::keyCommand("usb", "navigation", " ") == "espace" && cdpack::keyCommand("usb", "navigation", "x") == "saisie");
    CHECK(cdpack::keyCommand("usb", "principal", "ArrowUp") == "volume_plus" && cdpack::keyCommand("usb", "principal", "z").empty());
    return TEST_RESULT();
}
