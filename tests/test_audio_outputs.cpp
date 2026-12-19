// Choix de la sortie sonore : fichier audio.conf, reconnaissance des cartes, périphériques ALSA.
// Aucune carte réelle n'est nécessaire
#include "core/audio_outputs.h"
#include "test_check.h"

#include <filesystem>
#include <fstream>

using namespace cdp;

namespace {

void testConf() {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "cdp_test_audio_outputs";
    std::filesystem::remove_all(dir);
    const auto file = dir / "audio.conf";
    CHECK(!loadOutputChoice(file));                     // premier lancement
    for (const OutputKind kind : kOutputKinds) {
        CHECK(saveOutputChoice(file, kind));            // remplace le précédent
        CHECK(loadOutputChoice(file) == kind);
    }
    std::ofstream(file, std::ios::trunc) << "# commentaire\n  sortie =  HDMI \r\n";
    CHECK(loadOutputChoice(file) == OutputKind::Hdmi);
    std::ofstream(file, std::ios::trunc) << "sortie=enceinte\n";
    CHECK(!loadOutputChoice(file));
    std::filesystem::remove_all(dir);
}

void testCards() {
    const SoundCard jack{"Headphones", "bcm2835 Headphones bcm2835 Headphones", "bcm2835_headphon", 0, true};
    const SoundCard hdmi0{"vc4hdmi0", "vc4-hdmi-0 MAI PCM i2s-hifi-0", "vc4-hdmi", 0, false};
    const SoundCard hdmi1{"vc4hdmi1", "vc4-hdmi-1 MAI PCM i2s-hifi-0", "vc4-hdmi", 0, true};
    const SoundCard usb{"Audio", "USB Audio DAC USB Audio", "USB-Audio", 0, true};
    const SoundCard gpio{"sndrpihifiberry", "snd_rpi_hifiberry_dacplus HiFiBerry DAC+", "HifiberryDacp", 0, true};
    const SoundCard pc{"PCH", "HDA Intel PCH ALC892 Analog", "HDA-Intel", 0, true};
    const SoundCard pcHdmi{"PCH", "HDA Intel PCH HDMI 0", "HDA-Intel", 3, true};
    const SoundCard loop{"Loopback", "Loopback PCM", "Loopback", 0, true};
    CHECK(classifyCard(jack) == OutputKind::Jack);
    CHECK(classifyCard(hdmi0) == OutputKind::Hdmi);     // « i2s » dans son nom
    CHECK(classifyCard(usb) == OutputKind::Usb);
    CHECK(classifyCard(gpio) == OutputKind::Gpio);
    CHECK(classifyCard(pc) == OutputKind::Jack);
    CHECK(classifyCard(pcHdmi) == OutputKind::Hdmi);
    CHECK(!classifyCard(loop));

    const std::vector<SoundCard> cards{jack, hdmi0, hdmi1, usb, gpio};
    CHECK(outputDevices(OutputKind::Auto, cards).empty());
    CHECK(outputDevices(OutputKind::Jack, cards).front() == "plughw:CARD=Headphones,DEV=0");
    CHECK(outputDevices(OutputKind::Usb, cards).front() == "plughw:CARD=Audio,DEV=0");
    CHECK(outputDevices(OutputKind::Gpio, cards).front() == "default:CARD=sndrpihifiberry");
    CHECK(outputDevices(OutputKind::Hdmi, cards).front() == "default:CARD=vc4hdmi1");   // écran branché
    CHECK(outputDevices(OutputKind::Hdmi, {pcHdmi}).front() == "plughw:CARD=PCH,DEV=3");
    CHECK(outputDevices(OutputKind::Gpio, {jack}).empty());

    CHECK(mixerCard("plughw:1,0") == "hw:1");
    CHECK(mixerCard("plughw:CARD=Headphones,DEV=0") == "hw:Headphones");
    CHECK(mixerCard("default:CARD=sndrpihifiberry") == "hw:sndrpihifiberry");
    CHECK(mixerCard("plug:'hdmi:CARD=vc4hdmi0,DEV=0'") == "hw:vc4hdmi0");
    CHECK(mixerCard("default").empty());
    CHECK(playbackDevices(OutputKind::Auto).back() == "default");
}

} // namespace

int main() {
    testConf();
    testCards();
    return TEST_RESULT();
}
